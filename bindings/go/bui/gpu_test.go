// SPDX-License-Identifier: GPL-2.0-or-later
package bui

import (
	"os"
	"strconv"
	"testing"
)

func TestGPUSelectionAndReadback(t *testing.T) {
	root := NewNode("column")
	defer root.Free()
	root.Add(NewNode("button").Set("text", "GPU"))
	ctx := NewContext(root)
	defer ctx.Free()
	raster := NewRaster(64, 48)
	defer raster.Free()
	if raster.GPUAPI() != GPUDefault || GPUVulkan != 4 {
		t.Fatal("GPU ABI/default raster mismatch")
	}
	expected := GPUDefault
	if requested := os.Getenv("BUI_TEST_GPU_API"); requested != "" {
		value, err := strconv.Atoi(requested)
		if err != nil {
			t.Fatal(err)
		}
		expected = GPUAPI(value)
		SetGPUAPI(expected)
		defer SetGPUAPI(GPUDefault)
		if SelectedGPUAPI() != expected || !raster.AttachGPU() || raster.GPUAPI() != expected {
			t.Fatalf("backend attachment/fallback: got %v, expected %v", raster.GPUAPI(), expected)
		}
	}
	ctx.Render(raster, 64, 48, true)
	pixels := raster.Pixels()
	if len(pixels) != 64*48 {
		t.Fatal("missing readback")
	}
	varied := false
	for _, pixel := range pixels {
		varied = varied || pixel != pixels[0]
	}
	if !varied || raster.GPUAPI() != expected {
		t.Fatal("widget readback or backend changed")
	}
	raster.ReleaseGPU()
	if raster.GPUAPI() != GPUDefault {
		t.Fatal("release did not return to CPU")
	}
}
