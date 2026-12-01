// Test-only bridge: owned actual OBS readback bytes -> CPU worker -> CHW.
#include "runtime/pixel-preprocess.hpp"
#include <array>
#include <cstdio>
#include <thread>

extern "C" bool starter_test_readback_tensor(const uint8_t *bytes, size_t len, uint32_t w, uint32_t h, size_t stride,
					     const uint8_t *expected) noexcept
{
	using namespace starter::runtime::pixels;
	bool ok = false;
	try {
		std::thread worker([&] {
			constexpr uint32_t dw = 9, dh = 7;
			constexpr size_t plane = dw * dh;
			std::array<float, 3 * plane> result{};
			const Norm norm{{1.f / 255, 0.017f, -0.005f}, {-1, 0.2f, 1}};
			ok = tensor({bytes, len, w, h, stride, false}, {result.data(), result.size(), dw, dh}, norm);
			for (unsigned c = 0; c < 3 && ok; ++c) {
				const float wanted = expected[c] * norm.scale[c] + norm.bias[c];
				const float tolerance = std::abs(norm.scale[c]) + 1e-6f;
				for (size_t i = 0; i < plane; ++i)
					ok = ok && std::abs(result[c * plane + i] - wanted) <= tolerance;
			}
		});
		worker.join();
	} catch (...) {
		return false;
	}
	std::fprintf(stderr, "Starter GPU tensor readback: %s (%s, owned pixels on CPU worker)\n", ok ? "PASS" : "FAIL",
#ifdef STARTER_RUST_PIXELS
		     "Rust"
#else
		     "C++"
#endif
	);
	return ok;
}
