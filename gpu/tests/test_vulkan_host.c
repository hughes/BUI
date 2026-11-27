/* Borrowed Vulkan frames: three host-owned slots, sampled scene views, color encoding,
 * resize and release without a second device, implicit submission or CPU texture backing.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "GPU_vulkan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 3
#define SIDE 64

typedef struct Slot {
  VkCommandBuffer command;
  VkFence fence;
  VkBuffer buffer;
  VkDeviceMemory memory;
  uint32_t *pixels;
  int pending, width, height, linear;
} Slot;

typedef struct Host {
  VkInstance instance;
  VkDebugUtilsMessengerEXT messenger;
  PFN_vkDestroyDebugUtilsMessengerEXT destroy_messenger;
  int validation_messages;
  VkPhysicalDevice physical;
  VkDevice device;
  VkQueue queue;
  uint32_t family;
  VkCommandPool pool;
  VkImage source;
  VkDeviceMemory source_memory;
  VkImageView source_view;
  VkImageLayout source_layout;
  Slot slots[SLOTS];
} Host;

static VKAPI_ATTR VkBool32 VKAPI_CALL
validation_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                   VkDebugUtilsMessageTypeFlagsEXT type,
                   const VkDebugUtilsMessengerCallbackDataEXT *message,
                   void *user)
{
  (void)type;
  Host *h = (Host *)user;
  if (severity & (VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                  VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT))
  {
    h->validation_messages++;
    fprintf(stderr,
            "bui gpu: Vulkan validation %s: %s\n",
            severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? "error" : "warning",
            message->pMessage);
  }
  return VK_FALSE;
}

static int check(const char *what, int ok)
{
  if (!ok) {
    fprintf(stderr, "Vulkan host: %s failed\n", what);
  }
  return ok;
}

static uint32_t memory_type(Host *h, uint32_t bits, VkMemoryPropertyFlags flags)
{
  VkPhysicalDeviceMemoryProperties memory;
  vkGetPhysicalDeviceMemoryProperties(h->physical, &memory);
  for (uint32_t i = 0; i < memory.memoryTypeCount; i++) {
    if ((bits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags) {
      return i;
    }
  }
  return UINT32_MAX;
}

static int host_create(Host *h)
{
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  info.pApplicationInfo = &app;
  const char *debug = getenv("BUI_GPU_DEBUG");
  const char *layer = "VK_LAYER_KHRONOS_validation";
  info.enabledLayerCount = debug && debug[0] >= '2' ? 1 : 0;
  info.ppEnabledLayerNames = &layer;
  const char *extension = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
  VkDebugUtilsMessengerCreateInfoEXT messenger = {
      VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
  messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
  messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
  messenger.pfnUserCallback = validation_message;
  messenger.pUserData = h;
  info.enabledExtensionCount = info.enabledLayerCount;
  info.ppEnabledExtensionNames = &extension;
  info.pNext = info.enabledLayerCount ? &messenger : NULL;
  if (vkCreateInstance(&info, NULL, &h->instance) != VK_SUCCESS) {
    return 0;
  }
  if (info.enabledLayerCount) {
    PFN_vkCreateDebugUtilsMessengerEXT create = (PFN_vkCreateDebugUtilsMessengerEXT)
        vkGetInstanceProcAddr(h->instance, "vkCreateDebugUtilsMessengerEXT");
    h->destroy_messenger = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
        h->instance, "vkDestroyDebugUtilsMessengerEXT");
    if (!create || !h->destroy_messenger ||
        create(h->instance, &messenger, NULL, &h->messenger) != VK_SUCCESS)
    {
      return 0;
    }
  }
  uint32_t count = 0;
  if (vkEnumeratePhysicalDevices(h->instance, &count, NULL) != VK_SUCCESS || !count) {
    return 0;
  }
  VkPhysicalDevice *devices = (VkPhysicalDevice *)malloc(sizeof(*devices) * count);
  if (!devices) {
    return 0;
  }
  if (vkEnumeratePhysicalDevices(h->instance, &count, devices) != VK_SUCCESS) {
    free(devices);
    return 0;
  }
  for (uint32_t i = 0; i < count && !h->physical; i++) {
    uint32_t families = 0;
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(devices[i], &properties);
    if (properties.apiVersion < VK_API_VERSION_1_1) {
      continue;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &families, NULL);
    VkQueueFamilyProperties *queues = (VkQueueFamilyProperties *)malloc(sizeof(*queues) *
                                                                        families);
    if (!queues) {
      continue;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &families, queues);
    for (uint32_t j = 0; j < families; j++) {
      if (queues[j].queueCount && (queues[j].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
        h->physical = devices[i];
        h->family = j;
        break;
      }
    }
    free(queues);
  }
  free(devices);
  if (!h->physical) {
    return 0;
  }
  const float priority = 1;
  VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  queue.queueFamilyIndex = h->family;
  queue.queueCount = 1;
  queue.pQueuePriorities = &priority;
  VkDeviceCreateInfo device = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  device.queueCreateInfoCount = 1;
  device.pQueueCreateInfos = &queue;
  if (vkCreateDevice(h->physical, &device, NULL, &h->device) != VK_SUCCESS) {
    return 0;
  }
  vkGetDeviceQueue(h->device, h->family, 0, &h->queue);
  VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pool.queueFamilyIndex = h->family;
  pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  if (vkCreateCommandPool(h->device, &pool, NULL, &h->pool) != VK_SUCCESS) {
    return 0;
  }
  for (int i = 0; i < SLOTS; i++) {
    Slot *s = &h->slots[i];
    VkCommandBufferAllocateInfo command = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    command.commandPool = h->pool;
    command.commandBufferCount = 1;
    command.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkBufferCreateInfo buffer = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    buffer.size = SIDE * SIDE * sizeof(uint32_t);
    buffer.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkAllocateCommandBuffers(h->device, &command, &s->command) != VK_SUCCESS ||
        vkCreateFence(h->device, &fence, NULL, &s->fence) != VK_SUCCESS ||
        vkCreateBuffer(h->device, &buffer, NULL, &s->buffer) != VK_SUCCESS)
    {
      return 0;
    }
    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(h->device, s->buffer, &need);
    VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    memory.allocationSize = need.size;
    memory.memoryTypeIndex = memory_type(h,
                                         need.memoryTypeBits,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (memory.memoryTypeIndex == UINT32_MAX ||
        vkAllocateMemory(h->device, &memory, NULL, &s->memory) != VK_SUCCESS ||
        vkBindBufferMemory(h->device, s->buffer, s->memory, 0) != VK_SUCCESS ||
        vkMapMemory(h->device, s->memory, 0, VK_WHOLE_SIZE, 0, (void **)&s->pixels) != VK_SUCCESS)
    {
      return 0;
    }
  }
  VkImageCreateInfo image = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  image.imageType = VK_IMAGE_TYPE_2D;
  image.format = VK_FORMAT_R32G32B32A32_SFLOAT;
  image.extent = (VkExtent3D){1, 1, 1};
  image.mipLevels = image.arrayLayers = 1;
  image.samples = VK_SAMPLE_COUNT_1_BIT;
  image.tiling = VK_IMAGE_TILING_OPTIMAL;
  image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (vkCreateImage(h->device, &image, NULL, &h->source) != VK_SUCCESS) {
    return 0;
  }
  VkMemoryRequirements need;
  vkGetImageMemoryRequirements(h->device, h->source, &need);
  VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  memory.allocationSize = need.size;
  memory.memoryTypeIndex = memory_type(
      h, need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (memory.memoryTypeIndex == UINT32_MAX ||
      vkAllocateMemory(h->device, &memory, NULL, &h->source_memory) != VK_SUCCESS ||
      vkBindImageMemory(h->device, h->source, h->source_memory, 0) != VK_SUCCESS)
  {
    return 0;
  }
  VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  view.image = h->source;
  view.viewType = VK_IMAGE_VIEW_TYPE_2D;
  view.format = image.format;
  view.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  return vkCreateImageView(h->device, &view, NULL, &h->source_view) == VK_SUCCESS;
}

static void barrier(VkCommandBuffer command,
                    VkImage image,
                    VkImageLayout before,
                    VkImageLayout after)
{
  VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = before == VK_IMAGE_LAYOUT_UNDEFINED ?
                        0 :
                        VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.oldLayout = before;
  b.newLayout = after;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(command,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       0,
                       0,
                       NULL,
                       0,
                       NULL,
                       1,
                       &b);
}

static int slot_check(Host *h, Slot *s)
{
  if (vkWaitForFences(h->device, 1, &s->fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
    return 0;
  }
  if (s->pending) {
    const uint32_t center = s->pixels[(s->height / 2) * s->width + s->width / 2];
    const int expected[2][3] = {{64, 128, 191}, {137, 188, 225}};
    for (int channel = 0; channel < 3; channel++) {
      const int actual = (center >> (16 - channel * 8)) & 255;
      if (abs(actual - expected[s->linear][channel]) > 2) {
        fprintf(stderr,
                "Vulkan host: imported pixel %08x, encoding %d, channel %d\n",
                (unsigned)center,
                s->linear,
                channel);
        return 0;
      }
    }
  }
  return 1;
}

static int render(Host *h, BuiRaster *r, BuiRaster *peer, int texture, int effect, int n)
{
  const uint32_t slot = (uint32_t)n % SLOTS;
  Slot *s = &h->slots[slot];
  if (!slot_check(h, s) || vkResetCommandBuffer(s->command, 0) != VK_SUCCESS) {
    return 0;
  }
  VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (vkBeginCommandBuffer(s->command, &begin) != VK_SUCCESS ||
      !BUI_raster_vulkan_begin(r, s->command, slot))
  {
    return 0;
  }
  barrier(s->command, h->source, h->source_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  const VkClearColorValue source = {{0.25f, 0.5f, 0.75f, 1}};
  const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdClearColorImage(
      s->command, h->source, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &source, 1, &range);
  h->source_layout = n % 3 == 0 ? VK_IMAGE_LAYOUT_GENERAL :
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  barrier(s->command, h->source, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, h->source_layout);
  BuiVulkanTexture imported = {h->source_view, h->source_layout, 1, 1, n & 1};
  if (!BUI_texture_vulkan_update(texture, &imported)) {
    return 0;
  }
  s->width = 24 + (n % 4) * 7;
  s->height = 20 + (n % 3) * 9;
  s->linear = imported.linear;
  BUI_raster_begin_frame(r, s->width, s->height);
  const float bg[4] = {0, 0, 0, 1};
  BUI_raster_fill_rect(r, 0, 0, (float)s->width, (float)s->height, bg);
  const BuiMeshVertex vertices[4] = {
      {2, 3, 0, 0, 0xFFFFFFFFu},
      {(float)s->width - 2, 3, 1, 0, 0xFFFFFFFFu},
      {(float)s->width - 2, (float)s->height - 3, 1, 1, 0xFFFFFFFFu},
      {2, (float)s->height - 3, 0, 1, 0xFFFFFFFFu}};
  const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
  BUI_raster_mesh(r, vertices, 4, indices, 6, BUI_MESH_NEAREST, texture, NULL, 0, 0);
  BUI_raster_end_frame(r);
  BuiVulkanImage image;
  if (!BUI_raster_vulkan_end(r, &image) ||
      !check("exact output dimensions",
             image.width == (uint32_t)s->width && image.height == (uint32_t)s->height) ||
      !check("no implicit readback", BUI_raster_pixels(r) == NULL) ||
      !check("no implicit presentation", !BUI_raster_present_native(r, NULL, 1)))
  {
    return 0;
  }
  BuiVulkanTexture feedback = {image.view, image.layout, (int)image.width, (int)image.height, 0};
  if (!check("output self-import rejected", BUI_texture_vulkan_import(r, &feedback) == 0) ||
      !check("output self-update rejected", !BUI_texture_vulkan_update(texture, &feedback)))
  {
    return 0;
  }
  int source_w = 0, source_h = 0;
  if (!check("rejected update keeps original import",
             BUI_texture_size(texture, &source_w, &source_h) && source_w == 1 && source_h == 1))
  {
    return 0;
  }
  /* Same logical device, different raster owner: reject before effect compilation or drawing. */
  if (!BUI_raster_vulkan_begin(peer, s->command, slot)) {
    return 0;
  }
  BUI_raster_begin_frame(peer, 8, 8);
  const int inputs[BUI_EFFECT_MAX_INPUTS] = {texture};
  if (!check("foreign effect input rejected",
             !BUI_raster_effect(peer, 0, 0, 8, 8, effect, inputs, NULL, 0)) ||
      !check("foreign input does not compile the effect", BUI_effect_error(effect)[0] == '\0'))
  {
    return 0;
  }
  BUI_raster_end_frame(peer);
  BuiVulkanImage peer_image;
  if (!check("rejected effect keeps borrowed frame valid",
             BUI_raster_vulkan_end(peer, &peer_image)))
  {
    return 0;
  }
  barrier(s->command, image.image, image.layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy copy = {0};
  copy.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = (VkExtent3D){image.width, image.height, 1};
  vkCmdCopyImageToBuffer(
      s->command, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s->buffer, 1, &copy);
  barrier(s->command, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image.layout);
  VkMemoryBarrier read = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  read.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(s->command,
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_HOST_BIT,
                       0,
                       1,
                       &read,
                       0,
                       NULL,
                       0,
                       NULL);
  if (!check("host still owns command recording", vkEndCommandBuffer(s->command) == VK_SUCCESS) ||
      vkResetFences(h->device, 1, &s->fence) != VK_SUCCESS)
  {
    return 0;
  }
  VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &s->command;
  if (vkQueueSubmit(h->queue, 1, &submit, s->fence) != VK_SUCCESS) {
    return 0;
  }
  s->pending = 1;
  return 1;
}

static void host_free(Host *h)
{
  if (h->device) {
    vkDeviceWaitIdle(h->device);
    for (int i = 0; i < SLOTS; i++) {
      Slot *s = &h->slots[i];
      if (s->pixels) {
        vkUnmapMemory(h->device, s->memory);
      }
      vkDestroyBuffer(h->device, s->buffer, NULL);
      vkFreeMemory(h->device, s->memory, NULL);
      vkDestroyFence(h->device, s->fence, NULL);
    }
    vkDestroyImageView(h->device, h->source_view, NULL);
    vkDestroyImage(h->device, h->source, NULL);
    vkFreeMemory(h->device, h->source_memory, NULL);
    vkDestroyCommandPool(h->device, h->pool, NULL);
    vkDestroyDevice(h->device, NULL);
  }
  if (h->messenger) {
    h->destroy_messenger(h->instance, h->messenger, NULL);
  }
  if (h->instance) {
    vkDestroyInstance(h->instance, NULL);
  }
}

int main(void)
{
  Host h = {0};
  if (!check("host device", host_create(&h))) {
    host_free(&h);
    return 1;
  }
  BuiRaster *r = BUI_raster_create(32, 24);
  BuiVulkanContext context = {h.instance, h.physical, h.device, h.family, SLOTS};
  BuiVulkanContext invalid = context;
  invalid.frame_count = 0;
  int ok = check("zero frame count rejected", r && !BUI_raster_vulkan_attach(r, &invalid));
  invalid = context;
  invalid.queue_family = UINT32_MAX;
  ok = ok && check("invalid queue family rejected", !BUI_raster_vulkan_attach(r, &invalid));
  ok = ok && check("borrowed attach", BUI_raster_vulkan_attach(r, &context));
  BuiRaster *peer = BUI_raster_create(8, 8);
  ok = ok &&
       check("second raster on same device", peer && BUI_raster_vulkan_attach(peer, &context));
  const int effect = BUI_effect_create(
      "foreign_import", "vec4 effect(vec2 p) { return input_color(0, p); }", 1, 0);
  ok = ok && check("effect registry", effect > 0);
  BuiVulkanImage unopened;
  ok = ok && check("frame boundary validation",
                   !BUI_raster_vulkan_end(r, &unopened) &&
                       !BUI_raster_vulkan_begin(r, h.slots[0].command, SLOTS) &&
                       !BUI_raster_vulkan_begin(r, VK_NULL_HANDLE, 0));
  BuiVulkanTexture source = {h.source_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 1, 0};
  int texture = ok ? BUI_texture_vulkan_import(r, &source) : 0;
  const uint32_t white = 0xFFFFFFFFu;
  ok = ok && check("read-only image import",
                   texture > 0 && !BUI_texture_update(texture, 0, 0, 1, 1, &white, 4));
  for (int n = 0; n < 12 && ok; n++) {
    ok = check("host frame", render(&h, r, peer, texture, effect, n));
  }
  for (int i = 0; i < SLOTS && ok; i++) {
    ok = slot_check(&h, &h.slots[i]);
  }
  vkDeviceWaitIdle(h.device);
  BUI_effect_free(effect);
  BUI_raster_free(peer);
  BUI_raster_free(r);
  ok = ok && check("imports invalidated on release", !BUI_texture_size(texture, NULL, NULL));
  VkBufferCreateInfo buffer = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  buffer.size = 64;
  buffer.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VkBuffer proof = VK_NULL_HANDLE;
  ok = ok && check("borrowed device survives release",
                   vkCreateBuffer(h.device, &buffer, NULL, &proof) == VK_SUCCESS);
  vkDestroyBuffer(h.device, proof, NULL);
  host_free(&h);
  ok = ok && check("no validation messages", h.validation_messages == 0);
  if (ok) {
    puts(
        "Vulkan host: three slots, imports, encoded/linear sampling, resize and ownership passed");
  }
  return ok ? 0 : 1;
}
