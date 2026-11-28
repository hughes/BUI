// SPDX-License-Identifier: GPL-2.0-or-later
package bui

/*
#include "glue.h"
*/
import "C"

// GPUAPI identifies a backend. GPUDefault also identifies a CPU raster.
type GPUAPI int

const (
	GPUDefault GPUAPI = iota
	GPUD3D11
	GPUD3D12
	GPUOpenGL
	GPUVulkan
)

// SetGPUAPI selects new devices; BUI_GPU_API overrides it. It does not attach a GPU.
func SetGPUAPI(api GPUAPI) {
	if api < GPUDefault || api > GPUVulkan {
		panic("bui: unknown GPU API")
	}
	C.BUI_gpu_set_api(C.BuiGpuApi(api))
}

// SelectedGPUAPI is the effective choice for new devices, not proof of attachment.
func SelectedGPUAPI() GPUAPI { return GPUAPI(C.BUI_gpu_api()) }

// AttachGPU synchronously attaches the selected backend to an offscreen raster.
// GPUAPI reports its actual backend, including any fallback.
func (r *Raster) AttachGPU() bool { return C.BUI_raster_gpu_attach(r.h, nil, 1) != 0 }

// GPUAPI reports the actual attached backend; GPUDefault means CPU rendering.
func (r *Raster) GPUAPI() GPUAPI { return GPUAPI(C.BUI_raster_gpu_api(r.h)) }

// ReleaseGPU returns the raster to CPU rendering.
func (r *Raster) ReleaseGPU() { C.BUI_raster_gpu_release(r.h) }
