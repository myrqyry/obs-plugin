// Isolated preprocessing benchmark, not inference or OBS render timing.
#include "runtime/pixel-preprocess.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
using namespace starter::runtime::pixels;
using Clock = std::chrono::steady_clock;
volatile double sink = 0;
template<class Fn> double measure(Fn fn, unsigned count)
{
	double times[5];
	for (auto &time : times) {
		auto start = Clock::now();
		for (unsigned i = 0; i < count; ++i) {
			asm volatile("" ::: "memory");
			sink = sink + fn(i);
		}
		time = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / count;
	}
	std::sort(times, times + 5);
	return times[2];
}
[[gnu::noinline]] void normalize(const uint8_t *rgb, float *out, size_t n, Norm norm)
{
	for (size_t i = 0; i < n; ++i)
		for (unsigned c = 0; c < 3; ++c)
			out[c * n + i] = rgb[i * 3 + c] * norm.scale[c] + norm.bias[c];
}
int main()
{
	constexpr unsigned sw = 1920, sh = 1080;
	const size_t stride = sw * 4 + 16;
	std::vector<uint8_t> src(stride * sh);
	uint32_t seed = 19;
	for (auto &b : src) {
		seed = seed * 1664525u + 1013904223u;
		b = static_cast<uint8_t>(seed >> 24);
	}
	const ImageView image{src.data(), src.size(), sw, sh, stride, true};
	const Norm norm{{1.f / 255, 0.017f, 0.005f}, {-1, 0.2f, -0.5f}};
	for (auto dim : {std::array<unsigned, 2>{224, 224}, {640, 360}, {1920, 1080}}) {
		const auto w = dim[0], h = dim[1];
		const size_t n = size_t(w) * h;
		std::vector<uint8_t> rgb(n * 3), rgb_ref(n * 3);
		std::vector<float> out(n * 3), expected(n * 3);
		const RgbView rgb_view{rgb.data(), rgb.size(), w, h, w * 3};
		const TensorView tensor_view{out.data(), out.size(), w, h};
		if (!reference_resize_rgb(image, {rgb_ref.data(), rgb_ref.size(), w, h, w * 3}) ||
		    !resize_rgb(image, rgb_view) || rgb != rgb_ref || !tensor(image, tensor_view, norm))
			return 1;
		normalize(rgb_ref.data(), expected.data(), n, norm);
		if (out != expected)
			return 2;
		const auto iterations = w == 1920 ? 30u : 100u;
		const auto cpp = measure(
			[&](unsigned i) {
				reference_resize_rgb(image, {rgb_ref.data(), rgb_ref.size(), w, h, w * 3});
				normalize(rgb_ref.data(), expected.data(), n, norm);
				return expected[i * 131 % (n * 3)];
			},
			iterations);
		const auto separate = measure(
			[&](unsigned i) {
				resize_rgb(image, rgb_view);
				normalize(rgb.data(), out.data(), n, norm);
				return out[i * 131 % (n * 3)];
			},
			iterations);
		const auto fused = measure(
			[&](unsigned i) {
				tensor(image, tensor_view, norm);
				return out[i * 131 % (n * 3)];
			},
			iterations);
		const auto convert_cpp = measure(
			[&](unsigned i) {
				reference_resize_rgb(image, {rgb_ref.data(), rgb_ref.size(), w, h, w * 3});
				return rgb_ref[i * 131 % (n * 3)];
			},
			iterations);
		const auto convert_rust = measure(
			[&](unsigned i) {
				resize_rgb(image, rgb_view);
				return rgb[i * 131 % (n * 3)];
			},
			iterations);
		std::printf(
			"1920x1080 -> %ux%u: C++ two-stage %.4f ms, Rust RGB + C++ normalize %.4f ms, Rust fused %.4f ms; RGB resize C++ %.4f ms, Rust %.4f ms\n",
			w, h, cpp, separate, fused, convert_cpp, convert_rust);
	}
	std::printf("checksum %.4f\n", sink);
}
