//! Raw bindings to `gpu/include/GPU_vulkan.h` (Windows, Cargo feature `vulkan`).
//!
//! Vulkan handles and enums are the canonical [`ash::vk`] types. BUI borrows all supplied
//! handles: the caller owns the device, command buffers, queue submission and fences. Submit
//! every completed BUI frame exactly once, in recording order, to the same graphics queue.
//! Wait for a slot's earlier submitted uses before reusing it. There is no recording rollback:
//! after abandoning BUI commands, discard unsubmitted buffers, finish submitted uses, release
//! the raster's GPU resources and reattach. See `docs/vulkan-host.md` in the source repository.
//!
//! The declarations remain unsafe because Rust cannot enforce Vulkan synchronization or the
//! lifetime of imported views. This module neither owns nor destroys the host's handles.
//!
//! SPDX-License-Identifier: GPL-2.0-or-later

#![warn(clippy::all, clippy::pedantic, clippy::perf, clippy::complexity)]
#![warn(
    clippy::significant_drop_tightening,
    clippy::redundant_clone,
    clippy::use_self,
    clippy::missing_const_for_fn
)]
#![allow(clippy::inline_always, clippy::unseparated_literal_suffix, clippy::similar_names)]
#![allow(clippy::missing_panics_doc, clippy::missing_errors_doc, clippy::absolute_paths)]
#![allow(
    clippy::cast_possible_truncation,
    clippy::cast_sign_loss,
    clippy::cast_precision_loss
)]
#![allow(clippy::unreadable_literal, clippy::implicit_hasher, clippy::module_name_repetitions)]
#![allow(
    clippy::doc_markdown,
    clippy::too_many_lines,
    clippy::unused_self,
    clippy::redundant_else,
    clippy::or_fun_call
)]

use std::ffi::c_int;

use crate::BuiRaster;

/// Vulkan bindings used by this ABI; hosts may reuse the same `ash` version.
pub use ash;
pub use ash::vk;

/// Borrowed Vulkan 1.1 device and number of host frame slots (1 through 64).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct BuiVulkanContext {
    pub instance: vk::Instance,
    pub physical_device: vk::PhysicalDevice,
    pub device: vk::Device,
    pub queue_family: u32,
    pub frame_count: u32,
}

/// BUI-owned persistent BGRA8 UNORM output, valid until raster resize or release.
/// RGB is display-encoded and premultiplied by alpha; the host only samples these handles.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct BuiVulkanImage {
    pub image: vk::Image,
    pub view: vk::ImageView,
    pub sampler: vk::Sampler,
    pub layout: vk::ImageLayout,
    pub width: u32,
    pub height: u32,
}

/// Host-owned sampled, single-sample 2D color view on the attached device.
/// Its format must support floating-point sampling and the requested filtering. The host
/// maintains the declared readable layout for all recorded uses and prevents output aliasing.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct BuiVulkanTexture {
    pub view: vk::ImageView,
    pub layout: vk::ImageLayout,
    pub width: c_int,
    pub height: c_int,
    /// Nonzero encodes linear sampled RGB into the display-encoded UI target for mesh draws.
    pub linear: c_int,
}

unsafe extern "C" {
    /// Attach a borrowed device synchronously. A zero return leaves the raster unattached.
    ///
    /// # Safety
    /// `r` must be a live unattached raster; `context` must describe matching live Vulkan handles
    /// that outlive every BUI use. Follow the module's queue and lifetime contract.
    pub fn BUI_raster_vulkan_attach(r: *mut BuiRaster, context: *const BuiVulkanContext) -> c_int;

    /// Record into a primary command buffer, outside a render pass, after waiting for the slot.
    ///
    /// # Safety
    /// `r` must be attached; `command` must be recording on the supplied graphics queue family.
    /// The host must synchronize slot reuse and submit frames in the order they were recorded.
    pub fn BUI_raster_vulkan_begin(r: *mut BuiRaster, command: vk::CommandBuffer, frame_slot: u32) -> c_int;

    /// Flush BUI drawing and return a readable image without ending or submitting the buffer.
    ///
    /// # Safety
    /// `r` must have an open Vulkan frame and `image` must point to writable storage. The output
    /// must not outlive its raster size/resources, and its layout must be restored after host copies.
    pub fn BUI_raster_vulkan_end(r: *mut BuiRaster, image: *mut BuiVulkanImage) -> c_int;

    /// Register a read-only view for this raster; free its ID with `BUI_texture_free`.
    ///
    /// # Safety
    /// `texture` must describe a compatible live view on `r`'s device. Keep it readable and alive
    /// through all submitted uses, and do not alias this raster's output image.
    pub fn BUI_texture_vulkan_import(r: *mut BuiRaster, texture: *const BuiVulkanTexture) -> c_int;

    /// Replace an import in paint order; earlier draws retain their earlier view.
    ///
    /// # Safety
    /// `texture` must satisfy the import contract. Both old and new views/layouts must remain
    /// valid for their respective recorded uses; updating the registry does not wait for the GPU.
    pub fn BUI_texture_vulkan_update(id: c_int, texture: *const BuiVulkanTexture) -> c_int;
}

#[cfg(test)]
mod tests {
    use std::mem::{align_of, offset_of, size_of};

    use super::{BuiVulkanContext, BuiVulkanImage, BuiVulkanTexture};
    use crate::BuiMeshVertex;

    unsafe extern "C" {
        fn bui_rust_vulkan_abi(index: u32) -> usize;
    }

    #[test]
    fn hosting_struct_layouts_match_the_c_header() {
        let expected = [
            size_of::<BuiVulkanContext>(),
            align_of::<BuiVulkanContext>(),
            offset_of!(BuiVulkanContext, instance),
            offset_of!(BuiVulkanContext, physical_device),
            offset_of!(BuiVulkanContext, device),
            offset_of!(BuiVulkanContext, queue_family),
            offset_of!(BuiVulkanContext, frame_count),
            size_of::<BuiVulkanImage>(),
            align_of::<BuiVulkanImage>(),
            offset_of!(BuiVulkanImage, image),
            offset_of!(BuiVulkanImage, view),
            offset_of!(BuiVulkanImage, sampler),
            offset_of!(BuiVulkanImage, layout),
            offset_of!(BuiVulkanImage, width),
            offset_of!(BuiVulkanImage, height),
            size_of::<BuiVulkanTexture>(),
            align_of::<BuiVulkanTexture>(),
            offset_of!(BuiVulkanTexture, view),
            offset_of!(BuiVulkanTexture, layout),
            offset_of!(BuiVulkanTexture, width),
            offset_of!(BuiVulkanTexture, height),
            offset_of!(BuiVulkanTexture, linear),
            size_of::<BuiMeshVertex>(),
            align_of::<BuiMeshVertex>(),
            offset_of!(BuiMeshVertex, x),
            offset_of!(BuiMeshVertex, y),
            offset_of!(BuiMeshVertex, u),
            offset_of!(BuiMeshVertex, v),
            offset_of!(BuiMeshVertex, col),
        ];
        for (index, rust) in expected.into_iter().enumerate() {
            // SAFETY: the probe returns a number only and has no Vulkan/device dependency.
            assert_eq!(
                unsafe { bui_rust_vulkan_abi(index as u32) },
                rust,
                "hosting ABI field {index}"
            );
        }
    }

    #[test]
    fn hosting_symbols_reject_an_empty_device_without_loading_vulkan() {
        let context = BuiVulkanContext::default();
        // SAFETY: the C boundary explicitly rejects null rasters and null device handles before
        // looking up a loader or touching Vulkan. This links the public hosting API on CPU CI.
        assert_eq!(
            unsafe { super::BUI_raster_vulkan_attach(std::ptr::null_mut(), &context) },
            0
        );
    }
}
