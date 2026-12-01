#pragma once
#include <dlfcn.h>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>

struct CUctx_st;
struct CUstream_st;

namespace starter::runtime {
// Linux CUDA driver ABI subset, resolved from the system driver. No CUDA
// toolkit headers or runtime dependency are needed by the ordinary build.
// Device ordinal 0 matches the explicitly configured ORT CUDA provider.
class CudaDriver {
	using Result = int;
	using Context = CUctx_st *;
	using Stream = CUstream_st *;
	using DevicePtr = std::conditional_t<sizeof(void *) == 8, unsigned long long, unsigned int>;
	void *library_ = nullptr;
	Context context_ = nullptr;
	int device_ = 0;
	Result (*release_)(int) = nullptr;
	Result (*push_)(Context) = nullptr;
	Result (*pop_)(Context *) = nullptr;
	Result (*htod_)(DevicePtr, const void *, size_t, Stream) = nullptr;
	Result (*dtoh_)(void *, DevicePtr, size_t, Stream) = nullptr;
	Result (*alloc_host_)(void **, size_t, unsigned) = nullptr;
	Result (*free_host_)(void *) = nullptr;
	Stream stream_ = nullptr;
	Result (*stream_create_)(Stream *, unsigned) = nullptr;
	Result (*stream_destroy_)(Stream) = nullptr;
	Result (*stream_sync_)(Stream) = nullptr;
	Result (*error_)(Result, const char **) = nullptr;
	template<class T> T symbol(const char *name)
	{
		auto fn = reinterpret_cast<T>(dlsym(library_, name));
		if (!fn)
			throw std::runtime_error(std::string("Missing CUDA driver symbol: ") + name);
		return fn;
	}
	void close() noexcept
	{
		if (stream_ && context_ && push_ && pop_ && push_(context_) == 0) {
			stream_sync_(stream_);
			stream_destroy_(stream_);
			Context popped = nullptr;
			pop_(&popped);
		}
		if (context_ && release_)
			release_(device_);
		if (library_)
			dlclose(library_);
	}

public:
	void check(Result result) const
	{
		if (!result)
			return;
		const char *message = nullptr;
		if (error_)
			error_(result, &message);
		throw std::runtime_error(std::string("CUDA driver: ") + (message ? message : std::to_string(result)));
	}
	CudaDriver()
	{
		try {
			library_ = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE);
			if (!library_)
				throw std::runtime_error("CUDA driver unavailable");
			error_ = symbol<decltype(error_)>("cuGetErrorString");
			check(symbol<Result (*)(unsigned)>("cuInit")(0));
			check(symbol<Result (*)(int *, int)>("cuDeviceGet")(&device_, 0));
			release_ = symbol<decltype(release_)>("cuDevicePrimaryCtxRelease_v2");
			push_ = symbol<decltype(push_)>("cuCtxPushCurrent_v2");
			pop_ = symbol<decltype(pop_)>("cuCtxPopCurrent_v2");
			htod_ = symbol<decltype(htod_)>("cuMemcpyHtoDAsync_v2");
			dtoh_ = symbol<decltype(dtoh_)>("cuMemcpyDtoHAsync_v2");
			alloc_host_ = symbol<decltype(alloc_host_)>("cuMemHostAlloc");
			free_host_ = symbol<decltype(free_host_)>("cuMemFreeHost");
			stream_create_ = symbol<decltype(stream_create_)>("cuStreamCreate");
			stream_destroy_ = symbol<decltype(stream_destroy_)>("cuStreamDestroy_v2");
			stream_sync_ = symbol<decltype(stream_sync_)>("cuStreamSynchronize");
			check(symbol<Result (*)(Context *, int)>("cuDevicePrimaryCtxRetain")(&context_, device_));
		} catch (...) {
			close();
			throw;
		}
	}
	~CudaDriver() { close(); }
	CudaDriver(const CudaDriver &) = delete;
	CudaDriver &operator=(const CudaDriver &) = delete;
	class Scope {
		CudaDriver &driver_;

	public:
		explicit Scope(CudaDriver &driver) : driver_(driver) { driver_.check(driver_.push_(driver_.context_)); }
		~Scope()
		{
			Context popped = nullptr;
			driver_.pop_(&popped);
		}
		Scope(const Scope &) = delete;
		Scope &operator=(const Scope &) = delete;
	};
	// Requires the retained primary context current. Host memory must
	// remain pinned and alive until this stream has completed.
	void *allocate_host(size_t n)
	{
		void *p = nullptr;
		check(alloc_host_(&p, n, 0));
		return p;
	}
	void free_host(void *p) noexcept
	{
		if (p)
			free_host_(p);
	}
	void upload(void *device, const void *host, size_t n)
	{
		if (!stream_)
			throw std::runtime_error("CUDA compute stream unavailable");
		check(htod_(reinterpret_cast<uintptr_t>(device), host, n, stream_));
	}
	void download(void *host, const void *device, size_t n)
	{
		if (!stream_)
			throw std::runtime_error("CUDA compute stream unavailable");
		check(dtoh_(host, reinterpret_cast<uintptr_t>(device), n, stream_));
	}
	void create_stream()
	{
		Scope scope(*this);
		if (!stream_)
			check(stream_create_(&stream_, 1)); // CU_STREAM_NON_BLOCKING
	}
	void *stream() const noexcept { return stream_; }
	void synchronize_stream()
	{
		if (!stream_)
			throw std::runtime_error("CUDA compute stream unavailable");
		check(stream_sync_(stream_));
	}
};
} // namespace starter::runtime
