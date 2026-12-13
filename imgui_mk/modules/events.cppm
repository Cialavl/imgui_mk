export module mkui:events;
import std;
import :style;

// 框架层事件通道：类型化、同步派发、组件之间不互相持有引用
//
//   auto sub = bus.on<Ev>([this](const Ev& e) { ... });   // 订阅（RAII 句柄）
//   bus.emit(Ev{...});                                      // 发布
//   sub.reset();  // 或句柄析构时自动退订
//
// 组件通过引用接收 EventBus（见各组件 init 的签名），不直接碰引擎单例。

export namespace Mk {

// 应用可在当前窗口发布换肤请求。主窗口设置生效后，引擎同步未覆盖主题的窗口。
struct ThemeChanged {
	wg2::Theme theme;
};

namespace wg2::detail {
struct EventHandlers {
	struct Entry {
		std::uint64_t id;
		std::function<void(const void*)> fn;
		bool active = true;
	};
	std::unordered_map<std::type_index, std::vector<std::shared_ptr<Entry>>> entries;

	void remove(std::type_index type, std::uint64_t id) {
		auto it = entries.find(type);
		if (it == entries.end()) return;
		auto pos = std::ranges::find_if(it->second, [id](const auto& entry) { return entry->id == id; });
		if (pos == it->second.end()) return;
		auto removed = std::move(*pos);
		removed->active = false;
		it->second.erase(pos);
		if (it->second.empty()) entries.erase(it);
	}
};
} // namespace wg2::detail

// 订阅只弱引用本次注册的表。窗口关闭或整个事件通道清空后，外部句柄自动失效。
class EventSubscription {
public:
	EventSubscription() = default;
	~EventSubscription() { reset(); }
	EventSubscription(const EventSubscription&) = delete;
	EventSubscription& operator=(const EventSubscription&) = delete;
	EventSubscription(EventSubscription&&) noexcept = default;
	EventSubscription& operator=(EventSubscription&& other) noexcept {
		if (this != &other) {
			reset();
			handlers_ = std::move(other.handlers_);
			type_ = other.type_;
			entry_ = std::move(other.entry_);
		}
		return *this;
	}

	void reset() {
		auto handlers = handlers_.lock();
		handlers_.reset();
		if (auto entry = entry_.lock(); handlers && entry) handlers->remove(type_, entry->id);
		entry_.reset();
	}
	bool valid() const {
		auto entry = entry_.lock();
		return !handlers_.expired() && entry && entry->active;
	}

private:
	friend class EventBus;
	EventSubscription(const std::shared_ptr<wg2::detail::EventHandlers>& handlers,
			std::type_index type, const std::shared_ptr<wg2::detail::EventHandlers::Entry>& entry)
		: handlers_(handlers), type_(type), entry_(entry) {}

	std::weak_ptr<wg2::detail::EventHandlers> handlers_;
	std::type_index type_{typeid(void)};
	std::weak_ptr<wg2::detail::EventHandlers::Entry> entry_;
};

class EventBus {
public:
	EventBus() = default;
	EventBus(const EventBus&) = delete;
	EventBus& operator=(const EventBus&) = delete;

	template<class E>
	[[nodiscard]] EventSubscription on(std::function<void(const E&)> fn) {
		if (!handlers_) handlers_ = std::make_shared<wg2::detail::EventHandlers>();
		auto entry = std::make_shared<wg2::detail::EventHandlers::Entry>();
		entry->id = ++nextId_;
		entry->fn = [fn = std::move(fn)](const void* p) { fn(*static_cast<const E*>(p)); };
		handlers_->entries[typeid(E)].push_back(entry);
		return EventSubscription(handlers_, typeid(E), entry);
	}

	template<class E>
	void emit(const E& event) {
		if (!handlers_) return;
		auto it = handlers_->entries.find(typeid(E));
		if (it == handlers_->entries.end()) return;
		// 只快照注册身份。退订和清空立刻生效，新订阅从下一次 emit 开始接收。
		std::weak_ptr lifetime = handlers_;
		using Entry = wg2::detail::EventHandlers::Entry;
		std::vector<std::weak_ptr<Entry>> batch(it->second.begin(), it->second.end());
		for (auto& pending : batch) {
			if (lifetime.expired()) break;
			if (auto entry = pending.lock(); entry && entry->active) entry->fn(&event);
		}
	}

	void unsubscribe(std::type_index type, std::uint64_t id) {
		if (handlers_) handlers_->remove(type, id);
	}
	void clear() { handlers_.reset(); }

private:
	std::shared_ptr<wg2::detail::EventHandlers> handlers_;
	std::uint64_t nextId_{};
};

} // namespace Mk
