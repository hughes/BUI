/* Compile the public C structs with the same SDK/toolchain as the Rust binding.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "GPU_vulkan.h"
#include <stddef.h>

#ifdef _MSC_VER
#  define ALIGNOF(type) __alignof(type)
#else
#  define ALIGNOF(type) _Alignof(type)
#endif

size_t bui_rust_vulkan_abi(unsigned index)
{
  const size_t fields[] = {
      sizeof(BuiVulkanContext), ALIGNOF(BuiVulkanContext),
      offsetof(BuiVulkanContext, instance), offsetof(BuiVulkanContext, physical_device),
      offsetof(BuiVulkanContext, device), offsetof(BuiVulkanContext, queue_family),
      offsetof(BuiVulkanContext, frame_count),
      sizeof(BuiVulkanImage), ALIGNOF(BuiVulkanImage),
      offsetof(BuiVulkanImage, image), offsetof(BuiVulkanImage, view),
      offsetof(BuiVulkanImage, sampler), offsetof(BuiVulkanImage, layout),
      offsetof(BuiVulkanImage, width), offsetof(BuiVulkanImage, height),
      sizeof(BuiVulkanTexture), ALIGNOF(BuiVulkanTexture),
      offsetof(BuiVulkanTexture, view), offsetof(BuiVulkanTexture, layout),
      offsetof(BuiVulkanTexture, width), offsetof(BuiVulkanTexture, height),
      offsetof(BuiVulkanTexture, linear),
      sizeof(BuiMeshVertex), ALIGNOF(BuiMeshVertex),
      offsetof(BuiMeshVertex, x), offsetof(BuiMeshVertex, y),
      offsetof(BuiMeshVertex, u), offsetof(BuiMeshVertex, v), offsetof(BuiMeshVertex, col),
  };
  return index < sizeof(fields) / sizeof(fields[0]) ? fields[index] : (size_t)-1;
}
