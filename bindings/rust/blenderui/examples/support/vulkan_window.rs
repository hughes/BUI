//! Shared native application proof for the example and explicit hardware test.
//! SPDX-License-Identifier: GPL-2.0-or-later

use std::sync::atomic::{AtomicU32, Ordering};
use std::time::{Duration, Instant};

use blenderui::prelude::*;

static OBSERVED_VULKAN_FRAMES: AtomicU32 = AtomicU32::new(0);

struct NativeProof {
    start: Instant,
}

impl Render for NativeProof {
    fn render(&mut self, window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        window.request_animation_frame();
        if window.gpu_api() == Some(GpuApi::Vulkan) {
            OBSERVED_VULKAN_FRAMES.fetch_add(1, Ordering::Relaxed);
        }
        if OBSERVED_VULKAN_FRAMES.load(Ordering::Relaxed) >= 3 || self.start.elapsed() > Duration::from_secs(30) {
            cx.quit();
        }
        div()
            .p_4()
            .flex()
            .flex_col()
            .gap_3()
            .bg(rgb(0x202830))
            .child(h1().child("Rust + BUI + Vulkan"))
            .child(p().child("The window closes after three frames on the actual Vulkan device."))
            .child(button().child("Native BUI widget"))
    }
}

pub fn run() -> Result<(), &'static str> {
    OBSERVED_VULKAN_FRAMES.store(0, Ordering::Relaxed);
    let mut opened = false;
    Application::new().gpu(true).gpu_api(GpuApi::Vulkan).run(|cx| {
        // Environment overrides are intentional, but this proof must not pass on another API.
        // SAFETY: reads the process-wide selection; it does not create a device.
        if unsafe { blenderui::sys::BUI_gpu_api() } != blenderui::sys::BUI_GPU_API_VULKAN {
            cx.quit();
            return;
        }
        opened = cx
            .open_window(WindowOptions::default(), |_, cx| {
                cx.new(|_| NativeProof { start: Instant::now() })
            })
            .is_ok();
        if !opened {
            cx.quit();
        }
    });
    if !opened {
        Err("the Vulkan native window could not open (check display and BUI_GPU_API overrides)")
    } else if OBSERVED_VULKAN_FRAMES.load(Ordering::Relaxed) < 3 {
        Err("the native window did not complete three Vulkan frames; software/other GPU fallback is not accepted")
    } else {
        println!("Rust native window: actual backend Vulkan, three GPU frames passed");
        Ok(())
    }
}
