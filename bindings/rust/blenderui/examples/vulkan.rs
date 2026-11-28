//! Run on Windows with `cargo run -p blenderui --features vulkan --example vulkan`.
//! Needs the Vulkan SDK at build time and a Vulkan 1.1 driver at runtime. No shaderc DLL is
//! needed for these built-in widgets. The example fails if the actual window stays on software.
//! SPDX-License-Identifier: GPL-2.0-or-later

#[cfg(all(windows, feature = "vulkan"))]
#[path = "support/vulkan_window.rs"]
mod native;

#[cfg(all(windows, feature = "vulkan"))]
fn main() -> Result<(), &'static str> {
    native::run()
}

#[cfg(not(all(windows, feature = "vulkan")))]
fn main() {
    eprintln!("This example requires Windows and --features vulkan; other platforms use their existing backend.");
    std::process::exit(1);
}
