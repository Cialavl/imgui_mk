module mkui;
import std;
import :types;
import :widget;
import :window;
import :engine;

namespace Mk {

NodeView::operator bool() const { return engine_ || window_ || (node_ && node_->object); }
NodeKind NodeView::kind() const {
	if (engine_) return NodeKind::Engine;
	if (window_) return NodeKind::Window;
	return node_ && node_->first ? NodeKind::Layout : NodeKind::Widget;
}
const void* NodeView::address() const {
	if (node_) return node_->object;
	if (window_) return window_;
	return engine_;
}
Mk::WindowCore* NodeView::window() const { return node_ ? node_->owner : window_; }
Mk::WindowCore* NodeView::rootWindow() const {
	auto* w = window();
	return w ? engine().getWindow(w->rootId()) : nullptr;
}
NodeView NodeView::parent() const {
	if (node_) return node_->parent ? NodeView(node_->parent) : NodeView(node_->owner);
	if (!window_) return {};
	return window_->isRoot() ? engine().node() : NodeView(engine().getWindow(window_->parentId()));
}
void NodeView::visitChildren(const std::function<void(NodeView)>& fn) const {
	if (node_) {
		wg2::detail::RenderScope read;
		std::vector<wg2::Chrome*> snapshot;
		for (auto* p = node_->first; p; p = p->next) snapshot.push_back(p);
		for (auto* child : snapshot)
			if (child->parent == node_ && child->object) fn(NodeView(child));
	} else if (window_) {
		window_->m_Impl->visit(fn);
		for (auto id : window_->childrenIds()) if (auto* child = engine().getWindow(id)) fn(child->node());
	} else if (engine_) {
		engine_->checkThread();
		std::vector<WindowId> roots;
		for (const auto& slot : engine_->slots_)
			if (slot.owner && slot.owner->native.isRoot()) roots.push_back(slot.owner->native.id());
		for (auto id : roots) if (auto* w = engine_->getWindow(id)) fn(w->node());
	}
}

void wg2::Chrome::invalidate(Dirty reason) {
	if (reason == Dirty::None) return;
	if (reason == Dirty::Structure)
		reason = static_cast<Dirty>(std::to_underlying(reason) | std::to_underlying(Dirty::MeasureLayout));
	const auto mask = std::to_underlying(reason) | std::to_underlying(Dirty::Paint);
	const bool wake = owner && !owner->pendingChanges_;
	for (auto* p = this; p; p = p->parent) {
		const auto previous = std::to_underlying(p->dirty);
		if (p != this && p->pendingLink && (previous & mask) == mask && !p->hintCache.valid) break;
		p->dirty = static_cast<Dirty>(previous | mask);
		if (owner && !p->pendingLink) {
			if (detail::layoutSample) ++detail::layoutSample->dirty;
			p->pendingLink = &owner->pendingChanges_;
			p->pendingNext = owner->pendingChanges_;
			if (p->pendingNext) p->pendingNext->pendingLink = &p->pendingNext;
			owner->pendingChanges_ = p;
		}
		if (reason == Dirty::Paint) break;
		++p->version;
		p->hintCache.valid = false;
		if (p != this && p->hasCold()) {
			const auto& s = p->sizeOrEmpty();
			if ((s.fixedW >= 0 || s.fixedWEm >= 0) && (s.fixedH >= 0 || s.fixedHEm >= 0)) break;
		}
	}
	if (wake) owner->requestFrame();
}

} // namespace Mk
