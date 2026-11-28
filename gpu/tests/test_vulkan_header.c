/* A consumer of GPU_vulkan.h inherits its SDK headers from bui::gpu, without linking
 * Vulkan::Vulkan. The optional backend does not add a runtime loader dependency.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "GPU_vulkan.h"

int main(void)
{
  BuiVulkanContext context = {0};
  return BUI_raster_vulkan_attach(NULL, &context) != 0;
}
