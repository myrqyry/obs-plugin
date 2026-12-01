// Isolated kernel benchmark; not a claim about OBS frame-time latency.
#include "runtime/pixel-kernels.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

using namespace starter::runtime;
using Clock = std::chrono::steady_clock;
volatile uint64_t sink = 0;

[[gnu::noinline]] void cpp_sum(const uint8_t *p, size_t count, uint64_t (&out)[4])
{
	pixels::reference_sums(p, count, out);
}
[[gnu::noinline]] void cpp_gray(const uint8_t *p, uint8_t *q, size_t count, uint32_t strength)
{
	pixels::reference_gray(p, q, count, strength, false);
}

template<class Fn> double measure(Fn fn)
{
	double times[5];
	for (auto &time : times) {
		const auto start = Clock::now();
		for (unsigned i = 0; i < 100; ++i)
			sink = sink + fn(i);
		time = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / 100;
	}
	std::sort(times, times + 5);
	return times[2];
}

int main()
{
	std::printf("Rust dispatch: %s\n", starter_pixels_backend_v1() == 2 ? "AVX2" : "scalar");
	for (size_t count : {size_t(1280 * 720), size_t(1920 * 1080)}) {
		std::vector<uint8_t> src(count * 4), cpp(src.size()), rust(src.size());
		uint32_t seed = 19;
		for (auto &p : src) {
			seed = seed * 1664525u + 1013904223u;
			p = static_cast<uint8_t>(seed >> 24);
		}
		uint64_t a[4], b[4];
		cpp_sum(src.data(), count, a);
		if (!starter_pixels_sums_v1(src.data(), src.size(), b) || !std::equal(a, a + 4, b))
			return 1;
		const auto cpp_time = measure([&](unsigned i) {
			asm volatile("" ::: "memory");
			cpp_sum(src.data(), count, a);
			return a[i % 4];
		});
		const auto rust_time = measure([&](unsigned i) {
			starter_pixels_sums_v1(src.data(), src.size(), b);
			return b[i % 4];
		});
		std::printf("%zu pixels sums: C++ %.4f ms, Rust %.4f ms\n", count, cpp_time, rust_time);
		for (uint32_t strength : {63u, 100u}) {
			cpp_gray(src.data(), cpp.data(), count, strength);
			if (!starter_pixels_gray_v1(src.data(), src.size(), rust.data(), rust.size(), strength, 0) ||
			    cpp != rust)
				return 2;
			const auto c = measure([&](unsigned i) {
				asm volatile("" ::: "memory");
				cpp_gray(src.data(), cpp.data(), count, strength);
				return cpp[i * 131];
			});
			const auto r = measure([&](unsigned i) {
				starter_pixels_gray_v1(src.data(), src.size(), rust.data(), rust.size(), strength, 0);
				return rust[i * 131];
			});
			std::printf("%zu pixels gray %u%%: C++ %.4f ms, Rust %.4f ms\n", count, strength, c, r);
		}
	}
	std::printf("checksum %llu\n", static_cast<unsigned long long>(sink));
}
