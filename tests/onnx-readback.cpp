#include "runtime/onnx-edge.hpp"
#include <cstdlib>
#include <cstdio>
#include <vector>
extern "C" bool starter_test_onnx_expected(uint8_t *out, uint32_t w, uint32_t h) noexcept
{
	try {
		const char *runtime = std::getenv("STARTER_ONNX_RUNTIME"),
			   *model = std::getenv("STARTER_TEST_ONNX_MODEL");
		const char *provider = std::getenv("STARTER_TEST_ONNX_PROVIDER");
		if (!runtime || !model || !provider)
			return false;
		starter::runtime::OnnxEdge session(runtime, model, std::string(provider) == "cuda");
		std::vector<uint8_t> input(size_t(w) * h * 4);
		for (size_t i = 0; i < input.size(); i += 4) {
			input[i] = 100;
			input[i + 1] = 50;
			input[i + 2] = 20;
			input[i + 3] = 255;
		}
		return session.process(input.data(), out, w, h);
	} catch (const std::exception &e) {
		std::fprintf(stderr, "Expected ONNX frame failed: %s\n", e.what());
		return false;
	}
}
