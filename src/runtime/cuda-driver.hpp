#pragma once
#include <dlfcn.h>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>

struct CUctx_st;

namespace starter::runtime {
// Linux CUDA driver ABI subset, resolved from the system driver. No CUDA
// toolkit headers or runtime dependency are needed by the ordinary build.
// Device ordinal 0 matches the explicitly configured ORT CUDA provider.
class CudaDriver {
	using Result = int;
	using Context = CUctx_st *;
	using DevicePtr = std::conditional_t<sizeof(void *) == 8, unsigned long long, unsigned int>;
	void *library_ = nullptr;
	Context context_ = nullptr;
	int device_ = 0;
	Result (*release_)(int) = nullptr;
	Result (*push_)(Context) = nullptr;
	Result (*pop_)(Context *) = nullptr;
	Result (*htod_)(DevicePtr, const void *, size_t) = nullptr;
	Result (*dtoh_)(void *, DevicePtr, size_t) = nullptr;
	Result (*sync_)() = nullptr;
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
			htod_ = symbol<decltype(htod_)>("cuMemcpyHtoD_v2");
			dtoh_ = symbol<decltype(dtoh_)>("cuMemcpyDtoH_v2");
			sync_ = symbol<decltype(sync_)>("cuCtxSynchronize");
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
	void upload(void *device, const void *host, size_t n)
	{
		check(htod_(reinterpret_cast<uintptr_t>(device), host, n));
	}
	void download(void *host, const void *device, size_t n)
	{
		check(dtoh_(host, reinterpret_cast<uintptr_t>(device), n));
	}
	void synchronize() { check(sync_()); }
};
} // namespace starter::runtime
