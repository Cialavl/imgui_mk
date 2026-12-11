module mkui_bench;

import std;
import mkui;
import mkui_test_support;

// wg2 微基准（不进 ctest，手动运行）：文本度量 / 截断的每帧成本。
//
// 目的：验证「跨帧文本度量缓存」的收益。同一进程内对比两条路径：
//   · 命中路径：同一批文本重复测量 —— 等价于优化后的稳态（缓存命中）
//   · 未命中路径：每帧换一批文本 —— 等价于优化前（帧号做 key，每帧必然 miss）
// 两者之比就是该优化的实际加速比，不受机器噪声/页面差异影响。
//
// 用法：wg2_bench
//       条数/帧数经环境变量覆盖：WG2_BENCH_TEXTS（默认 512）、WG2_BENCH_FRAMES（默认 300）。
// 离线上下文由测试夹具模块（wg2test::Harness）提供：不依赖 GLFW/GL。

namespace {

using Mk::wg2::detail::cachedTextSize;
using Mk::wg2::detail::ellipsize;

struct Corpus {
	std::vector<std::string> base;    // 稳态：每帧都一样
	std::vector<std::string> churn;   // 未命中：每帧换一条

	void build(int n) {
		base.reserve(static_cast<std::size_t>(n));
		churn.reserve(static_cast<std::size_t>(n));
		for (int i = 0; i < n; ++i) {
			base.push_back("导航项 " + std::to_string(i) + " · 一段中等长度的中文标题");
			churn.push_back(base.back());
		}
	}
	void mutate(int frame) {
		for (std::size_t i = 0; i < churn.size(); ++i) {
			churn[i] = "导航项 " + std::to_string(static_cast<long long>(i) + frame * 100003) + " · 一段中等长度的中文标题";
		}
	}
};

// 一帧作用域：开帧/建宿主窗口 → 测量 → 关窗/提交，全程走夹具模块的离线上下文。
struct FrameScope {
	explicit FrameScope(wg2test::Harness& harness) : harness_(harness) { harness_.beginFrame(); }
	~FrameScope() { harness_.endFrame(); }
	FrameScope(const FrameScope&) = delete;
	FrameScope& operator=(const FrameScope&) = delete;

private:
	wg2test::Harness& harness_;
};

template <class F>
double bench(wg2test::Harness& harness, const char* name, int texts, int frames, F&& body) {
	for (int f = 0; f < 10; ++f) {   // 预热
		FrameScope fs(harness);
		body(f);
	}
	const auto t0 = std::chrono::steady_clock::now();
	for (int f = 0; f < frames; ++f) {
		FrameScope fs(harness);
		body(f);
	}
	const double total = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - t0).count();
	const double perFrame = total / static_cast<double>(frames);
	std::printf("%-34s %7.3f ms/frame   %6.2f us/条\n", name, perFrame,
		perFrame * 1000.0 / static_cast<double>(texts));
	return perFrame;
}

// 环境变量读取正整数（缺省/非法时用 fallback；至少为 1，避免除零）
int envPositiveInt(const char* name, int fallback) {
	const char* raw = std::getenv(name);
	const int value = (raw && *raw) ? std::atoi(raw) : fallback;
	return value > 0 ? value : fallback;
}

} // namespace

int runBench() {
	const int texts = envPositiveInt("WG2_BENCH_TEXTS", 512);
	const int frames = envPositiveInt("WG2_BENCH_FRAMES", 300);

	// 离线上下文（默认字体 / 主题 / 伪纹理），与单元测试同一套夹具
	wg2test::Harness harness;
	wg2test::setDisplaySize(Mk::wg2::Vec2(1280.0f, 800.0f));

	Corpus corpus;
	corpus.build(texts);

	std::printf("== wg2 微基准：%d 条文本 × %d 帧 ==\n", texts, frames);

	const double hit = bench(harness, "cachedTextSize（缓存命中）", texts, frames, [&](int) {
		for (const auto& t : corpus.base) cachedTextSize(t);
	});
	const double miss = bench(harness, "cachedTextSize（每帧未命中）", texts, frames, [&](int f) {
		corpus.mutate(f);
		for (const auto& t : corpus.churn) cachedTextSize(t);
	});
	std::printf("  -> 度量缓存加速比 %.2fx\n\n", miss / (hit > 1e-9 ? hit : 1e-9));

	const double ehit = bench(harness, "ellipsize（缓存命中）", texts, frames, [&](int) {
		for (const auto& t : corpus.base) ellipsize(t, 160.0f);
	});
	const double emiss = bench(harness, "ellipsize（每帧未命中）", texts, frames, [&](int f) {
		corpus.mutate(f);
		for (const auto& t : corpus.churn) ellipsize(t, 160.0f);
	});
	std::printf("  -> 截断加速比 %.2fx\n", emiss / (ehit > 1e-9 ? ehit : 1e-9));

	return 0;
}
