/* Small offscreen Vulkan host shared by the public example and embedding test.
 * Kept separate so the example focuses on the BUI frame contract.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "GPU_vulkan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SLOTS
#define SLOTS 3
#endif
#ifndef SIDE
#define SIDE 64
#endif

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

static VKAPI_ATTR VkBool32 VKAPI_CALL validation_message(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
    const VkDebugUtilsMessengerCallbackDataEXT *message, void *user)
{
  (void)type;
  Host *h = (Host *)user;
  if (severity & (VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                  VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)) {
    h->validation_messages++;
    fprintf(stderr, "bui gpu: Vulkan validation %s: %s\n",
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

static int host_source_create(Host *h, VkImage *source, VkDeviceMemory *source_memory,
                              VkImageView *source_view)
{
  VkImageCreateInfo image = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  image.imageType = VK_IMAGE_TYPE_2D;
  image.format = VK_FORMAT_R32G32B32A32_SFLOAT;
  image.extent = (VkExtent3D){1, 1, 1};
  image.mipLevels = image.arrayLayers = 1;
  image.samples = VK_SAMPLE_COUNT_1_BIT;
  image.tiling = VK_IMAGE_TILING_OPTIMAL;
  image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (vkCreateImage(h->device, &image, NULL, source) != VK_SUCCESS) {
    return 0;
  }
  VkMemoryRequirements need;
  vkGetImageMemoryRequirements(h->device, *source, &need);
  VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  memory.allocationSize = need.size;
  memory.memoryTypeIndex = memory_type(h, need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (memory.memoryTypeIndex == UINT32_MAX ||
      vkAllocateMemory(h->device, &memory, NULL, source_memory) != VK_SUCCESS ||
      vkBindImageMemory(h->device, *source, *source_memory, 0) != VK_SUCCESS) {
    return 0;
  }
  VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  view.image = *source;
  view.viewType = VK_IMAGE_VIEW_TYPE_2D;
  view.format = image.format;
  view.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  return vkCreateImageView(h->device, &view, NULL, source_view) == VK_SUCCESS;
}

static void host_source_free(Host *h, VkImage source, VkDeviceMemory memory, VkImageView view)
{
  vkDestroyImageView(h->device, view, NULL);
  vkDestroyImage(h->device, source, NULL);
  vkFreeMemory(h->device, memory, NULL);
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
    PFN_vkCreateDebugUtilsMessengerEXT create =
        (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(h->instance,
                                                                  "vkCreateDebugUtilsMessengerEXT");
    h->destroy_messenger = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
        h->instance, "vkDestroyDebugUtilsMessengerEXT");
    if (!create || !h->destroy_messenger ||
        create(h->instance, &messenger, NULL, &h->messenger) != VK_SUCCESS) {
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
    VkQueueFamilyProperties *queues = (VkQueueFamilyProperties *)malloc(sizeof(*queues) * families);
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
        vkCreateBuffer(h->device, &buffer, NULL, &s->buffer) != VK_SUCCESS) {
      return 0;
    }
    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(h->device, s->buffer, &need);
    VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    memory.allocationSize = need.size;
    memory.memoryTypeIndex =
        memory_type(h, need.memoryTypeBits,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (memory.memoryTypeIndex == UINT32_MAX ||
        vkAllocateMemory(h->device, &memory, NULL, &s->memory) != VK_SUCCESS ||
        vkBindBufferMemory(h->device, s->buffer, s->memory, 0) != VK_SUCCESS ||
        vkMapMemory(h->device, s->memory, 0, VK_WHOLE_SIZE, 0, (void **)&s->pixels) != VK_SUCCESS) {
      return 0;
    }
  }
  return host_source_create(h, &h->source, &h->source_memory, &h->source_view);
}

static void barrier(VkCommandBuffer command, VkImage image, VkImageLayout before,
                    VkImageLayout after)
{
  VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = before == VK_IMAGE_LAYOUT_UNDEFINED
                        ? 0
                        : VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.oldLayout = before;
  b.newLayout = after;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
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
    host_source_free(h, h->source, h->source_memory, h->source_view);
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
