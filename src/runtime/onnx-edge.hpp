#pragma once
#include "model-contract.hpp"
#include "cuda-driver.hpp"
#include <memory>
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
	const ModelContract contract_;
	std::string input_name_, output_name_;
	std::unique_ptr<CudaDriver> driver_;
	OrtAllocator *device_allocator_ = nullptr;
	OrtMemoryInfo *device_memory_ = nullptr;
	OrtValue *device_input_ = nullptr, *device_output_ = nullptr;
	OrtIoBinding *binding_ = nullptr;
	void *device_input_data_ = nullptr, *device_output_data_ = nullptr;
	float *host_input_ = nullptr, *host_output_ = nullptr;
	void bind_device()
	{
		CudaDriver::Scope scope(*driver_);
		check(api_->CreateMemoryInfo("Cuda", OrtDeviceAllocator, 0, OrtMemTypeDefault, &device_memory_));
		check(api_->CreateAllocator(session_, device_memory_, &device_allocator_));
		const auto in = contract_.input_shape(w_, h_), out = contract_.output_shape(w_, h_);
		check(api_->CreateTensorAsOrtValue(device_allocator_, in.data(), 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,
						   &device_input_));
		check(api_->CreateTensorAsOrtValue(device_allocator_, out.data(), 4,
						   ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &device_output_));
		for (auto *v : {device_input_, device_output_}) {
			const OrtMemoryInfo *info = nullptr;
			const char *name = nullptr;
			int id = -1;
			check(api_->GetTensorMemoryInfo(v, &info));
			check(api_->MemoryInfoGetName(info, &name));
			check(api_->MemoryInfoGetId(info, &id));
			if (!name || std::strcmp(name, "Cuda") || id != 0)
				throw std::runtime_error("Expected device-0 CUDA tensor allocation");
		}
		check(api_->GetTensorMutableData(device_input_, &device_input_data_));
		check(api_->GetTensorMutableData(device_output_, &device_output_data_));
		check(api_->CreateIoBinding(session_, &binding_));
		check(api_->BindInput(binding_, input_name_.c_str(), device_input_));
		check(api_->BindOutput(binding_, output_name_.c_str(), device_output_));
	}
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
		// The externally supplied stream outlives every ORT object.
		if (driver_ && driver_->stream()) {
			try {
				CudaDriver::Scope scope(*driver_);
				driver_->synchronize_stream();
				driver_->free_host(host_output_);
				driver_->free_host(host_input_);
				host_output_ = host_input_ = nullptr;
			} catch (...) {
				// Best-effort teardown on a failed CUDA context.
			}
		}
		if (binding_)
			api_->ReleaseIoBinding(binding_);
		if (device_output_)
			api_->ReleaseValue(device_output_);
		if (device_input_)
			api_->ReleaseValue(device_input_);
		if (device_allocator_)
			api_->ReleaseAllocator(device_allocator_);
		if (device_memory_)
			api_->ReleaseMemoryInfo(device_memory_);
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
	std::string name(bool input, size_t index = 0)
	{
		OrtAllocator *allocator = nullptr;
		check(api_->GetAllocatorWithDefaultOptions(&allocator));
		char *text = nullptr;
		check(input ? api_->SessionGetInputName(session_, index, allocator, &text)
			    : api_->SessionGetOutputName(session_, index, allocator, &text));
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
	std::array<int64_t, 4> session_shape(bool input, size_t index = 0)
	{
		OrtTypeInfo *type = nullptr;
		check(input ? api_->SessionGetInputTypeInfo(session_, index, &type)
			    : api_->SessionGetOutputTypeInfo(session_, index, &type));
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
	OnnxEdge(const std::string &runtime, const std::string &model, bool cuda, const char *profile = nullptr,
		 bool bound = false, ModelContract contract = ModelContract::pidinet())
		: contract_(contract)
	{
		try {
			if (!contract_.valid())
				throw std::runtime_error("Invalid model contract");
			if (bound && !cuda)
				throw std::runtime_error("CUDA binding requires CUDA provider");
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
					if (bound) {
						driver_ = std::make_unique<CudaDriver>();
						driver_->create_stream();
						OrtCUDAProviderOptionsV2 *provider = nullptr;
						check(api_->CreateCUDAProviderOptions(&provider));
						try {
							const char *keys[] = {"device_id", "cudnn_conv_algo_search",
									      "do_copy_in_default_stream"};
							const char *values[] = {"0", "HEURISTIC", "1"};
							check(api_->UpdateCUDAProviderOptions(provider, keys, values,
											      3));
							check(api_->UpdateCUDAProviderOptionsWithValue(
								provider, "user_compute_stream", driver_->stream()));
							void *actual = nullptr;
							check(api_->GetCUDAProviderOptionsByName(
								provider, "user_compute_stream", &actual));
							if (actual != driver_->stream())
								throw std::runtime_error(
									"CUDA provider rejected private compute stream");
							check(api_->SessionOptionsAppendExecutionProvider_CUDA_V2(
								opts, provider));
						} catch (...) {
							api_->ReleaseCUDAProviderOptions(provider);
							throw;
						}
						api_->ReleaseCUDAProviderOptions(provider);
					} else {
						OrtCUDAProviderOptions provider;
						provider.cudnn_conv_algo_search = OrtCudnnConvAlgoSearchHeuristic;
						check(api_->SessionOptionsAppendExecutionProvider_CUDA(opts,
												       &provider));
					}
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
			if (inputs != 1 || outputs != contract_.output_count())
				throw std::runtime_error("Unexpected model input/output count");
			input_name_ = name(true);
			const auto in = session_shape(true);
			ModelContract::Shape out{};
			if (contract_.profile == ModelProfile::IAT) {
				unsigned seen = 0;
				for (size_t i = 0; i < outputs; ++i) {
					const auto n = name(false, i);
					const auto dims = session_shape(false, i);
					const int slot = contract_.output_slot(n, dims);
					if (slot < 0 || (seen & (1u << slot)))
						throw std::runtime_error("Invalid or duplicate IAT output");
					seen |= 1u << slot;
					if (slot == 2) {
						output_name_ = n;
						out = dims;
					}
				}
				if (seen != 7)
					throw std::runtime_error("Incomplete IAT output contract");
			} else {
				output_name_ = name(false);
				out = session_shape(false);
			}
			if (!contract_.accepts(input_name_, output_name_, in, out))
				throw std::runtime_error(
					"Model tensor names or dimensions incompatible with selected profile");
			w_ = contract_.width ? contract_.width : uint32_t(in[3]);
			h_ = contract_.height ? contract_.height : uint32_t(in[2]);
			if (!bound)
				input_.resize(size_t(w_) * h_ * 3);
			check(api_->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory_));
			if (bound)
				bind_device();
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
	bool compact_compatible() const noexcept { return contract_.compact_compatible(); }
	ModelProfile model_profile() const noexcept { return contract_.profile; }
	unsigned output_channels() const noexcept { return contract_.output_channels(); }
	bool direct_gl_compatible() const noexcept { return contract_.direct_gl_compatible(); }
	bool device_bound() const noexcept { return binding_ != nullptr; }
	void *compute_stream() const noexcept { return driver_ ? driver_->stream() : nullptr; }
	// Worker-only diagnostic. Direct mapped consumers never allocate
	// these host buffers; allocate once on first host-mediated call.
	size_t host_transfer_bytes() const noexcept
	{
		return size_t(w_) * h_ * sizeof(float) *
		       ((host_input_ ? 3 : 0) + (host_output_ ? contract_.output_channels() : 0));
	}
	uint32_t model_width() const noexcept { return w_; }
	uint32_t model_height() const noexcept { return h_; }
	// Synchronous worker-owned device buffers. These addresses are borrowed
	// for this session lifetime only. Caller must use device 0's primary
	// context and synchronize its producer before run_device().
	void *device_input() const noexcept { return device_input_data_; }
	const void *device_output() const noexcept { return device_output_data_; }
	void run_device()
	{
		if (!binding_)
			throw std::runtime_error("CUDA binding not selected");
		CudaDriver::Scope scope(*driver_);
		// Producer on this stream (or explicitly synchronized external
		// producer). Keep ORT's normal provider synchronization for CPU
		// partitions and copies; do not disable provider-wide Run sync.
		driver_->synchronize_stream();
		check(api_->RunWithBinding(session_, nullptr, binding_));
		driver_->synchronize_stream();
	}

private:
	void convert_output(const float *values, const uint8_t *rgba, uint8_t *output, uint32_t w, uint32_t h,
			    uint8_t bpp)
	{
		if (!contract_.present(values, size_t(w_) * h_ * contract_.output_channels(), rgba, output, w_, h_, w,
				       h, bpp))
			throw std::runtime_error("Invalid or nonfinite model output");
	}

public:
	bool process(const uint8_t *rgba, uint8_t *output, uint32_t w, uint32_t h, uint8_t bpp = 4)
	{
		if ((bpp != 4 && (bpp != 2 || !compact_compatible())) || !rgba || !output || !w || !h || w > 1920 ||
		    h > 1080)
			return false;
		const auto plane = size_t(w_) * h_;
		const auto output_bytes = plane * contract_.output_channels() * sizeof(float);
		const pixels::ImageView view{rgba, size_t(w) * h * 4, w, h, size_t(w) * 4, false};
		if (binding_) {
			CudaDriver::Scope scope(*driver_);
			if (!host_input_)
				host_input_ = static_cast<float *>(driver_->allocate_host(plane * 3 * sizeof(float)));
			if (!host_output_)
				host_output_ = static_cast<float *>(driver_->allocate_host(output_bytes));
			if (!contract_.prepare(view, {host_input_, plane * 3, w_, h_}))
				return false;
			try {
				driver_->upload(device_input_data_, host_input_, plane * 3 * sizeof(float));
				run_device();
				driver_->download(host_output_, device_output_data_, output_bytes);
				driver_->synchronize_stream();
			} catch (...) {
				// Retain the buffers until the session is retired. Never
				// expose partially copied host data after a failed run.
				try {
					driver_->synchronize_stream();
				} catch (...) {
				}
				throw;
			}
			convert_output(host_output_, rgba, output, w, h, bpp);
			return true;
		}
		if (!contract_.prepare(view, {input_.data(), input_.size(), w_, h_}))
			return false;
		const auto dims = contract_.input_shape(w_, h_);
		OrtValue *in = nullptr, *out = nullptr;
		try {
			check(api_->CreateTensorWithDataAsOrtValue(memory_, input_.data(),
								   input_.size() * sizeof(float), dims.data(), 4,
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
			if (actual != contract_.output_shape(w_, h_))
				throw std::runtime_error("Wrong model output tensor dimensions");
			void *data = nullptr;
			check(api_->GetTensorMutableData(out, &data));
			convert_output(static_cast<const float *>(data), rgba, output, w, h, bpp);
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
