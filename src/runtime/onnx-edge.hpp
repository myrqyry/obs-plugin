#pragma once
#include "pixel-preprocess.hpp"
#include <onnxruntime_c_api.h>
#include <dlfcn.h>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

static_assert(ORT_API_VERSION == 17, "Use the qualified ONNX Runtime API 17 SDK header");

namespace starter::runtime {
// Explicit local runtime and model paths. One worker owns this object,
// including all ORT calls and destruction. No global C++ Ort API singleton.
class OnnxEdge {
	void *library_ = nullptr;
	const OrtApi *api_ = nullptr;
	OrtEnv *env_ = nullptr;
	OrtSession *session_ = nullptr;
	OrtMemoryInfo *memory_ = nullptr;
	std::vector<float> input_;
	uint32_t w_ = 0, h_ = 0;
	std::string input_name_, output_name_;
	void check(OrtStatus *s)
	{
		if (!s)
			return;
		std::string message = api_->GetErrorMessage(s);
		api_->ReleaseStatus(s);
		throw std::runtime_error(message);
	}
	void release() noexcept
	{
		if (memory_)
			api_->ReleaseMemoryInfo(memory_);
		if (session_)
			api_->ReleaseSession(session_);
		if (env_)
			api_->ReleaseEnv(env_);
		if (library_)
			dlclose(library_);
	}
	// Some CPU-only runtime builds expose the CUDA API slot but cannot
	// safely initialize it. Check the runtime's provider inventory first.
	bool has_cuda()
	{
		char **providers = nullptr;
		int count = 0;
		check(api_->GetAvailableProviders(&providers, &count));
		bool available = false;
		for (int i = 0; i < count; ++i)
			if (providers[i] && std::strcmp(providers[i], "CUDAExecutionProvider") == 0)
				available = true;
		check(api_->ReleaseAvailableProviders(providers, count));
		return available;
	}
	std::string name(bool input)
	{
		OrtAllocator *allocator = nullptr;
		check(api_->GetAllocatorWithDefaultOptions(&allocator));
		char *text = nullptr;
		check(input ? api_->SessionGetInputName(session_, 0, allocator, &text)
			    : api_->SessionGetOutputName(session_, 0, allocator, &text));
		std::string result(text);
		check(api_->AllocatorFree(allocator, text));
		return result;
	}
	std::array<int64_t, 4> shape(const OrtTensorTypeAndShapeInfo *info)
	{
		if (!info)
			throw std::runtime_error("Expected tensor");
		ONNXTensorElementDataType type{};
		size_t n = 0;
		check(api_->GetTensorElementType(info, &type));
		check(api_->GetDimensionsCount(info, &n));
		if (type != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || n != 4)
			throw std::runtime_error("Expected rank-four float32 tensor");
		std::array<int64_t, 4> dims{};
		check(api_->GetDimensions(info, dims.data(), dims.size()));
		return dims;
	}
	std::array<int64_t, 4> session_shape(bool input)
	{
		OrtTypeInfo *type = nullptr;
		check(input ? api_->SessionGetInputTypeInfo(session_, 0, &type)
			    : api_->SessionGetOutputTypeInfo(session_, 0, &type));
		try {
			const OrtTensorTypeAndShapeInfo *info = nullptr;
			check(api_->CastTypeInfoToTensorInfo(type, &info));
			auto result = shape(info);
			api_->ReleaseTypeInfo(type);
			return result;
		} catch (...) {
			api_->ReleaseTypeInfo(type);
			throw;
		}
	}

public:
	OnnxEdge(const std::string &runtime, const std::string &model, bool cuda, const char *profile = nullptr)
	{
		try {
			if (!std::filesystem::path(runtime).is_absolute() ||
			    !std::filesystem::is_regular_file(runtime) || !std::filesystem::path(model).is_absolute() ||
			    !std::filesystem::is_regular_file(model))
				throw std::runtime_error("Select existing absolute local runtime and model paths");
			// ORT/CUDA provider process globals can outlive a session.
			// Repeated unload/reload reproduced a native crash. Keep the
			// runtime mapping until process exit, release session objects.
			library_ = dlopen(runtime.c_str(), RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE);
			if (!library_)
				throw std::runtime_error(dlerror());
			auto get = reinterpret_cast<const OrtApiBase *(ORT_API_CALL *)()>(
				dlsym(library_, "OrtGetApiBase"));
			if (!get || !(api_ = get()->GetApi(ORT_API_VERSION)))
				throw std::runtime_error("ONNX Runtime API 17 unavailable");
			check(api_->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "starter-edge", &env_));
			OrtSessionOptions *opts = nullptr;
			check(api_->CreateSessionOptions(&opts));
			try {
				check(api_->SetIntraOpNumThreads(opts, 2));
				if (profile)
					check(api_->EnableProfiling(opts, profile));
				check(api_->SetSessionExecutionMode(opts, ORT_SEQUENTIAL));
				check(api_->SetSessionGraphOptimizationLevel(opts, ORT_ENABLE_ALL));
				if (cuda) {
					if (!has_cuda())
						throw std::runtime_error(
							"Required CUDA execution provider unavailable");
					OrtCUDAProviderOptions provider;
					provider.cudnn_conv_algo_search = OrtCudnnConvAlgoSearchHeuristic;
					check(api_->SessionOptionsAppendExecutionProvider_CUDA(opts, &provider));
				}
				check(api_->CreateSession(env_, model.c_str(), opts, &session_));
				api_->ReleaseSessionOptions(opts);
			} catch (...) {
				api_->ReleaseSessionOptions(opts);
				throw;
			}
			size_t inputs = 0, outputs = 0;
			check(api_->SessionGetInputCount(session_, &inputs));
			check(api_->SessionGetOutputCount(session_, &outputs));
			if (inputs != 1 || outputs != 1)
				throw std::runtime_error("Expected one input and one edge output");
			input_name_ = name(true);
			output_name_ = name(false);
			const auto in = session_shape(true), out = session_shape(false);
			// Only the existing fixed-shape PiDiNet export contract.
			if (input_name_ != "image" || output_name_ != "edges" || in[0] != 1 || in[1] != 3 ||
			    in[2] < 8 || in[2] > 384 || in[3] < 8 || in[3] > 640 || in[2] % 8 || in[3] % 8 ||
			    out != std::array<int64_t, 4>{1, 1, in[2], in[3]})
				throw std::runtime_error("Expected fixed PiDiNet image [1,3,H,W] -> edges [1,1,H,W]");
			w_ = uint32_t(in[3]);
			h_ = uint32_t(in[2]);
			input_.resize(size_t(w_) * h_ * 3);
			check(api_->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory_));
		} catch (...) {
			release();
			throw;
		}
	}
	~OnnxEdge() { release(); }
	OnnxEdge(const OnnxEdge &) = delete;
	OnnxEdge &operator=(const OnnxEdge &) = delete;
	// Inventory only: an advertised provider can still fail initialization.
	bool runtime_has_cuda() { return has_cuda(); }
	// Explicit qualification only; never called by the OBS filter.
	std::string end_profile()
	{
		OrtAllocator *allocator = nullptr;
		check(api_->GetAllocatorWithDefaultOptions(&allocator));
		char *path = nullptr;
		check(api_->SessionEndProfiling(session_, allocator, &path));
		std::string result(path);
		check(api_->AllocatorFree(allocator, path));
		return result;
	}
	bool process(const uint8_t *rgba, uint8_t *output, uint32_t w, uint32_t h)
	{
		if (!rgba || !output || !w || !h || w > 1920 || h > 1080)
			return false;
		const pixels::Norm norm{{1.f / 255, 1.f / 255, 1.f / 255}, {0, 0, 0}};
		// Captured RGBA bytes interpreted as BGRA by canonical-RGB
		// helper yield B,G,R planes, matching Neural Field Notes export.
		if (!pixels::tensor({rgba, size_t(w) * h * 4, w, h, size_t(w) * 4, true},
				    {input_.data(), input_.size(), w_, h_}, norm))
			return false;
		const int64_t dims[] = {1, 3, h_, w_};
		OrtValue *in = nullptr, *out = nullptr;
		try {
			check(api_->CreateTensorWithDataAsOrtValue(memory_, input_.data(),
								   input_.size() * sizeof(float), dims, 4,
								   ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &in));
			const char *names[] = {input_name_.c_str()}, *outputs[] = {output_name_.c_str()};
			const OrtValue *values[] = {in};
			check(api_->Run(session_, nullptr, names, values, 1, outputs, 1, &out));
			OrtTensorTypeAndShapeInfo *info = nullptr;
			check(api_->GetTensorTypeAndShape(out, &info));
			std::array<int64_t, 4> actual;
			try {
				actual = shape(info);
			} catch (...) {
				api_->ReleaseTensorTypeAndShapeInfo(info);
				throw;
			}
			api_->ReleaseTensorTypeAndShapeInfo(info);
			if (actual != std::array<int64_t, 4>{1, 1, h_, w_})
				throw std::runtime_error("Wrong edge tensor dimensions");
			void *data = nullptr;
			check(api_->GetTensorMutableData(out, &data));
			const auto *edges = static_cast<const float *>(data);
			for (size_t i = 0; i < size_t(w_) * h_; ++i)
				if (!std::isfinite(edges[i]))
					throw std::runtime_error("Nonfinite edge output");
			// Nearest-neighbor edge-map upsample. Preserve input alpha;
			// premultiply gray by that alpha for OBS compositing.
			for (uint32_t y = 0; y < h; ++y)
				for (uint32_t x = 0; x < w; ++x) {
					const auto i = (size_t(y) * w + x) * 4;
					// Index rows independently (do not truncate after multiplying by width).
					const auto value = uint8_t(
						std::clamp(edges[(size_t(y) * h_ / h) * w_ + size_t(x) * w_ / w], 0.f,
							   1.f) *
							rgba[i + 3] +
						0.5f);
					output[i] = output[i + 1] = output[i + 2] = value;
					output[i + 3] = rgba[i + 3];
				}
			api_->ReleaseValue(out);
			api_->ReleaseValue(in);
			return true;
		} catch (...) {
			if (out)
				api_->ReleaseValue(out);
			if (in)
				api_->ReleaseValue(in);
			throw;
		}
	}
};
} // namespace starter::runtime
