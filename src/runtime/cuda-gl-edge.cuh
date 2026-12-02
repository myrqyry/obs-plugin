#pragma once
// Optional native CUDA/OpenGL bridge; compile with nvcc. Graphics lane
// owns registration/map/unmap, compute lane owns the model and kernels.
// No resource may be rendered or destroyed until the worker has finished
// and graphics lane has unmapped it. This does not supply a scheduler.
#include "onnx-edge.hpp"
#include <obs.h>
#include <cuda_runtime.h>
#include <cuda_gl_interop.h>
#include <stdexcept>
namespace starter::runtime::cuda_gl {
inline void checked(cudaError_t e)
{
	if (e != cudaSuccess)
		throw std::runtime_error(cudaGetErrorString(e));
}
static __device__ void axis(int i, int src, int dst, int &a, int &b, int &weight)
{
	int q = ((2 * i + 1) * src - dst) * 256 + dst;
	q = max(0, min(q / (2 * dst), (src - 1) * 256));
	a = q / 256;
	b = min(a + 1, src - 1);
	weight = q % 256;
}
static __device__ unsigned channel(uchar4 v, int c, bool bgr)
{
	return c == 1 ? v.y : ((c == 0) == bgr ? v.z : v.x);
}
static __global__ void prepare(cudaSurfaceObject_t source, float *dest, int sw, int sh, int dw, int dh,
			       ModelProfile profile)
{
	int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y;
	if (x >= dw || y >= dh)
		return;
	int a, b, c, d, wx, wy;
	axis(x, sw, dw, a, b, wx);
	axis(y, sh, dh, c, d, wy);
	auto p = surf2Dread<uchar4>(source, a * 4, c);
	auto q = surf2Dread<uchar4>(source, b * 4, c);
	auto r = surf2Dread<uchar4>(source, a * 4, d);
	auto s = surf2Dread<uchar4>(source, b * 4, d);
	for (int i = 0; i < 3; ++i) {
		unsigned top = channel(p, i, profile == ModelProfile::PiDiNet) * (256 - wx) +
			       channel(q, i, profile == ModelProfile::PiDiNet) * wx;
		unsigned bot = channel(r, i, profile == ModelProfile::PiDiNet) * (256 - wx) +
			       channel(s, i, profile == ModelProfile::PiDiNet) * wx;
		const float v = float((top * (256 - wy) + bot * wy + 32768) >> 16);
		const int j = y * dw + x;
		if (profile == ModelProfile::AnimeGAN)
			dest[j * 3 + i] = (v / 255.f) * 2.f - 1.f;
		else
			dest[i * dw * dh + j] = profile == ModelProfile::MODNet ? v * (2.f / 255.f) - 1.f
										: v * (1.f / 255.f);
	}
}
// Validate every output element, including pixels that nearest-neighbor
// presentation may never sample. No partial result is authorized.
static __global__ void validate_output(const float *values, unsigned count, int *invalid)
{
	const unsigned i = blockIdx.x * blockDim.x + threadIdx.x;
	if (i < count && !isfinite(values[i]))
		atomicExch(invalid, 1);
}
static __device__ unsigned char premultiply(float v, unsigned char alpha)
{
	return (unsigned char)(fminf(1.f, fmaxf(0.f, v)) * alpha + .5f);
}
static __global__ void finish(cudaSurfaceObject_t source, cudaSurfaceObject_t dest, const float *values, int sw, int sh,
			      int mw, int mh, ModelProfile profile)
{
	int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y;
	if (x >= sw || y >= sh)
		return;
	const int j = (y * mh / sh) * mw + x * mw / sw;
	auto p = surf2Dread<uchar4>(source, x * 4, y);
	uchar4 out;
	if (profile == ModelProfile::AnimeGAN)
		out = make_uchar4(premultiply((values[j * 3] + 1.f) * .5f, p.w),
				  premultiply((values[j * 3 + 1] + 1.f) * .5f, p.w),
				  premultiply((values[j * 3 + 2] + 1.f) * .5f, p.w), p.w);
	else if (profile == ModelProfile::IAT)
		out = make_uchar4(premultiply(values[j], p.w), premultiply(values[mw * mh + j], p.w),
				  premultiply(values[2 * mw * mh + j], p.w), p.w);
	else {
		const auto v = premultiply(values[j], p.w);
		out = make_uchar4(v, v, v, p.w);
	}
	surf2Dwrite(out, dest, x * 4, y);
}
struct Registered {
	cudaGraphicsResource_t p = nullptr;
	unsigned width = 0, height = 0;
	explicit Registered(gs_texture_t *texture)
	{
		if (!texture || gs_get_device_type() != GS_DEVICE_OPENGL ||
		    gs_get_texture_type(texture) != GS_TEXTURE_2D || gs_texture_get_color_format(texture) != GS_RGBA)
			throw std::runtime_error("Expected OBS OpenGL 2D RGBA texture");
		width = gs_texture_get_width(texture);
		height = gs_texture_get_height(texture);
		if (!width || !height || width > 1920 || height > 1080)
			throw std::runtime_error("CUDA GL texture geometry outside supported bounds");
		auto *gl = static_cast<unsigned *>(gs_texture_get_obj(texture));
		if (!gl || !*gl)
			throw std::runtime_error("No OpenGL texture name");
		checked(cudaGraphicsGLRegisterImage(&p, *gl, GL_TEXTURE_2D, cudaGraphicsRegisterFlagsSurfaceLoadStore));
	}
	~Registered()
	{
		if (p)
			cudaGraphicsUnregisterResource(p);
	}
	Registered(const Registered &) = delete;
	Registered &operator=(const Registered &) = delete;
};
// Persistent graphics-lane stream; must outlive all mappings.
struct InteropStream {
	cudaStream_t p = nullptr;
	InteropStream() { checked(cudaStreamCreateWithFlags(&p, cudaStreamNonBlocking)); }
	~InteropStream()
	{
		if (p)
			cudaStreamDestroy(p);
	}
	InteropStream(const InteropStream &) = delete;
	InteropStream &operator=(const InteropStream &) = delete;
};
struct Mapping {
	cudaGraphicsResource_t resources[2];
	const unsigned width, height;
	const cudaStream_t stream;
	bool mapped = false;
	explicit Mapping(Registered &a, Registered &b, InteropStream &owner)
		: resources{a.p, b.p},
		  width(a.width),
		  height(a.height),
		  stream(owner.p)
	{
		if (!a.p || !b.p || a.p == b.p || a.width != b.width || a.height != b.height)
			throw std::runtime_error("Expected distinct matching CUDA GL resources");
		checked(cudaGraphicsMapResources(2, resources, stream));
		mapped = true;
	}
	~Mapping()
	{
		if (mapped)
			cudaGraphicsUnmapResources(2, resources, stream);
	}
	void finish()
	{
		checked(cudaGraphicsUnmapResources(2, resources, stream));
		mapped = false;
	}
	Mapping(const Mapping &) = delete;
	Mapping &operator=(const Mapping &) = delete;
};
struct Surface {
	cudaSurfaceObject_t p = 0;
	explicit Surface(cudaGraphicsResource_t resource, unsigned w, unsigned h)
	{
		cudaArray_t array = nullptr;
		checked(cudaGraphicsSubResourceGetMappedArray(&array, resource, 0, 0));
		cudaChannelFormatDesc format{};
		cudaExtent extent{};
		unsigned flags = 0;
		checked(cudaArrayGetInfo(&format, &extent, &flags, array));
		if (extent.width != w || extent.height != h || extent.depth != 0 || format.x != 8 || format.y != 8 ||
		    format.z != 8 || format.w != 8 || format.f != cudaChannelFormatKindUnsigned)
			throw std::runtime_error("Mapped CUDA array does not match RGBA8 extent");
		cudaResourceDesc desc{};
		desc.resType = cudaResourceTypeArray;
		desc.res.array.array = array;
		checked(cudaCreateSurfaceObject(&p, &desc));
	}
	~Surface()
	{
		if (p)
			cudaDestroySurfaceObject(p);
	}
	Surface(const Surface &) = delete;
};
struct DeviceFlag {
	int *p = nullptr, *host = nullptr;
	DeviceFlag()
	{
		checked(cudaMalloc(&p, sizeof(int)));
		try {
			checked(cudaMallocHost(&host, sizeof(int)));
		} catch (...) {
			cudaFree(p);
			throw;
		}
	}
	~DeviceFlag()
	{
		if (host)
			cudaFreeHost(host);
		if (p)
			cudaFree(p);
	}
	DeviceFlag(const DeviceFlag &) = delete;
};

// Call with the actual OBS graphics context held before registering.
inline void require_matching_device()
{
	if (gs_get_device_type() != GS_DEVICE_OPENGL)
		throw std::runtime_error("Requires OpenGL OBS");
	unsigned count = 0;
	int devices[8]{};
	checked(cudaGLGetDevices(&count, devices, 8, cudaGLDeviceListAll));
	if (count != 1 || devices[0] != 0)
		throw std::runtime_error("OBS GL context not on ORT CUDA device 0");
	checked(cudaSetDevice(0));
}
// Completion cannot be established: caller must quarantine the mapping,
// session, flag and their resources, not unmap or free an uncertain lease.
class UncertainCompletion : public std::runtime_error {
public:
	using std::runtime_error::runtime_error;
};
// Worker-only operation. Graphics lane must not touch either resource
// while this function is active. Explicit interop-to-compute handoff and
// compute-stream completion; no guarantee of fence-free execution.
inline void process(OnnxEdge &bound, const Mapping &map, DeviceFlag &invalid, unsigned w, unsigned h)
{
	if (!bound.direct_gl_compatible() || !bound.device_bound() || !w || !h || w > 1920 || h > 1080 ||
	    w != map.width || h != map.height || !map.mapped || !bound.compute_stream())
		throw std::runtime_error("Invalid mapped inference request");
	checked(cudaSetDevice(0));
	const auto stream = static_cast<cudaStream_t>(bound.compute_stream());
	// Map ordered prior GL work in the interop stream. Complete that
	// handoff on the worker, not by waiting on the graphics callback.
	if (cudaStreamSynchronize(map.stream) != cudaSuccess)
		throw UncertainCompletion("CUDA interop stream completion uncertain");
	Surface a(map.resources[0], w, h), b(map.resources[1], w, h);
	try {
		const dim3 block(16, 16);
		const unsigned mw = bound.model_width(), mh = bound.model_height();
		checked(cudaMemsetAsync(invalid.p, 0, sizeof(int), stream));
		prepare<<<dim3((mw + 15) / 16, (mh + 15) / 16), block, 0, stream>>>(
			a.p, static_cast<float *>(bound.device_input()), w, h, mw, mh, bound.model_profile());
		checked(cudaGetLastError());
		bound.run_device();
		const unsigned count = mw * mh * bound.output_channels();
		validate_output<<<(count + 255) / 256, 256, 0, stream>>>(
			static_cast<const float *>(bound.device_output()), count, invalid.p);
		checked(cudaGetLastError());
		finish<<<dim3((w + 15) / 16, (h + 15) / 16), block, 0, stream>>>(
			a.p, b.p, static_cast<const float *>(bound.device_output()), w, h, mw, mh,
			bound.model_profile());
		checked(cudaGetLastError());
		checked(cudaMemcpyAsync(invalid.host, invalid.p, sizeof(int), cudaMemcpyDeviceToHost, stream));
		checked(cudaStreamSynchronize(stream));
		if (*invalid.host)
			throw std::runtime_error("nonfinite model output");
	} catch (...) {
		// Best effort on a failed device. The caller must retire the job,
		// not present partial output, and treat a fatal context/unmap
		// failure as a poisoned resource set rather than reuse it.
		if (cudaStreamSynchronize(stream) != cudaSuccess) {
			// The driver did not establish a completed lease. Leave
			// surface handles intact along with the mapped arrays.
			a.p = b.p = 0;
			throw UncertainCompletion("CUDA compute stream completion uncertain");
		}
		throw;
	}
}
} // namespace starter::runtime::cuda_gl
