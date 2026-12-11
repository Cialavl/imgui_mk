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
//   持久化：serialize/deserialize 保存树结构与面板归属（面板按 addPanel 顺序编号）。
//
//   DockSpace dock;
//   int viewport = dock.addPanel("视口", [](const Rect& r){ ... });
//   int inspector = dock.addPanel("属性", [](const Rect& r){ ... });
//   dock.dockPanel(inspector, dock.root(), DockEdge::Right);
//   // 树里放：DockSpace 控件（draw 由布局驱动）

export namespace Mk::wg2 {

namespace detail {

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
// 是否有拖放负载在飞：拖拽期间叶子四边显示停靠热区
bool isDragDropActive();

} // namespace detail

enum class DockAxis { Horizontal, Vertical };   // Horizontal: 左右分；Vertical: 上下分
enum class DockEdge { Center, Left, Right, Top, Bottom };

class DockSpace {
public:
	struct Panel {
		std::string title;
		std::function<void(const Rect&)> draw;
	};

	// —— 面板 ——
	int addPanel(std::string title, std::function<void(const Rect&)> draw) {
		panels_.push_back(Panel{std::move(title), std::move(draw)});
		const int id = static_cast<int>(panels_.size()) - 1;
		nodes_[root_].panels.push_back(id);
		return id;
	}

	int panelCount() const { return static_cast<int>(panels_.size()); }
	const Panel* panel(int id) const {
		return (id >= 0 && id < static_cast<int>(panels_.size())) ? &panels_[static_cast<std::size_t>(id)] : nullptr;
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
	// 移动面板到目标叶子的页签组（Center 语义）
	bool movePanel(int panelId, int targetLeaf) {
		if (!isLeaf(targetLeaf)) return false;
		const int src = leafOf(panelId);
		if (src < 0) return false;
		if (src == targetLeaf) return true;
		auto& sp = nodes_[static_cast<std::size_t>(src)].panels;
		sp.erase(std::remove(sp.begin(), sp.end(), panelId), sp.end());
		auto& sn = nodes_[static_cast<std::size_t>(src)];
		sn.active = std::clamp(sn.active, 0, std::max(0, static_cast<int>(sp.size()) - 1));
		auto& tn = nodes_[static_cast<std::size_t>(targetLeaf)];
		tn.panels.push_back(panelId);
		tn.active = static_cast<int>(tn.panels.size()) - 1;
		return true;
	}

	// 停靠：Center = 并入页签组；四边 = 把目标叶子拆开，新面板占一侧
	bool dockPanel(int panelId, int targetLeaf, DockEdge edge) {
		if (!isLeaf(targetLeaf) || leafOf(panelId) < 0) return false;
		if (edge == DockEdge::Center) return movePanel(panelId, targetLeaf);

		const int src = leafOf(panelId);
		auto& sp = nodes_[static_cast<std::size_t>(src)].panels;
		sp.erase(std::remove(sp.begin(), sp.end(), panelId), sp.end());

		// 先取现有页签（拷贝），再分配新节点——分配会让 nodes_ 重新分配，不能提前持有引用
		std::vector<int> existing = nodes_[static_cast<std::size_t>(targetLeaf)].panels;
		existing.erase(std::remove(existing.begin(), existing.end(), panelId), existing.end());

		const bool vertical = (edge == DockEdge::Top || edge == DockEdge::Bottom);
		const int a = newNode(true);
		const int b = newNode(true);
		const bool panelFirst = (edge == DockEdge::Left || edge == DockEdge::Top);
		if (panelFirst) {
			nodes_[static_cast<std::size_t>(a)].panels = {panelId};
			nodes_[static_cast<std::size_t>(b)].panels = std::move(existing);
		}
		else {
			nodes_[static_cast<std::size_t>(a)].panels = std::move(existing);
			nodes_[static_cast<std::size_t>(b)].panels = {panelId};
		}
		auto& target = nodes_[static_cast<std::size_t>(targetLeaf)];
		target.panels.clear();
		target.active = 0;
		target.leaf = false;
		target.vertical = vertical;
		target.ratio = 0.5f;
		target.a = a;
		target.b = b;
		return true;
	}

	// 拆分叶子：原有页签归一侧，另一侧为空（结构/测试用）
	bool split(int leaf, DockAxis axis, float ratio = 0.5f) {
		if (!isLeaf(leaf)) return false;
		const std::vector<int> existing = nodes_[static_cast<std::size_t>(leaf)].panels;
		const int a = newNode(true);
		const int b = newNode(true);
		nodes_[static_cast<std::size_t>(a)].panels = existing;
		auto& n = nodes_[static_cast<std::size_t>(leaf)];
		n.panels.clear();
		n.leaf = false;
		n.vertical = (axis == DockAxis::Vertical);
		n.ratio = std::clamp(ratio, 0.1f, 0.9f);
		n.a = a;
		n.b = b;
		return true;
	}

	// —— 持久化 ——
	std::string serialize() const {
		std::ostringstream os;
		os << "DOCK 1 " << nodes_.size() << ' ' << root_ << '\n';
		for (const auto& n : nodes_) {
			if (n.leaf) {
				os << "L " << n.panels.size() << ' ' << n.active;
				for (int id : n.panels) os << ' ' << id;
				os << '\n';
			}
			else {
				os << "S " << (n.vertical ? 1 : 0) << ' ' << n.ratio << ' ' << n.a << ' ' << n.b << '\n';
			}
		}
		return os.str();
	}

	bool deserialize(const std::string& text) {
		std::istringstream is(text);
		std::string tag;
		int version = 0;
		std::size_t count = 0;
		int root = 0;
		if (!(is >> tag >> version >> count >> root) || tag != "DOCK" || version != 1) return false;
		if (count == 0 || count > 4096) return false;

		std::vector<Node> nodes(count);
		for (std::size_t i = 0; i < count; ++i) {
			char kind = 0;
			if (!(is >> kind)) return false;
			if (kind == 'L') {
				std::size_t n = 0;
				int active = 0;
				if (!(is >> n >> active) || n > 256) return false;
				nodes[i].leaf = true;
				nodes[i].active = active;
				nodes[i].panels.resize(n);
				for (std::size_t k = 0; k < n; ++k) {
					if (!(is >> nodes[i].panels[k])) return false;
				}
			}
			else if (kind == 'S') {
				int vertical = 0;
				float ratio = 0.5f;
				int a = -1;
				int b = -1;
				if (!(is >> vertical >> ratio >> a >> b)) return false;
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
		if (!validateTree(nodes, root)) return false;
		nodes_ = std::move(nodes);
		root_ = root;
		return true;
	}

	// —— 绘制 ——
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 720.0f, avail.h > 0.0f ? avail.h : 480.0f};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (r.w <= 4.0f || r.h <= 4.0f) return;
		backend::SetCursorPos(Vec2{r.x, r.y});
		const Vec2 sp = backend::GetCursorScreenPos();
		// 不超出窗口可视区（父级可用宽度可能因滚动内容而偏大）
		const Vec2 vpPos = backend::MainViewportPos();
		const Vec2 vpSize = backend::MainViewportSize();
		float w = r.w;
		float h = r.h;
		w = std::min(w, vpPos.x + vpSize.x - sp.x);
		h = std::min(h, vpPos.y + vpSize.y - sp.y);
		if (w <= 4.0f || h <= 4.0f) return;

		backend::PushID(static_cast<const void*>(this));
		backend::PushStyleVarVec2(StyleVar::WindowPadding, Vec2{0.0f, 0.0f});
		if (backend::BeginChild("##dock", Vec2{w, h}, childflags::None,
				winflags::NoScrollbar | winflags::NoScrollWithMouse)) {
			pending_.clear();
			pendingClose_.clear();
			drawNode(root_, Rect{0.0f, 0.0f, w, h});
			for (const auto& p : pending_) dockPanel(p.panel, p.leaf, p.edge);
			pending_.clear();
			// 页签关闭请求延迟到本帧绘制结束：drawLeaf 迭代 panels 时不能就地改树
			for (const PendingClose& c : pendingClose_) closePanel(c.leaf, c.panel);
			pendingClose_.clear();
		}
		backend::EndChild();
		backend::PopStyleVar();
		backend::PopID();
	}

private:
	struct Node {
		bool leaf = true;
		std::vector<int> panels;
		int active = 0;
		bool vertical = false;
		float ratio = 0.5f;
		int a = -1;
		int b = -1;
	};

	struct Pending {
		int panel = -1;
		int leaf = -1;
		DockEdge edge = DockEdge::Center;
	};

	struct PendingClose {
		int leaf = -1;
		int panel = -1;
	};

	bool valid(int node) const { return node >= 0 && node < nodeCount(); }
	bool validPanel(int panelId) const { return panelId >= 0 && panelId < panelCount(); }

	// 关闭页签：从叶子里摘掉面板（绘制结束后统一应用）
	void closePanel(int leaf, int panelId) {
		if (!isLeaf(leaf)) return;
		auto& np = nodes_[static_cast<std::size_t>(leaf)].panels;
		np.erase(std::remove(np.begin(), np.end(), panelId), np.end());
		nodes_[static_cast<std::size_t>(leaf)].active = 0;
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
				for (const int id : n.panels) {
					if (!validPanel(id)) return false;   // 叶子面板 id 越界
				}
				continue;
			}
			if (n.a < 0 || n.a >= count || n.b < 0 || n.b >= count) return false;   // 子节点索引越界
			if (n.a == i || n.b == i || n.a == n.b) return false;                   // 自引用 / 同一子节点两次
			if (!std::isfinite(n.ratio)) return false;                              // 比例必须是有限数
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

	int newNode(bool leaf) {
		Node n;
		n.leaf = leaf;
		nodes_.push_back(std::move(n));
		return static_cast<int>(nodes_.size()) - 1;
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
			ratio = std::clamp(ratio + (horizontal ? d.x : d.y) / usable, 0.1f, 0.9f);
		}
		backend::PopID();
	}

	void drawLeaf(int idx, const Node& n, const Rect& local) {
		const float barH = backend::GetFrameHeight();
		const backend::StyleSnapshot style = backend::Style();
		const Color32 barBg = backend::GetStyleColorU32(ColorSlot::MenuBarBg);
		backend::SetCursorPos(Vec2{local.x, local.y});
		const Vec2 barMin = backend::GetCursorScreenPos();
		backend::DrawRectFilled(backend::WindowDrawList(), barMin,
			Vec2{barMin.x + local.w, barMin.y + barH}, barBg);

		// 页签栏
		float x = local.x;
		const int active = n.panels.empty() ? -1 : std::clamp(n.active, 0, static_cast<int>(n.panels.size()) - 1);
		for (int id : n.panels) {
			if (!validPanel(id)) continue;   // 损坏的 panel id：跳过而不是越界访问
			const std::string& title = panels_[static_cast<std::size_t>(id)].title;
			const float tw = backend::CalcTextSize(title).x + style.framePadding.x * 2.0f + 16.0f;
			backend::SetCursorPos(Vec2{x, local.y});
			backend::PushID(id);
			if (backend::Selectable(title, id == active, selectableflags::None, Vec2{tw, barH})) {
				nodes_[static_cast<std::size_t>(idx)].active = static_cast<int>(
					std::find(n.panels.begin(), n.panels.end(), id) - n.panels.begin());
			}
			detail::dockDragSource<int>(title, id);   // 拖页签到别处
			backend::SameLine(0.0f, 0.0f);
			if (backend::SmallButton("x")) {
				// 延迟到本帧绘制结束再改树：迭代中就地 erase 会让后面的 n.panels[active] 越界
				pendingClose_.push_back(PendingClose{idx, id});
				backend::PopID();
				break;
			}
			backend::PopID();
			x += tw + style.itemSpacing.x;
		}

		// 内容区：每个面板独立子窗口（多行文本/标签都在面板内左对齐，且被裁剪）
		const Rect content{local.x, local.y + barH, local.w, std::max(0.0f, local.h - barH)};
		if (active >= 0 && validPanel(n.panels[static_cast<std::size_t>(active)])) {
			const int pid = n.panels[static_cast<std::size_t>(active)];
			backend::SetCursorPos(Vec2{content.x, content.y});
			backend::PushID(pid);
			backend::PushStyleVarVec2(StyleVar::WindowPadding, Vec2{0.0f, 0.0f});
			if (backend::BeginChild("##panel", Vec2{std::max(1.0f, content.w), std::max(1.0f, content.h)},
					childflags::None, winflags::NoScrollbar | winflags::NoScrollWithMouse)) {
				panels_[static_cast<std::size_t>(pid)].draw(Rect{0.0f, 0.0f, content.w, content.h});
			}
			backend::EndChild();
			backend::PopStyleVar();
			backend::PopID();
		}

		// 拖拽中：叶子四边出现停靠热区
		if (detail::isDragDropActive()) {
			const float bw = std::min(64.0f, local.w * 0.25f);
			const float bh = std::min(64.0f, local.h * 0.25f);
			// 中心 = 并入本页签组；四边 = 分割停靠（后画的热区优先，边缘覆盖中心）
			const DockEdge edges[5] = {DockEdge::Center, DockEdge::Left, DockEdge::Right, DockEdge::Top, DockEdge::Bottom};
			const Rect zones[5] = {
				Rect{local.x + bw, local.y + bh, std::max(1.0f, local.w - bw * 2.0f), std::max(1.0f, local.h - bh * 2.0f)},
				Rect{local.x, local.y, bw, local.h},
				Rect{local.x + local.w - bw, local.y, bw, local.h},
				Rect{local.x, local.y, local.w, bh},
				Rect{local.x, local.y + local.h - bh, local.w, bh},
			};
			for (int i = 0; i < 5; ++i) {
				backend::SetCursorPos(Vec2{zones[i].x, zones[i].y});
				backend::PushID(idx * 16 + i + 8);
				backend::InvisibleButton("##dock", Vec2{std::max(1.0f, zones[i].w), std::max(1.0f, zones[i].h)});
				if (backend::BeginDragDropTarget()) {
					const DragDropPayload payload = backend::AcceptDragDropPayload(detail::dockPayloadType<int>());
					if (payload && payload.size == sizeof(int)) {
						pending_.push_back(Pending{*static_cast<const int*>(payload.data), idx, edges[i]});
					}
					backend::EndDragDropTarget();
				}
				backend::PopID();
			}
		}
	}

	std::vector<Node> nodes_{Node{}};   // 0 = 根（初始为叶子）
	std::vector<Panel> panels_;
	int root_ = 0;
	std::vector<Pending> pending_;
	std::vector<PendingClose> pendingClose_;
};

} // namespace Mk::wg2
