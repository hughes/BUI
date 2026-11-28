/* Vulkan hosting: draw BUI in an application's Vulkan frame, without another device,
 * command submission or CPU image copy. Built with BUI_GPU_VULKAN=ON (Windows).
 * SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "GPU_raster.h"
#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BuiVulkanContext {
  VkInstance instance;
  VkPhysicalDevice physical_device;
  VkDevice device;
  uint32_t queue_family;
  uint32_t frame_count;
} BuiVulkanContext;

typedef struct BuiVulkanImage {
  VkImage image;
  VkImageView view;
  VkSampler sampler;
  VkImageLayout layout;
  uint32_t width, height;
} BuiVulkanImage;

typedef struct BuiVulkanTexture {
  /* Same device; sampled, single-sample 2D color view with float-compatible format. */
  VkImageView view;
  VkImageLayout layout; /* SHADER_READ_ONLY_OPTIMAL or GENERAL; the host maintains it */
  int width, height;
  int linear; /* encode linear RGB to sRGB when BUI_raster_mesh samples this image */
} BuiVulkanTexture;

/* Synchronous: makes BUI-owned pipelines on the borrowed Vulkan 1.1 device. The host owns all
 * supplied handles and their synchronization. No queue is submitted or waited by BUI. */
int BUI_raster_vulkan_attach(BuiRaster *r, const BuiVulkanContext *context);
/* Outside a render pass, after the host has waited for this slot's previous work. The supplied
 * primary command buffer is already recording on queue_family. Do all raster/kit drawing before
 * end. Submit every completed frame exactly once, in recording order, to the same graphics queue;
 * slots do not make the persistent target/atlases independent between queues. Initialization
 * uploads are recorded on the first begin. Slots are in [0, frame_count).
 * Recording cannot be rolled back: if a buffer containing BUI commands is abandoned, discard all
 * unsubmitted BUI buffers, finish submitted uses, then release and reattach before drawing again. */
int BUI_raster_vulkan_begin(BuiRaster *r, VkCommandBuffer command, uint32_t frame_slot);
/* Flushes the UI, ends its render passes and leaves its persistent BGRA8_UNORM image readable.
 * The image holds premultiplied, display-encoded colors. Decode RGB when presenting to an sRGB
 * attachment. BUI owns the returned handles until resize/release; the host only samples them.
 * Does not end, reset or submit the command buffer. Dimensions equal the raster's dimensions. */
int BUI_raster_vulkan_end(BuiRaster *r, BuiVulkanImage *image);
/* A read-only view on the attached device, with no CPU copy. Draw with BUI_raster_mesh and free
 * with BUI_texture_free. Update replaces the view/size in paint order; the host keeps old views
 * and their declared readable layouts alive until their submitted uses complete. The image needs
 * SAMPLED usage and a format supporting sampled-image access (linear filtering too unless the mesh
 * uses BUI_MESH_NEAREST; effects always use linear filtering). Dimensions describe the view's base
 * mip. Integer, depth/stencil, array and multisampled views are unsupported. Imports belong to this
 * raster and become invalid on its release. Other rasters cannot sample them. The active output
 * view cannot be imported; the host must also prevent other views of that same image from aliasing
 * the active output. */
int BUI_texture_vulkan_import(BuiRaster *r, const BuiVulkanTexture *texture);
int BUI_texture_vulkan_update(int id, const BuiVulkanTexture *texture);
/* Release with BUI_raster_gpu_release (or BUI_raster_free), after the host has finished ALL work
 * using BUI resources. Implicit readback/presentation are unavailable in borrowed mode: the
 * host records its own copies/presentation after end and supplies the submission/fences. */

#ifdef __cplusplus
}
#endif
