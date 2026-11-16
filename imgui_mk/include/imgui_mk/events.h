#pragma once
// 框架层事件通道：类型化、同步派发、组件之间不互相持有引用
//
//   auto sub = bus.on<Ev>([this](const Ev& e) { ... });   // 订阅（RAII 句柄）
//   bus.emit(Ev{...});                                      // 发布
//   sub.reset();  // 或句柄析构时自动退订
//
// 组件通过引用接收 EventBus（见各组件 init 的签名），不直接碰引擎单例。
#include <algorithm>
#include <cstdint>
#include <functional>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>
#include <imgui_mk/ui/wg2/style.h>

namespace Mk {

// 换肤：框架在 setTheme 时自动广播，组件按需订阅
struct ThemeChanged {
	Mk::wg2::Theme theme;
};

class EventBus;

// 订阅句柄：RAII——析构/ reset() 即退订；可移动、不可拷贝。
// 组件把它作为成员持有，对象销毁时自动解除注册，避免回调进已销毁对象。
class EventSubscription {
public:
	EventSubscription() = default;
	~EventSubscription() { reset(); }
	EventSubscription(const EventSubscription&) = delete;
	EventSubscription& operator=(const EventSubscription&) = delete;

	EventSubscription(EventSubscription&& other) noexcept
		: m_Bus(other.m_Bus), m_Type(other.m_Type), m_Id(other.m_Id) {
		other.m_Bus = nullptr;
	}
	EventSubscription& operator=(EventSubscription&& other) noexcept {
		if (this != &other) {
			reset();
			m_Bus = other.m_Bus;
			m_Type = other.m_Type;
			m_Id = other.m_Id;
			other.m_Bus = nullptr;
		}
		return *this;
	}

	void reset();
	bool valid() const { return m_Bus != nullptr; }

private:
	friend class EventBus;
	EventSubscription(EventBus* bus, std::type_index type, std::uint64_t id)
		: m_Bus(bus), m_Type(type), m_Id(id) {}

	EventBus* m_Bus = nullptr;
	std::type_index m_Type{typeid(void)};
	std::uint64_t m_Id = 0;
};

class EventBus {
public:
	// 订阅：返回 RAII 句柄（可忽略返回值——句柄析构时退订；需要生命周期控制时存成员）
	template<class E>
	EventSubscription on(std::function<void(const E&)> fn) {
		const std::uint64_t id = ++m_NextId;
		m_Handlers[typeid(E)].push_back(Entry{
			id, [fn = std::move(fn)](const void* p) { fn(*static_cast<const E*>(p)); }});
		return EventSubscription(this, typeid(E), id);
	}

	template<class E>
	void emit(const E& e) {
		const auto it = m_Handlers.find(typeid(E));
		if (it == m_Handlers.end()) return;
		auto handlers = it->second;   // 拷贝：回调里允许继续 on/emit
		for (auto& h : handlers) h.fn(&e);
	}

	// 按 (类型, 订阅 id) 退订（EventSubscription 内部使用）
	void unsubscribe(std::type_index type, std::uint64_t id) {
		const auto it = m_Handlers.find(type);
		if (it == m_Handlers.end()) return;
		auto& vec = it->second;
		vec.erase(std::remove_if(vec.begin(), vec.end(),
			[id](const Entry& e) { return e.id == id; }), vec.end());
		if (vec.empty()) m_Handlers.erase(it);
	}

	void clear() { m_Handlers.clear(); }

private:
	struct Entry {
		std::uint64_t id = 0;
		std::function<void(const void*)> fn;
	};
	std::unordered_map<std::type_index, std::vector<Entry>> m_Handlers;
	std::uint64_t m_NextId = 0;
};

inline void EventSubscription::reset() {
	if (m_Bus) {
		m_Bus->unsubscribe(m_Type, m_Id);
		m_Bus = nullptr;
	}
}

} // namespace Mk
