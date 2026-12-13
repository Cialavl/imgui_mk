export module mkui:controls_dock;
import std;
import :types;
import :backend;
import :widget;
import :layout;
import :controls_container;

// Mk::wg2 停靠布局（DockSpace）：分割树 + 页签组 + 拖拽停靠 + 可拖分隔条
//
//   结构：节点池中的二叉树，叶子是页签组（多个面板共享一个页签栏），内部节点是横/纵分割。
//   交互：拖页签到别的页签栏 = 合并到该组；拖到叶子四边 = 分割停靠；拖分隔条 = 调整比例。
//   持久化：serialize/deserialize 保存树结构与面板归属（使用显式业务键）。
//
//   DockSpace dock;
//   int viewport = dock.addPanel("视口", [](const Rect& r){ ... });
//   int inspector = dock.addPanel("属性", [](const Rect& r){ ... });
//   dock.dockPanel(inspector, dock.root(), DockEdge::Right);
//   // 树里放：DockSpace 控件（draw 由布局驱动）

export namespace Mk::wg2 {

namespace detail {
bool readPanelKey(std::istream& in, std::string& key);

// ============ 拖放辅助（DockSpace 内部使用） ============
// 负载签名：同一 T 一致，不同 T 不同。字符串与旧拖放封装保持一致（"wg2:" + typeid 哈希），
// 保证与使用公共拖放 API 的消费方互通。这里只服务停靠控件，放在 detail 并用独立名字，
// 避免与公共拖放分区的同名模板冲突。

template<class T>
inline const std::string& dockPayloadType() {
	static const std::string token = [] {
		std::string t = "wg2:";
		t += std::to_string(typeid(T).hash_code());
		return t;
	}();
	return token;
}

// 拖拽源：在控件绘制之后调用（依赖当前 item 的 hover 状态）
template<class T>
inline bool dockDragSource(std::string_view label, const T& payload) {
	if (!backend::BeginDragDropSource(dragdropflags::SourceAllowNullID)) return false;
	backend::SetDragDropPayload(dockPayloadType<T>(), &payload, sizeof(T));
	if (!label.empty()) backend::TextUnformatted(label);
	backend::EndDragDropSource();
	return true;
}

// ============ 原生操作补充（实现：src/controls_dock_local.cpp） ============
// 面板子窗口会遮住父窗口的拖放目标，统一在停靠区按屏幕矩形解析一次拖放。
bool readDockDrag(const char* type, void* target, std::size_t size, bool& released);
void previewDock(const Rect& area);

} // namespace detail

enum class DockAxis { Horizontal, Vertical };   // Horizontal: 左右分；Vertical: 上下分
enum class DockEdge { Center, Left, Right, Top, Bottom };

template<class R = void>
class BasicDockSpace : public WidgetResource<R> {
public:
	struct Panel {
		std::string title;
		std::function<void(const Rect&)> draw;
		std::string key;
		std::function<void()> close, floatOut;
		std::uint32_t identity{};
		std::string tabLabel;
		int id{};
	};

	BasicDockSpace() = default;
	BasicDockSpace(BasicDockSpace&&) noexcept = default;
	BasicDockSpace& operator=(BasicDockSpace&&) noexcept = default;
	// 面板的共享引用只用于保护当前绘制回调。复制布局时各实例持有独立面板。
	BasicDockSpace(const BasicDockSpace& other)
		: WidgetResource<R>(other), chromeSlot(other.chromeSlot), nodes_(other.nodes_), nextPanelId_(other.nextPanelId_), root_(other.root_) {
		panels_.reserve(other.panels_.size());
		for (const auto& panel : other.panels_) {
			auto copy = std::make_shared<Panel>(*panel);
			copy->identity = ++nextIdentity_;
			panels_.push_back(std::move(copy));
		}
	}
	BasicDockSpace& operator=(const BasicDockSpace& other) {
		if (this != &other) {
			BasicDockSpace copy(other);
			WidgetResource<R>::operator=(other);
			chromeSlot = other.chromeSlot;
			swapLayout(copy);
		}
		return *this;
	}

	// —— 面板 ——
	int addPanel(std::string title, std::function<void(const Rect&)> draw) {
		if (nextPanelId_ == std::numeric_limits<int>::max())
			throw std::overflow_error("MKUI: panel id exhausted");
		auto panel = std::make_shared<Panel>();
		const int id = panel->id = nextPanelId_;
		panel->title = std::move(title);
		panel->draw = std::move(draw);
		panel->identity = ++nextIdentity_;
		panel->tabLabel = panel->title + "###tab";
		panels_.push_back(std::move(panel));
		int leaf = root_;
		while (!isLeaf(leaf)) leaf = nodes_[leaf].a;
		try { nodes_[leaf].panels.push_back(id); }
		catch (...) { panels_.pop_back(); throw; }
		++nextPanelId_;
		chromeSlot.chrome.invalidate(Dirty::Structure);
		return id;
	}

	void configurePanel(int id, std::string key, std::function<void()> close = {}, std::function<void()> floatOut = {}) {
		auto& p = *panelAt(id);
		const bool changed = p.key != key || bool(p.close) != bool(close) || bool(p.floatOut) != bool(floatOut);
		p.key = std::move(key);
		p.close = std::move(close);
		p.floatOut = std::move(floatOut);
		if (changed) chromeSlot.chrome.invalidate(Dirty::Paint);
	}
	void renamePanel(int id, const std::string& title, const std::string& key) {
		auto& p = *panelAt(id);
		if (p.title == title && p.key == key) return;
		p.title = title;
		p.tabLabel = title + "###tab";
		p.key = key;
		chromeSlot.chrome.invalidate(Dirty::Layout);
	}
	void swapLayout(BasicDockSpace& other) noexcept {
		if (this == &other) return;
		panels_.swap(other.panels_);
		std::swap(nextPanelId_, other.nextPanelId_);
		nodes_.swap(other.nodes_);
		std::swap(root_, other.root_);
		chromeSlot.chrome.invalidate(Dirty::Structure);
		other.chromeSlot.chrome.invalidate(Dirty::Structure);
	}
	void selectPanel(int id) {
		if (auto leaf = leafOf(id); leaf >= 0) {
			auto& n = nodes_[leaf];
			const auto active = static_cast<int>(std::ranges::find(n.panels, id) - n.panels.begin());
			if (n.active == active) return;
			n.active = active;
			chromeSlot.chrome.invalidate(Dirty::Layout);
		}
	}
	bool activePanel(int id) const {
		auto leaf = leafOf(id);
		return leaf >= 0 && nodes_[leaf].panels.at(nodes_[leaf].active) == id;
	}
	void removePanel(int id) {
		auto it = findPanel(id);
		if (it == panels_.end()) return;
		if (auto leaf = leafOf(id); leaf >= 0) closePanel(leaf, id);
		else chromeSlot.chrome.invalidate(Dirty::Structure);
		// 回调析构可能重入，先完成面板表更新。
		auto removed = *it;
		panels_.erase(it);
	}

	int panelCount() const { return static_cast<int>(panels_.size()); }
	// 面板以创建顺序紧凑存储。仅位置会随删除变化，已发出的编号不复用。
	int panelIdAt(int position) const {
		return position >= 0 && position < panelCount() ? panels_[position]->id : -1;
	}
	const Panel* panel(int id) const {
		const auto it = findPanel(id);
		return it == panels_.end() ? nullptr : it->get();
	}

	// —— 结构查询 ——
	int root() const { return root_; }
	int nodeCount() const { return static_cast<int>(nodes_.size()); }
	bool isLeaf(int node) const { return valid(node) && nodes_[static_cast<std::size_t>(node)].leaf; }
	int leafOf(int panelId) const {
		for (int i = 0; i < nodeCount(); ++i) {
			const auto& n = nodes_[static_cast<std::size_t>(i)];
			if (!n.leaf) continue;
			if (std::find(n.panels.begin(), n.panels.end(), panelId) != n.panels.end()) return i;
		}
		return -1;
	}
	std::vector<int> leafPanels(int node) const {
		return isLeaf(node) ? nodes_[static_cast<std::size_t>(node)].panels : std::vector<int>{};
	}
	int leafCount() const {
		int n = 0;
		for (const auto& node : nodes_) if (node.leaf) ++n;
		return n;
	}

	// —— 结构操作 ——
	// 位置按插入前的页签间隙计算。未指定间隙时并入目标组末尾。
	bool movePanel(int panelId, int targetLeaf, int before = -1) {
		const int src = leafOf(panelId);
		if (src < 0 || !isLeaf(targetLeaf)) return false;
		auto& dest = nodes_[targetLeaf];
		if (before < -1 || before > int(dest.panels.size())) return false;
		if (before == -1) {
			if (src == targetLeaf) return true;
			before = int(dest.panels.size());
		}
		auto& source = nodes_[src];
		if (src == targetLeaf) {
			const auto pos = std::ranges::find(source.panels, panelId);
			if (pos - source.panels.begin() < before) --before;
			if (pos - source.panels.begin() == before) { selectPanel(panelId); return true; }
		} else dest.panels.reserve(dest.panels.size() + 1);
		detach(source, panelId);
		dest.panels.insert(dest.panels.begin() + before, panelId);
		dest.active = before;
		collapseEmpty();
		chromeSlot.chrome.invalidate(Dirty::Structure);
		return true;
	}

	// 停靠：Center = 并入页签组；四边 = 把目标叶子拆开，新面板占一侧
	bool dockPanel(int panelId, int targetLeaf, DockEdge edge) {
		if (edge == DockEdge::Center) return movePanel(panelId, targetLeaf);
		const int src = leafOf(panelId);
		if (src < 0 || !isLeaf(targetLeaf) || edge < DockEdge::Left || edge > DockEdge::Bottom) return false;
		if (src == targetLeaf && nodes_[src].panels.size() == 1) return false;

		Node added;
		added.panels.push_back(panelId);
		nodes_.reserve(nodes_.size() + 2);
		detach(nodes_[src], panelId);
		divide(targetLeaf, edge == DockEdge::Top || edge == DockEdge::Bottom, .5f,
			edge == DockEdge::Left || edge == DockEdge::Top, std::move(added));
		collapseEmpty();
		chromeSlot.chrome.invalidate(Dirty::Structure);
		return true;
	}

	// 显式拆分允许预留空位，已有一侧保留原活动页。
	bool split(int leaf, DockAxis axis, float ratio = 0.5f) {
		if (!isLeaf(leaf) || !std::isfinite(ratio)) return false;
		nodes_.reserve(nodes_.size() + 2);
		divide(leaf, axis == DockAxis::Vertical, std::clamp(ratio, 0.1f, 0.9f), false, {});
		chromeSlot.chrome.invalidate(Dirty::Structure);
		return true;
	}

	// —— 持久化 ——
	std::string serialize() const {
		std::ostringstream os;
		std::unordered_set<std::string> used;
		for (const auto& p : panels_)
			if (p->key.empty() || !used.emplace(p->key).second)
				throw std::invalid_argument("MKUI: missing or duplicate panel key");
		os << std::setprecision(std::numeric_limits<float>::max_digits10) << "DOCK 2 " << nodes_.size() << ' ' << root_ << '\n';
		for (const auto& n : nodes_) {
			if (n.leaf) {
				os << "L " << n.panels.size() << ' ' << n.active;
				for (int id : n.panels) os << ' ' << std::quoted(panelAt(id)->key);
				os << '\n';
			}
			else {
				os << "S " << (n.vertical ? 1 : 0) << ' ' << n.ratio << ' ' << n.a << ' ' << n.b << '\n';
			}
		}
		return os.str();
	}

	bool deserialize(const std::string& text, bool requireAll = false) {
		std::istringstream is(text);
		std::string tag;
		int version = 0;
		std::size_t count = 0;
		int root = 0;
		if (!(is >> tag >> version >> count >> root) || tag != "DOCK" || version != 2) return false;
		if (count == 0 || count > 4096) return false;

		std::unordered_map<std::string, int> keys;
		for (const auto& p : panels_)
			if (p->key.empty() || !keys.emplace(p->key, p->id).second) return false;
		std::vector<Node> nodes(count);
		for (std::size_t i = 0; i < count; ++i) {
			char kind = 0;
			if (!(is >> kind)) return false;
			if (kind == 'L') {
				std::size_t n = 0;
				int active = 0;
				if (!(is >> n >> active) || n > keys.size() || (requireAll && !n && count > 1)) return false;
				nodes[i].leaf = true;
				nodes[i].active = active;
				nodes[i].panels.resize(n);
				for (std::size_t k = 0; k < n; ++k) {
					std::string key;
					if (!detail::readPanelKey(is, key)) return false;
					auto pos = keys.find(key);
					if (pos == keys.end()) return false;
					nodes[i].panels[k] = pos->second;
					keys.erase(pos);
				}
			}
			else if (kind == 'S') {
				int vertical = 0;
				float ratio = 0.5f;
				int a = -1;
				int b = -1;
				if (!(is >> vertical >> ratio >> a >> b) || (vertical != 0 && vertical != 1)) return false;
				nodes[i].leaf = false;
				nodes[i].vertical = vertical != 0;
				nodes[i].ratio = ratio;
				nodes[i].a = a;
				nodes[i].b = b;
			}
			else {
				return false;
			}
		}
		// 结构校验：索引范围、自引用/环、每个节点最多一个父节点、根可达、叶子 panel id 合法。
		// 全部通过才替换；任何一条失败都整树拒绝、保留旧树。
		if ((requireAll && !keys.empty()) || !validateTree(nodes, root) || !(is >> std::ws).eof()) return false;
		if (root_ == root && nodes_ == nodes) return true;
		nodes_ = std::move(nodes);
		root_ = root;
		chromeSlot.chrome.invalidate(Dirty::Structure);
		return true;
	}

	// —— 绘制 ——
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 720.0f, avail.h > 0.0f ? avail.h : 480.0f};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (drawing_ || r.w <= 4.0f || r.h <= 4.0f) return;
		drawing_ = true;
		struct Guard { bool& flag; ~Guard() { flag = false; } } guard{drawing_};
		backend::SetCursorPos(Vec2{r.x, r.y});
		const Vec2 sp = backend::GetCursorScreenPos();
		// 保留父布局给出的完整尺寸。BeginChild 按父窗口裁剪区域处理滚动和遮挡。
		const float w = r.w, h = r.h;
		backend::PushID(static_cast<const void*>(this));
		backend::PushStyleVarVec2(StyleVar::WindowPadding, Vec2{0.0f, 0.0f});
		if (backend::BeginChild("##dock", Vec2{w, h}, childflags::None,
				winflags::NoScrollbar | winflags::NoScrollWithMouse)) {
			content_.clear();
			close_.reset();
			float_.reset();
			drop_.reset();
			DockPayload payload{};
			bool released{};
			const auto* source = detail::readDockDrag(detail::dockPayloadType<DockPayload>().c_str(),
				&payload, sizeof(payload), released) && payload.source == this ? panel(payload.panel) : nullptr;
			dragging_ = source && source->identity == payload.identity;
			// 先解析分割树和页签，再进入用户回调。回调更改节点池不会使递归中的引用失效。
			drawNode(root_, Rect{0, 0, w, h});
			const auto version = chromeSlot.chrome.version;
			for (const auto& item : content_) {
				if (auto panel = item.panel.lock()) drawContent(*panel, item.bounds);
			}
			if (auto closing = close_.lock()) {
				if (auto fn = closing->close) fn();
				else if (panel(closing->id) == closing.get()) removePanel(closing->id);
			} else if (auto floating = float_.lock()) {
				if (auto fn = floating->floatOut) fn();
			} else if (dragging_ && released && version == chromeSlot.chrome.version) {
				if (drop_) {
					if (drop_->edge == DockEdge::Center) movePanel(payload.panel, drop_->leaf, drop_->before);
					else dockPanel(payload.panel, drop_->leaf, drop_->edge);
				} else if (!backend::IsMouseHoveringRect(sp, {sp.x + w, sp.y + h})) {
					if (auto fn = panelAt(payload.panel)->floatOut) fn();
				}
			}
		}
		backend::EndChild();
		backend::PopStyleVar();
		backend::PopID();
	}

private:
	struct Node {
		bool operator==(const Node&) const = default;
		bool leaf = true;
		std::vector<int> panels;
		int active = 0;
		bool vertical = false;
		float ratio = 0.5f;
		int a = -1;
		int b = -1;
	};

	struct DockPayload { const BasicDockSpace* source; int panel; std::uint32_t identity; };
	struct Drop { int leaf; DockEdge edge; int before = -1; };
	struct Content { std::weak_ptr<Panel> panel; Rect bounds; };

	bool valid(int node) const { return node >= 0 && node < nodeCount(); }
	auto findPanel(int id) const {
		if (id < 0) return panels_.end();
		if (panelIdAt(id) == id) return panels_.begin() + id;
		const auto it = std::ranges::lower_bound(panels_, id, {}, &Panel::id);
		return it != panels_.end() && (*it)->id == id ? it : panels_.end();
	}
	const std::shared_ptr<Panel>& panelAt(int id) const {
		const auto it = findPanel(id);
		if (it == panels_.end()) throw std::out_of_range("MKUI: unknown panel id");
		return *it;
	}

	// 关闭页签：从叶子里摘掉面板（绘制结束后统一应用）
	void closePanel(int leaf, int panelId) {
		if (!isLeaf(leaf)) return;
		detach(nodes_[leaf], panelId);
		collapseEmpty();
		chromeSlot.chrome.invalidate(Dirty::Structure);
	}

	// 仅在结构变更后压缩空叶，业务面板编号不随节点索引变化。
	void collapseEmpty() {
		if (nodes_.size() == 1 || !std::ranges::any_of(nodes_, [](const Node& n) {
			return n.leaf && n.panels.empty();
		})) return;
		std::vector<Node> kept;
		kept.reserve(nodes_.size());
		auto copy = [&](auto& self, int idx) -> int {
			Node n = nodes_[idx];
			if (n.leaf && n.panels.empty()) return -1;
			if (!n.leaf) {
				n.a = self(self, n.a);
				n.b = self(self, n.b);
				if (n.a < 0 || n.b < 0) return std::max(n.a, n.b);
			}
			kept.push_back(std::move(n));
			return int(kept.size()) - 1;
		};
		root_ = copy(copy, root_);
		if (root_ < 0) { kept.emplace_back(); root_ = 0; }
		nodes_ = std::move(kept);
	}

	// 反序列化结构校验：节点索引范围、自引用/环、每个节点最多被引用一次、根可达、
	// 叶子里的 panel id 合法。任何一条不满足都整树拒绝（调用方保留旧树）。
	bool validateTree(const std::vector<Node>& nodes, int root) const {
		const int count = static_cast<int>(nodes.size());
		if (count == 0 || root < 0 || root >= count) return false;
		std::vector<int> refs(static_cast<std::size_t>(count), 0);
		for (int i = 0; i < count; ++i) {
			const Node& n = nodes[static_cast<std::size_t>(i)];
			if (n.leaf) {
				if (n.active < 0 || n.active >= std::max(1, int(n.panels.size()))) return false;
				for (const int id : n.panels) {
					if (!panel(id)) return false;
				}
				continue;
			}
			if (n.a < 0 || n.a >= count || n.b < 0 || n.b >= count) return false;   // 子节点索引越界
			if (n.a == i || n.b == i || n.a == n.b) return false;                   // 自引用 / 同一子节点两次
			if (!std::isfinite(n.ratio) || n.ratio < .1f || n.ratio > .9f) return false;                              // 比例必须是有限数
			if (++refs[static_cast<std::size_t>(n.a)] > 1) return false;            // 被多个父节点引用
			if (++refs[static_cast<std::size_t>(n.b)] > 1) return false;
		}
		if (refs[static_cast<std::size_t>(root)] != 0) return false;   // 根不能是别的节点的子节点
		// 从根可达性：每个节点恰好访问一次（同时排除环与游离节点）
		std::vector<int> stack{root};
		std::vector<bool> seen(static_cast<std::size_t>(count), false);
		int visited = 0;
		while (!stack.empty()) {
			const int idx = stack.back();
			stack.pop_back();
			if (seen[static_cast<std::size_t>(idx)]) return false;
			seen[static_cast<std::size_t>(idx)] = true;
			++visited;
			const Node& n = nodes[static_cast<std::size_t>(idx)];
			if (!n.leaf) {
				stack.push_back(n.a);
				stack.push_back(n.b);
			}
		}
		return visited == count;
	}

	// 删除当前页时优先选后继。删除其他页时，活动页跟随原面板而非旧下标。
	static void detach(Node& node, int id) {
		auto it = std::ranges::find(node.panels, id);
		if (it == node.panels.end()) return;
		if (it - node.panels.begin() < node.active) --node.active;
		node.panels.erase(it);
		node.active = std::min(node.active, std::max(0, int(node.panels.size()) - 1));
	}

	void divide(int leaf, bool vertical, float ratio, bool first, Node added) {
		const int a = nodeCount();
		auto original = std::move(nodes_[leaf]);
		nodes_.push_back(first ? std::move(added) : std::move(original));
		nodes_.push_back(first ? std::move(original) : std::move(added));
		nodes_[leaf] = Node{false, {}, 0, vertical, ratio, a, a + 1};
	}

	void drawNode(int idx, const Rect& local) {
		if (!valid(idx) || local.w <= 1.0f || local.h <= 1.0f) return;
		// 本帧不再增删节点（结构修改统一延迟到绘制后）：用引用，免去每帧 Node 拷贝
		const Node& n = nodes_[static_cast<std::size_t>(idx)];
		if (n.leaf) {
			drawLeaf(idx, n, local);
			return;
		}
		constexpr float gap = 6.0f;
		if (!n.vertical) {
			const float usable = std::max(1.0f, local.w - gap);
			const float wa = usable * std::clamp(n.ratio, 0.1f, 0.9f);
			drawNode(n.a, Rect{local.x, local.y, wa, local.h});
			drawSplitter(idx, Rect{local.x + wa, local.y, gap, local.h}, true, usable);
			drawNode(n.b, Rect{local.x + wa + gap, local.y, local.w - wa - gap, local.h});
		}
		else {
			const float usable = std::max(1.0f, local.h - gap);
			const float ha = usable * std::clamp(n.ratio, 0.1f, 0.9f);
			drawNode(n.a, Rect{local.x, local.y, local.w, ha});
			drawSplitter(idx, Rect{local.x, local.y + ha, local.w, gap}, false, usable);
			drawNode(n.b, Rect{local.x, local.y + ha + gap, local.w, local.h - ha - gap});
		}
	}

	void drawSplitter(int nodeIdx, const Rect& local, bool horizontal, float usable) {
		backend::SetCursorPos(Vec2{local.x, local.y});
		backend::PushID(nodeIdx);
		backend::InvisibleButton("##split", Vec2{std::max(1.0f, local.w), std::max(1.0f, local.h)});
		if (backend::IsItemHovered() || backend::IsItemActive()) {
			backend::SetMouseCursor(horizontal ? Cursor::ResizeEW : Cursor::ResizeNS);
		}
		if (backend::IsItemActive()) {
			const Vec2 d = backend::IO().mouseDelta;
			float& ratio = nodes_[static_cast<std::size_t>(nodeIdx)].ratio;
			const float next = std::clamp(ratio + (horizontal ? d.x : d.y) / usable, 0.1f, 0.9f);
			if (ratio != next) {
				ratio = next;
				chromeSlot.chrome.invalidate(Dirty::Layout);
			}
		}
		backend::PopID();
	}

	void drawLeaf(int idx, const Node& n, const Rect& local) {
		const float barH = std::min(local.h, backend::GetFrameHeight());
		const auto style = backend::Style();
		backend::SetCursorPos({local.x, local.y});
		const auto origin = backend::GetCursorScreenPos();
		const Vec2 end{origin.x + local.w, origin.y + local.h};
		const auto mouse = backend::GetMousePos();
		const auto closeWidth = backend::CalcTextSize("x").x + style.framePadding.x * 2;
		const bool target = dragging_ && backend::IsMouseHoveringRect(origin, end);
		backend::PushClipRect(origin, end, true);
		backend::DrawRectFilled(backend::WindowDrawList(), origin, {end.x, origin.y + barH},
			backend::GetStyleColorU32(ColorSlot::MenuBarBg));

		float x = 0.f, marker = 0.f;
		int before = 0;
		for (int id : n.panels) {
			const auto& item = panelAt(id);
			const auto& panel = *item;
			const auto width = backend::CalcTextSize(panel.title).x + style.framePadding.x * 2 + 16;
			const auto advance = width + closeWidth + style.itemSpacing.x;
			if (target && mouse.x >= origin.x + x + advance * .5f) {
				++before;
				marker = x + advance;
			}
			backend::SetCursorPos({local.x + x, local.y});
			backend::PushID(int(panel.identity));
			if (backend::Selectable(panel.tabLabel, id == n.panels[n.active],
					selectableflags::AllowDoubleClick, {width, barH})) selectPanel(id);
			if (backend::IsItemHovered() && backend::IsMouseDoubleClicked() && panel.floatOut)
				float_ = item;
			detail::dockDragSource<DockPayload>(panel.title, {this, id, panel.identity});
			backend::SameLine(0.f, 0.f);
			if (backend::SmallButton("x")) close_ = item;
			backend::PopID();
			x += advance;
		}
		backend::PopClipRect();

		if (local.h > barH && !n.panels.empty())
			content_.push_back({panelAt(n.panels[n.active]), {local.x, local.y + barH, local.w, local.h - barH}});
		if (!target) return;

		// 页签栏先于上边缘命中，允许同组排序和跨组插入。内容区只选一个最近的边。
		if (mouse.y < origin.y + barH) {
			drop_ = {idx, DockEdge::Center, before};
			detail::previewDock({origin.x + std::min(marker, std::max(0.f, local.w - 3)), origin.y, 3, barH});
			return;
		}
		Rect preview{origin.x, origin.y + barH, local.w, local.h - barH};
		const float bw = std::min(64.f, preview.w * .25f);
		const float bh = std::min(64.f, preview.h * .25f);
		const float dx = std::min(mouse.x - preview.x, end.x - mouse.x);
		const float dy = std::min(mouse.y - preview.y, end.y - mouse.y);
		auto edge = DockEdge::Center;
		if (dx < bw && (dy >= bh || dx < dy)) {
			preview.w *= .5f;
			edge = mouse.x < preview.x + preview.w ? DockEdge::Left : DockEdge::Right;
			if (edge == DockEdge::Right) preview.x += preview.w;
		} else if (dy < bh) {
			preview.h *= .5f;
			edge = mouse.y < preview.y + preview.h ? DockEdge::Top : DockEdge::Bottom;
			if (edge == DockEdge::Bottom) preview.y += preview.h;
		}
		drop_ = {idx, edge};
		detail::previewDock(preview);
	}

	static void drawContent(Panel& panel, const Rect& r) {
		backend::SetCursorPos({r.x, r.y});
		backend::PushID(int(panel.identity));
		backend::PushStyleVarVec2(StyleVar::WindowPadding, {0, 0});
		if (backend::BeginChild("##panel", {r.w, r.h}, childflags::None,
				winflags::NoScrollbar | winflags::NoScrollWithMouse) && panel.draw)
			panel.draw({0.f, 0.f, r.w, r.h});
		backend::EndChild();
		backend::PopStyleVar();
		backend::PopID();
	}

	std::vector<Node> nodes_{Node{}};   // 0 = 根（初始为叶子）
	static inline thread_local std::uint32_t nextIdentity_{};
	std::vector<std::shared_ptr<Panel>> panels_;
	int nextPanelId_{};
	int root_ = 0;
	std::vector<Content> content_;
	std::optional<Drop> drop_;
	std::weak_ptr<Panel> close_, float_;
	bool dragging_{}, drawing_{};
};

using DockSpace = BasicDockSpace<>;

} // namespace Mk::wg2
