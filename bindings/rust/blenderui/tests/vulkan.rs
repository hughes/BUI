//! Explicit Windows hardware checks: no unavailable-device skip or CPU/other-API fallback.
//! Run with `cargo test -p blenderui --features vulkan --test vulkan -- --ignored --test-threads=1`.
//! SPDX-License-Identifier: GPL-2.0-or-later
#![cfg(all(windows, feature = "vulkan"))]

use blenderui::sys;

#[path = "../examples/support/vulkan_window.rs"]
mod native;

struct Raster(*mut sys::BuiRaster);

impl Drop for Raster {
    fn drop(&mut self) {
        // SAFETY: each raster is owned by one test and freed once, after its readbacks finish.
        unsafe { sys::BUI_raster_free(self.0) };
    }
}

fn matches(pixel: u32, expected: [i32; 4]) {
    for (shift, value) in [16, 8, 0, 24].into_iter().zip(expected) {
        let actual = ((pixel >> shift) & 255) as i32;
        assert!(
            (actual - value).abs() <= 2,
            "pixel {pixel:08x}, channel {shift}: expected {value}, got {actual}"
        );
    }
}

#[test]
#[ignore = "requires a Windows Vulkan driver; run serialized explicitly"]
fn vulkan_pixels_resize_and_release_without_fallback() {
    // SAFETY: this explicit, serialized test owns the process's API selection and all its rasters.
    unsafe {
        sys::BUI_gpu_set_api(sys::BUI_GPU_API_VULKAN);
        assert_eq!(
            sys::BUI_gpu_api(),
            sys::BUI_GPU_API_VULKAN,
            "BUI_GPU_API overrides the requested Vulkan backend"
        );
        let raster = Raster(sys::BUI_raster_create(24, 16));
        assert!(!raster.0.is_null(), "raster allocation");
        sys::BUI_raster_set_alpha(raster.0, 1);
        for cycle in 0..3 {
            assert_ne!(
                sys::BUI_raster_gpu_attach(raster.0, std::ptr::null_mut(), 1),
                0,
                "Vulkan device is required"
            );
            assert_eq!(
                sys::BUI_raster_gpu_api(raster.0),
                sys::BUI_GPU_API_VULKAN,
                "fallback is a failure"
            );
            for (width, height) in [(24, 16), (40, 28), (12, 8)] {
                sys::BUI_raster_begin_frame(raster.0, width, height);
                sys::BUI_raster_fill_rect(
                    raster.0,
                    0.0,
                    0.0,
                    width as f32,
                    height as f32,
                    [0.25, 0.5, 0.75, 1.0].as_ptr(),
                );
                sys::BUI_raster_fill_rect(raster.0, 2.0, 2.0, 4.0, 3.0, [0.75, 0.25, 0.5, 0.5].as_ptr());
                sys::BUI_raster_end_frame(raster.0);
                let pixels = sys::BUI_raster_pixels(raster.0);
                assert!(!pixels.is_null(), "Vulkan readback, cycle {cycle}");
                matches(*pixels, [64, 128, 191, 255]);
                matches(*pixels.add(3 * width as usize + 3), [128, 96, 159, 255]);
                assert_ne!(sys::BUI_raster_is_gpu(raster.0), 0);
                assert_eq!(sys::BUI_raster_gpu_api(raster.0), sys::BUI_GPU_API_VULKAN);
            }
            sys::BUI_raster_gpu_release(raster.0);
            assert_eq!(sys::BUI_raster_gpu_api(raster.0), sys::BUI_GPU_API_DEFAULT);
        }
    }
}

#[test]
#[ignore = "requires a Windows display and Vulkan driver; run serialized explicitly"]
fn native_application_uses_the_vulkan_device() {
    native::run().expect("the actual native window must activate Vulkan");
}
