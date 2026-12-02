#include "runtime/onnx-edge.hpp"
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <vector>
#include <fstream>
static bool test_modnet(const char *runtime, const char *path, bool cuda)
{
	using namespace starter::runtime;
	const auto contract = ModelContract::modnet();
	OnnxEdge model(runtime, path, cuda, nullptr, false, contract);
	if (!model.direct_gl_compatible() || model.model_width() != 256 || model.model_height() != 256)
		return false;
	std::vector<uint8_t> input(256 * 256 * 4), out(input.size()), other(input.size()), compact(input.size() / 2);
	for (unsigned y = 0; y < 256; ++y)
		for (unsigned x = 0; x < 256; ++x) {
			auto *p = input.data() + (y * 256 + x) * 4;
			p[0] = uint8_t(x * 3 + y);
			p[1] = uint8_t(y * 5 + x);
			p[2] = uint8_t(x + y * 7);
			p[3] = uint8_t(x + y * 3);
		}
	if (!model.process(input.data(), out.data(), 256, 256) ||
	    !model.process(input.data(), compact.data(), 256, 256, 2))
		return false;
	unsigned distinct = 0, peak = 0;
	for (size_t i = 0; i < out.size(); i += 4) {
		if (out[i] != out[i + 1] || out[i] != out[i + 2] || out[i + 3] != input[i + 3] || out[i] > out[i + 3] ||
		    compact[i / 2] != out[i] || compact[i / 2 + 1] != out[i + 3])
			return false;
		distinct += out[i] != 0;
		peak = std::max(peak, unsigned(out[i]));
	}
	// A synthetic color pattern contains no portrait; verify nontrivial
	// response without assuming a large foreground.
	std::printf("MODNet patterned matte: nonzero=%u peak=%u\n", distinct, peak);
	if (!distinct || peak < 4)
		return false;
	if (const char *ref = std::getenv("STARTER_TEST_MODNET_REFERENCE")) {
		std::ifstream file(ref, std::ios::binary);
		file.read(reinterpret_cast<char *>(other.data()), other.size());
		if (!file || file.peek() != std::ifstream::traits_type::eof())
			return false;
		unsigned maxdiff = 0;
		for (size_t i = 0; i < out.size(); ++i)
			maxdiff = std::max(maxdiff, unsigned(std::abs(int(out[i]) - int(other[i]))));
		std::printf("MODNet independent oracle max byte difference: %u\n", maxdiff);
		if (maxdiff > 2)
			return false;
	}
	if (cuda && std::getenv("STARTER_TEST_CUDA_BINDING")) {
		OnnxEdge bound(runtime, path, true, nullptr, true, contract);
		if (!bound.device_bound() || !bound.direct_gl_compatible() ||
		    !bound.process(input.data(), other.data(), 256, 256))
			return false;
		for (size_t i = 0; i < out.size(); ++i)
			if (std::abs(int(out[i]) - int(other[i])) > 2)
				return false;
	}
	bool rejected = false;
	try {
		OnnxEdge wrong(runtime, path, false);
	} catch (const std::exception &) {
		rejected = true;
	}
	if (!rejected)
		return false;
	std::puts(
		"MODNet profile: PASS (actual model, RGB normalization, matte preview, compact parity, wrong-profile rejection)");
	return true;
}
static bool test_animegan(const char *runtime, const char *path, bool cuda)
{
	using namespace starter::runtime;
	const auto contract = ModelContract::animegan();
	OnnxEdge model(runtime, path, cuda, nullptr, false, contract);
	if (!model.direct_gl_compatible() || model.compact_compatible() || model.model_width() != 256 ||
	    model.model_height() != 256)
		return false;
	std::vector<uint8_t> input(256 * 256 * 4), out(input.size()), other(input.size());
	for (unsigned y = 0; y < 256; ++y)
		for (unsigned x = 0; x < 256; ++x) {
			auto *p = input.data() + (y * 256 + x) * 4;
			p[0] = uint8_t(x * 3 + y);
			p[1] = uint8_t(y * 5 + x);
			p[2] = uint8_t(x + y * 7);
			p[3] = uint8_t(x + y * 3);
		}
	if (!model.process(input.data(), out.data(), 256, 256) ||
	    model.process(input.data(), other.data(), 256, 256, 2))
		return false;
	size_t colored = 0;
	for (size_t i = 0; i < out.size(); i += 4) {
		if (out[i + 3] != input[i + 3] || out[i] > out[i + 3] || out[i + 1] > out[i + 3] ||
		    out[i + 2] > out[i + 3])
			return false;
		colored += out[i] != out[i + 1] || out[i + 1] != out[i + 2];
	}
	if (colored < 100)
		return false;
	if (const char *ref = std::getenv("STARTER_TEST_ANIMEGAN_REFERENCE")) {
		std::ifstream file(ref, std::ios::binary);
		file.read(reinterpret_cast<char *>(other.data()), other.size());
		if (!file || file.peek() != std::ifstream::traits_type::eof())
			return false;
		unsigned maxdiff = 0;
		size_t different = 0;
		for (size_t i = 0; i < out.size(); ++i) {
			maxdiff = std::max(maxdiff, unsigned(std::abs(int(out[i]) - int(other[i]))));
			different += out[i] != other[i];
		}
		std::printf("AnimeGAN independent oracle max byte difference: %u, differing bytes: %zu\n", maxdiff,
			    different);
		if (maxdiff > 2)
			return false;
	}
	if (cuda && std::getenv("STARTER_TEST_CUDA_BINDING")) {
		OnnxEdge bound(runtime, path, true, nullptr, true, contract);
		if (!bound.device_bound() || bound.compact_compatible() || !bound.direct_gl_compatible() ||
		    !bound.process(input.data(), other.data(), 256, 256) ||
		    bound.host_transfer_bytes() != 256 * 256 * 6 * sizeof(float))
			return false;
		for (size_t i = 0; i < out.size(); ++i)
			if (std::abs(int(out[i]) - int(other[i])) > 2)
				return false;
		// Change actual input and repeat: resident buffers must not
		// retain stale color output.
		input[0] = 255 - input[0];
		for (size_t i = 0; i < input.size(); i += 4) {
			input[i] = 255 - input[i];
			input[i + 3] = 255 - input[i + 3];
		}
		if (!model.process(input.data(), out.data(), 256, 256) ||
		    !bound.process(input.data(), other.data(), 256, 256))
			return false;
		for (size_t i = 0; i < out.size(); ++i)
			if (std::abs(int(out[i]) - int(other[i])) > 2)
				return false;
	}
	bool rejected = false;
	try {
		OnnxEdge wrong(runtime, path, false, nullptr, false, ModelContract::modnet());
	} catch (const std::exception &) {
		rejected = true;
	}
	if (!rejected)
		return false;
	std::printf(
		"AnimeGAN profile: PASS (actual NHWC image output, %zu colored pixels, preserved alpha, compact rejection)\n",
		colored);
	return true;
}
static bool test_iat(const char *runtime, const char *path, bool cuda, const char *ref)
{
	using namespace starter::runtime;
	const auto contract = ModelContract::iat();
	OnnxEdge model(runtime, path, cuda, nullptr, false, contract);
	if (!model.direct_gl_compatible() || model.compact_compatible() || model.model_width() != 256 ||
	    model.model_height() != 256)
		return false;
	std::vector<uint8_t> input(256 * 256 * 4), out(input.size()), other(input.size());
	for (unsigned y = 0; y < 256; ++y)
		for (unsigned x = 0; x < 256; ++x) {
			auto *p = input.data() + (y * 256 + x) * 4;
			p[0] = uint8_t(x * 3 + y);
			p[1] = uint8_t(y * 5 + x);
			p[2] = uint8_t(x + y * 7);
			p[3] = uint8_t(x + y * 3);
		}
	if (!model.process(input.data(), out.data(), 256, 256) ||
	    model.process(input.data(), other.data(), 256, 256, 2))
		return false;
	size_t colored = 0;
	for (size_t i = 0; i < out.size(); i += 4) {
		if (out[i + 3] != input[i + 3] || out[i] > out[i + 3] || out[i + 1] > out[i + 3] ||
		    out[i + 2] > out[i + 3])
			return false;
		colored += out[i] != out[i + 1] || out[i + 1] != out[i + 2];
	}
	if (colored < 100)
		return false;
	if (ref) {
		std::ifstream file(ref, std::ios::binary);
		file.read(reinterpret_cast<char *>(other.data()), other.size());
		if (!file || file.peek() != std::ifstream::traits_type::eof())
			return false;
		unsigned maxdiff = 0;
		size_t different = 0;
		for (size_t i = 0; i < out.size(); ++i) {
			maxdiff = std::max(maxdiff, unsigned(std::abs(int(out[i]) - int(other[i]))));
			different += out[i] != other[i];
		}
		std::printf("IAT independent oracle max byte difference: %u, differing bytes: %zu\n", maxdiff,
			    different);
		if (maxdiff > 2)
			return false;
	}
	if (cuda && std::getenv("STARTER_TEST_CUDA_BINDING")) {
		OnnxEdge bound(runtime, path, true, nullptr, true, contract);
		if (!bound.device_bound() || bound.compact_compatible() || !bound.direct_gl_compatible() ||
		    !bound.process(input.data(), other.data(), 256, 256) ||
		    bound.host_transfer_bytes() != 256 * 256 * 6 * sizeof(float))
			return false;
		for (size_t i = 0; i < out.size(); ++i)
			if (std::abs(int(out[i]) - int(other[i])) > 2)
				return false;
		// Change actual input and repeat: resident buffers must not
		// retain stale color output.
		input[0] = 255 - input[0];
		for (size_t i = 0; i < input.size(); i += 4) {
			input[i] = 255 - input[i];
			input[i + 3] = 255 - input[i + 3];
		}
		if (!model.process(input.data(), out.data(), 256, 256) ||
		    !bound.process(input.data(), other.data(), 256, 256))
			return false;
		for (size_t i = 0; i < out.size(); ++i)
			if (std::abs(int(out[i]) - int(other[i])) > 2)
				return false;
	}
	bool rejected = false;
	try {
		OnnxEdge wrong(runtime, path, false, nullptr, false, ModelContract::modnet());
	} catch (const std::exception &) {
		rejected = true;
	}
	if (!rejected)
		return false;
	std::printf(
		"IAT profile: PASS (actual named enhanced NCHW output, %zu colored pixels, preserved alpha, compact rejection)\n",
		colored);
	return true;
}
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
		if (const char *modnet = std::getenv("STARTER_TEST_MODNET_MODEL"))
			if (!test_modnet(argv[1], modnet, std::string(argv[3]) == "cuda"))
				return 18;
		if (const char *animegan = std::getenv("STARTER_TEST_ANIMEGAN_MODEL"))
			if (!test_animegan(argv[1], animegan, std::string(argv[3]) == "cuda"))
				return 19;
		for (const auto &paths :
		     {std::pair{"STARTER_TEST_IAT_MODEL", "STARTER_TEST_IAT_REFERENCE"},
		      std::pair{"STARTER_TEST_IAT_EXPOSURE_MODEL", "STARTER_TEST_IAT_EXPOSURE_REFERENCE"}})
			if (const char *iat = std::getenv(paths.first)) {
				std::printf("IAT fixture: %s\n", paths.first);
				if (!test_iat(argv[1], iat, std::string(argv[3]) == "cuda", std::getenv(paths.second)))
					return 20;
			}
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "%s\n", e.what());
		return 1;
	}
}
