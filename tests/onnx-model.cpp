#include "runtime/onnx-edge.hpp"
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <vector>
int main(int argc, char **argv)
{
	if (argc != 4 && argc != 5)
		return 2;
	using starter::runtime::OnnxEdge;
	try {
		OnnxEdge model(argv[1], argv[2], std::string(argv[3]) == "cuda", argc == 5 ? argv[4] : nullptr);
		constexpr uint32_t w = 160, h = 96;
		std::vector<uint8_t> input(w * h * 4), out(input.size()), other(input.size());
		for (uint32_t y = 0; y < h; ++y)
			for (uint32_t x = 0; x < w; ++x) {
				const auto i = (y * w + x) * 4;
				input[i] = x < 80 ? 20 : 240;
				input[i + 1] = y < 48 ? 15 : 200;
				input[i + 2] = (x + y) % 256;
				input[i + 3] = 255;
			}
		if (!model.process(input.data(), out.data(), w, h))
			return 3;
		auto changed = 0u;
		unsigned lo = 255, hi = 0;
		for (size_t i = 0; i < out.size(); i += 4) {
			if (out[i] != out[i + 1] || out[i] != out[i + 2] || out[i + 3] != 255)
				return 4;
			lo = std::min(lo, unsigned(out[i]));
			hi = std::max(hi, unsigned(out[i]));
			changed += out[i] != input[i];
		}
		if (changed < w * h / 2 || hi - lo < 20)
			return 5;
		if (!model.process(input.data(), other.data(), w, h) || out != other)
			return 6;
		if (std::string(argv[3]) == "cuda" && std::getenv("STARTER_TEST_CUDA_BINDING")) {
			OnnxEdge bound(argv[1], argv[2], true, nullptr, true);
			if (!bound.device_bound() || !bound.compute_stream() || bound.host_transfer_bytes() != 0)
				return 11;
			for (unsigned frame = 0; frame < 5; ++frame) {
				for (size_t i = 0; i < input.size(); i += 4) {
					input[i] = uint8_t(input[i] + frame * 31);
					input[i + 3] = uint8_t(255 - (i / 4) % 127);
				}
				if (!model.process(input.data(), out.data(), w, h) ||
				    !bound.process(input.data(), other.data(), w, h))
					return 12;
				for (size_t i = 0; i < out.size(); ++i)
					if (std::abs(int(out[i]) - int(other[i])) > 1)
						return 13;
			}
			if (bound.host_transfer_bytes() !=
			    size_t(bound.model_width()) * bound.model_height() * 4 * sizeof(float))
				return 14;
			std::puts(
				"ONNX CUDA binding: PASS (private stream, lazy pinned transfers, changing input, alpha, reference parity)");
		}
		// Model output format changes storage, not premultiplied pixels.
		std::vector<uint8_t> compact(w * h * 2);
		for (size_t i = 0; i < input.size(); i += 4)
			input[i + 3] = uint8_t(i / 4 % 256);
		if (!model.process(input.data(), out.data(), w, h) ||
		    !model.process(input.data(), compact.data(), w, h, 2))
			return 15;
		for (size_t i = 0; i < compact.size() / 2; ++i)
			if (compact[i * 2] != out[i * 4] || compact[i * 2 + 1] != out[i * 4 + 3])
				return 16;
		if (model.process(input.data(), compact.data(), w, h, 3))
			return 17;
		std::puts("ONNX compact output: PASS (gray and alpha byte parity)");
		const auto start = std::chrono::steady_clock::now();
		for (unsigned i = 0; i < 10; ++i)
			if (!model.process(input.data(), other.data(), w, h))
				return 9;
		const double ms =
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() /
			10;
		std::printf("ONNX warm mean: %.3f ms (10 model calls, preprocessing + Run + output conversion)\n", ms);
		if (argc == 5)
			std::printf("ONNX profile: %s\n", model.end_profile().c_str());
		std::printf("ONNX actual model: PASS (%s, %ux%u, changed=%u range=%u..%u)\n", argv[3], w, h, changed,
			    lo, hi);
		try {
			OnnxEdge missing(argv[1], "/nonexistent/model.onnx", false);
			return 7;
		} catch (...) {
		}
		try {
			OnnxEdge missing("/nonexistent/runtime.so", argv[2], false);
			return 8;
		} catch (...) {
		}
		if (!model.runtime_has_cuda()) {
			bool rejected = false;
			try {
				OnnxEdge unavailable(argv[1], argv[2], true);
			} catch (const std::exception &e) {
				rejected = std::string(e.what()) == "Required CUDA execution provider unavailable";
			}
			if (!rejected)
				return 10;
			std::puts("ONNX unavailable CUDA: PASS (clean rejection, no CPU substitution)");
		}
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "%s\n", e.what());
		return 1;
	}
}
