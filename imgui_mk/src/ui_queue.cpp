module;
#include <cstdio>

module mkui;
import std;
import :window;

namespace Mk {

bool UiPoster::enqueue(std::move_only_function<void()>&& task) const {
	auto queue = queue_.lock();
	return queue && task && queue->enqueue(std::move(task));
}

namespace wg2::detail {

bool UiQueue::enqueue(Task&& task) {
	// 在锁外构造节点。提交时只转移链表节点，避免在锁内移动或析构用户捕获。
	std::list<Task> incoming;
	incoming.emplace_back(std::move(task));
	bool notify = false;
	{
		std::lock_guard lock(mutex_);
		if (closed_ || queued_ == capacity_) return false;
		++queued_;
		notify = pending_.empty();
		pending_.splice(pending_.end(), incoming);
	}
	// 入队即成功。唤醒失败时，主循环仍会在下一次事件或有限超时后取走任务。
	if (notify && !notify_()) {
		std::fprintf(stderr, "[mkui][post %u:%llu] event notification failed, task queued\n",
			unsigned(id_.slot), static_cast<unsigned long long>(id_.generation));
	}
	return true;
}

bool UiQueue::pending() const {
	std::lock_guard lock(mutex_);
	return !pending_.empty();
}

void UiQueue::prepareBatch() {
	constexpr std::size_t batchLimit = 64;
	std::lock_guard lock(mutex_);
	if (pending_.empty() || !ready_.empty()) return;
	if (pending_.size() <= batchLimit) {
		ready_.splice(ready_.end(), pending_);
	} else {
		auto end = std::next(pending_.begin(), batchLimit);
		ready_.splice(ready_.end(), pending_, pending_.begin(), end);
	}
}

bool UiQueue::runOne() {
	if (ready_.empty()) return false;
	// 任务可能直接 close()，先把正在运行的对象移出可取消的批次。
	Task task = std::move(ready_.front());
	ready_.pop_front();
	{ std::lock_guard lock(mutex_); --queued_; }
	try {
		task();
	}
	catch (const std::exception& e) {
		std::fprintf(stderr, "[mkui][post %u:%llu] callback failed: %s\n", unsigned(id_.slot), static_cast<unsigned long long>(id_.generation), e.what());
	}
	catch (...) {
		std::fprintf(stderr, "[mkui][post %u:%llu] callback threw an unknown exception\n", unsigned(id_.slot), static_cast<unsigned long long>(id_.generation));
	}
	return true;
}

void UiQueue::stop() {
	{
		std::lock_guard lock(mutex_);
		if (closed_) return;
		closed_ = true;
		queued_ = 0;
		ready_.splice(ready_.end(), pending_);
	}
	// 捕获对象的析构也可能再次投递。
	ready_.clear();
}

} // namespace wg2::detail
} // namespace Mk
