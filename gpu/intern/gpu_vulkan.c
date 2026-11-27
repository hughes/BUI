/* BUI GPU renderer: the Vulkan 1.1 backend of gpu_device.c (Windows).
 *
 * Uses the shared batches, atlases and HLSL widget shaders. Two fenced frame contexts keep
 * uploads, descriptor sets and retired objects alive until their commands finish. Drawing
 * preserves the frame target; present copies it into the acquired swap-chain image (whose
 * contents and age Vulkan does not promise to preserve).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#if defined(_WIN32) && defined(BUI_GPU) && defined(BUI_GPU_VULKAN)

#  define VK_USE_PLATFORM_WIN32_KHR
#  define VK_NO_PROTOTYPES
#  include "gpu_device.h"
#  include "gpu_vulkan_shaders.h"

#  include <limits.h>
#  include <shaderc/shaderc.h>
#  include <stdio.h>
#  include <stdlib.h>
#  include <string.h>
#  include <vulkan/vulkan.h>

#  define FRAMES 2
#  define UPLOAD_CHUNK ((size_t)4 << 20)
#  define SETS 256
#  define TEXTURES 16
#  define FORMATS 4

/* Loading optional APIs here keeps an ordinary CPU/D3D application runnable without the
 * Vulkan loader or shader compiler installed. The process keeps the modules, as on D3D. */
#  define VK_FUNCTIONS(X) \
    X(vkAcquireNextImageKHR) \
    X(vkAllocateCommandBuffers) \
    X(vkAllocateDescriptorSets) \
    X(vkGetInstanceProcAddr) X(vkAllocateMemory) X(vkBeginCommandBuffer) X(vkBindBufferMemory) X( \
        vkBindImageMemory) X(vkCmdBeginRenderPass) X(vkCmdBindDescriptorSets) X(vkCmdBindIndexBuffer) \
        X(vkCmdBindPipeline) X(vkCmdBindVertexBuffers) X(vkCmdClearAttachments) X( \
            vkCmdClearColorImage) X(vkCmdCopyBufferToImage) X(vkCmdCopyImage) X(vkCmdCopyImageToBuffer) \
            X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdEndRenderPass) X(vkCmdPipelineBarrier) X( \
                vkCmdSetScissor) X(vkCmdSetViewport) X(vkCreateBuffer) X(vkCreateCommandPool) \
                X(vkCreateDescriptorPool) X(vkCreateDescriptorSetLayout) X(vkCreateDevice) X( \
                    vkCreateFence) X(vkCreateFramebuffer) X(vkCreateGraphicsPipelines) \
                    X(vkCreateImage) X(vkCreateImageView) X(vkCreateInstance) X( \
                        vkCreatePipelineLayout) X(vkCreateRenderPass) X(vkCreateSampler) \
                        X(vkCreateSemaphore) X(vkCreateShaderModule) X(vkCreateSwapchainKHR) X( \
                            vkCreateWin32SurfaceKHR) X(vkDestroyBuffer) X(vkDestroyCommandPool) \
                            X(vkDestroyDescriptorPool) X(vkDestroyDescriptorSetLayout) X( \
                                vkDestroyDevice) X(vkDestroyFence) X(vkDestroyFramebuffer) \
                                X(vkDestroyImage) X(vkDestroyImageView) X(vkDestroyInstance) X( \
                                    vkDestroyPipeline) X(vkDestroyPipelineLayout) X(vkDestroyRenderPass) \
                                    X(vkDestroySampler) X(vkDestroySemaphore) X( \
                                        vkDestroyShaderModule) X(vkDestroySurfaceKHR) \
                                        X(vkDestroySwapchainKHR) X(vkDeviceWaitIdle) X( \
                                            vkEndCommandBuffer) X(vkEnumerateInstanceLayerProperties) \
                                            X(vkEnumeratePhysicalDevices) X(vkFreeMemory) X( \
                                                vkGetBufferMemoryRequirements) X(vkGetDeviceQueue) \
                                                X(vkGetImageMemoryRequirements) X( \
                                                    vkGetPhysicalDeviceMemoryProperties) \
                                                    X(vkGetPhysicalDeviceProperties) X( \
                                                        vkGetPhysicalDeviceQueueFamilyProperties) \
                                                        X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X( \
                                                            vkGetPhysicalDeviceSurfaceFormatsKHR) \
                                                            X(vkGetPhysicalDeviceSurfaceSupportKHR) X( \
                                                                vkGetPhysicalDeviceSurfacePresentModesKHR) \
                                                                X(vkGetSwapchainImagesKHR) X( \
                                                                    vkMapMemory) X(vkQueuePresentKHR) \
                                                                    X(vkQueueSubmit) X( \
                                                                        vkQueueWaitIdle) \
                                                                        X(vkResetCommandPool) X( \
                                                                            vkResetDescriptorPool) \
                                                                            X(vkResetFences) X( \
                                                                                vkUnmapMemory) \
                                                                                X(vkUpdateDescriptorSets) \
                                                                                    X(vkWaitForFences)

#  define VK_DECLARE(name) static PFN_##name name;
VK_FUNCTIONS(VK_DECLARE)
#  undef VK_DECLARE

static int vulkan_available;
static BOOL CALLBACK vulkan_load(PINIT_ONCE once, PVOID param, PVOID *context)
{
  (void)once;
  (void)param;
  (void)context;
  HMODULE module = LoadLibraryExW(L"vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!module) {
    module = LoadLibraryExW(L"vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
  }
  if (module) {
    vulkan_available = 1;
#  define VK_LOAD(name) \
    name = (PFN_##name)(void *)GetProcAddress(module, #name); \
    vulkan_available &= name != NULL;
    VK_FUNCTIONS(VK_LOAD)
#  undef VK_LOAD
  }
  return TRUE;
}

#  define SHADERC_FUNCTIONS(X) \
    X(shaderc_compiler_t, shaderc_compiler_initialize, (void)) \
    X(void, shaderc_compiler_release, (shaderc_compiler_t)) \
    X(shaderc_compile_options_t, shaderc_compile_options_initialize, (void)) \
    X(void, shaderc_compile_options_release, (shaderc_compile_options_t)) \
    X(void, \
      shaderc_compile_options_set_source_language, \
      (shaderc_compile_options_t, shaderc_source_language)) \
    X(void, \
      shaderc_compile_options_set_target_env, \
      (shaderc_compile_options_t, shaderc_target_env, uint32_t)) \
    X(void, shaderc_compile_options_set_auto_map_locations, (shaderc_compile_options_t, bool)) \
    X(void, \
      shaderc_compile_options_set_binding_base, \
      (shaderc_compile_options_t, shaderc_uniform_kind, uint32_t)) \
    X(shaderc_compilation_result_t, \
      shaderc_compile_into_spv, \
      (shaderc_compiler_t, \
       const char *, \
       size_t, \
       shaderc_shader_kind, \
       const char *, \
       const char *, \
       const shaderc_compile_options_t)) \
    X(shaderc_compilation_status, \
      shaderc_result_get_compilation_status, \
      (const shaderc_compilation_result_t)) \
    X(const char *, shaderc_result_get_bytes, (const shaderc_compilation_result_t)) \
    X(size_t, shaderc_result_get_length, (const shaderc_compilation_result_t)) \
    X(const char *, shaderc_result_get_error_message, (const shaderc_compilation_result_t)) \
    X(void, shaderc_result_release, (shaderc_compilation_result_t))

static struct {
#  define SHADERC_DECLARE(result, name, args) result(*name) args;
  SHADERC_FUNCTIONS(SHADERC_DECLARE)
#  undef SHADERC_DECLARE
} shader_api;

static int shaderc_available;
static BOOL CALLBACK shaderc_load(PINIT_ONCE once, PVOID param, PVOID *context)
{
  (void)once;
  (void)param;
  (void)context;
  HMODULE module = LoadLibraryExW(
      L"shaderc_shared.dll", NULL, LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
  if (module) {
    shaderc_available = 1;
#  define SHADERC_LOAD(result, name, args) \
    shader_api.name = (result(*) args)(void *)GetProcAddress(module, #name); \
    shaderc_available &= shader_api.name != NULL;
    SHADERC_FUNCTIONS(SHADERC_LOAD)
#  undef SHADERC_LOAD
  }
  return TRUE;
}

struct BuiGpuTex {
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view;
  VkFramebuffer framebuffer;
  VkImageLayout layout;
  VkFormat format;
  int w, h, texel;
  int borrowed, linear;
  struct BuiGpuTex *next;
};

struct BuiGpuProg {
  VkShaderModule vs, ps;
  VkPipeline pipeline[FORMATS];
  struct BuiGpuProg *next;
};

typedef struct Chunk {
  VkBuffer buffer;
  VkDeviceMemory memory;
  uint8_t *cpu;
  size_t size, used;
  struct Chunk *next;
} Chunk;

typedef struct Descriptors {
  VkDescriptorPool pool;
  int used;
  struct Descriptors *next;
} Descriptors;

typedef struct Frame {
  VkCommandPool pool;
  VkCommandBuffer command;
  Descriptors *descriptors, *current_descriptors;
  VkFence fence;
  VkSemaphore acquired;
  Chunk *chunks;
  BuiGpuTex *dead;
  BuiGpuProg *dead_programs;
} Frame;

typedef struct Upload {
  VkBuffer buffer;
  VkDeviceSize offset;
  uint8_t *cpu;
} Upload;

typedef struct VkGpu {
  VkInstance instance;
  VkDebugUtilsMessengerEXT messenger;
  PFN_vkDestroyDebugUtilsMessengerEXT destroy_messenger;
  volatile LONG validation_warnings, validation_errors;
  VkPhysicalDevice physical;
  VkPhysicalDeviceMemoryProperties memory;
  VkDevice device;
  VkQueue queue;
  uint32_t family;
  size_t uniform_align;
  uint32_t max_texture;
  VkSurfaceKHR surface;
  VkSwapchainKHR swap;
  VkImage *back;
  VkSemaphore *finished;
  uint32_t n_back;
  VkExtent2D extent;
  VkFormat swap_format;
  VkRenderPass pass[FORMATS];
  VkDescriptorSetLayout descriptors;
  VkPipelineLayout layout;
  VkPipeline pipeline[3];
  VkSampler sampler[2];
  Frame *frame;
  uint32_t frame_count;
  int borrowed, initialized;
  int cur, open, lost;
  BuiGpuTex *active, *target, *uint_zero;
} VkGpu;

#  define DEV(g) ((VkGpu *)(g)->dev)

static VKAPI_ATTR VkBool32 VKAPI_CALL
validation_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                   VkDebugUtilsMessageTypeFlagsEXT types,
                   const VkDebugUtilsMessengerCallbackDataEXT *message,
                   void *data)
{
  (void)types;
  VkGpu *d = (VkGpu *)data;
  const int error = (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0;
  InterlockedIncrement(error ? &d->validation_errors : &d->validation_warnings);
  fprintf(stderr,
          "bui gpu: Vulkan validation %s: %s\n",
          error ? "error" : "warning",
          message->pMessage);
  return VK_FALSE;
}

static const VkFormat target_formats[FORMATS] = {VK_FORMAT_B8G8R8A8_UNORM,
                                                 VK_FORMAT_R8G8B8A8_UNORM,
                                                 VK_FORMAT_R16G16B16A16_SFLOAT,
                                                 VK_FORMAT_R32G32B32A32_SFLOAT};

static int failed(VkGpu *d, VkResult result, const char *what)
{
  if (result == VK_SUCCESS) {
    return 0;
  }
  bui_gpu_fail(what, result);
  if (result == VK_ERROR_DEVICE_LOST) {
    d->lost = 1;
  }
  return 1;
}

static void texture_destroy(VkGpu *d, BuiGpuTex *t)
{
  if (!t) {
    return;
  }
  if (!t->borrowed) {
    vkDestroyFramebuffer(d->device, t->framebuffer, NULL);
    vkDestroyImageView(d->device, t->view, NULL);
    vkDestroyImage(d->device, t->image, NULL);
    vkFreeMemory(d->device, t->memory, NULL);
  }
  free(t);
}

static void program_destroy(VkGpu *d, BuiGpuProg *p)
{
  for (int i = 0; i < FORMATS; i++) {
    vkDestroyPipeline(d->device, p->pipeline[i], NULL);
  }
  vkDestroyShaderModule(d->device, p->vs, NULL);
  vkDestroyShaderModule(d->device, p->ps, NULL);
  free(p);
}

static void frame_collect(VkGpu *d, Frame *f)
{
  while (f->dead) {
    BuiGpuTex *t = f->dead;
    f->dead = t->next;
    texture_destroy(d, t);
  }
  while (f->dead_programs) {
    BuiGpuProg *p = f->dead_programs;
    f->dead_programs = p->next;
    program_destroy(d, p);
  }
}

static void end_pass(VkGpu *d)
{
  if (d->active) {
    vkCmdEndRenderPass(d->frame[d->cur].command);
    d->active = NULL;
  }
}

static int commands(VkGpu *d)
{
  if (d->lost) {
    return 0;
  }
  if (d->open) {
    return 1;
  }
  if (d->borrowed) {
    return 0; /* only begin_host may select/reuse a host frame */
  }
  Frame *f = &d->frame[d->cur];
  if (failed(
          d, vkWaitForFences(d->device, 1, &f->fence, VK_TRUE, UINT64_MAX), "Vulkan frame fence"))
  {
    return 0;
  }
  frame_collect(d, f);
  for (Chunk *c = f->chunks; c; c = c->next) {
    c->used = 0;
  }
  if (failed(d, vkResetCommandPool(d->device, f->pool, 0), "Vulkan command pool")) {
    return 0;
  }
  for (Descriptors *p = f->descriptors; p; p = p->next) {
    if (failed(d, vkResetDescriptorPool(d->device, p->pool, 0), "Vulkan descriptor pool")) {
      return 0;
    }
    p->used = 0;
  }
  f->current_descriptors = f->descriptors;
  VkCommandBufferBeginInfo info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  if (failed(d, vkBeginCommandBuffer(f->command, &info), "Vulkan command begin")) {
    return 0;
  }
  d->open = 1;
  return 1;
}

static int submit(VkGpu *d, VkSemaphore wait, VkSemaphore signal, int block)
{
  if (d->borrowed) {
    return 0; /* submission and its synchronization belong to the host */
  }
  if (d->lost) {
    return 0;
  }
  if (!d->open) {
    return !block || !failed(d, vkQueueWaitIdle(d->queue), "Vulkan queue wait");
  }
  Frame *f = &d->frame[d->cur];
  end_pass(d);
  if (failed(d, vkEndCommandBuffer(f->command), "Vulkan command end")) {
    d->lost = 1;
    return 0;
  }
  VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo info = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
  info.waitSemaphoreCount = wait ? 1 : 0;
  info.pWaitSemaphores = wait ? &wait : NULL;
  info.pWaitDstStageMask = wait ? &stage : NULL;
  info.commandBufferCount = 1;
  info.pCommandBuffers = &f->command;
  info.signalSemaphoreCount = signal ? 1 : 0;
  info.pSignalSemaphores = signal ? &signal : NULL;
  if (failed(d, vkResetFences(d->device, 1, &f->fence), "Vulkan fence reset") ||
      failed(d, vkQueueSubmit(d->queue, 1, &info, f->fence), "Vulkan submit"))
  {
    d->lost = 1; /* its unsignaled fence must never be waited on again */
    return 0;
  }
  d->open = 0;
  d->cur = (d->cur + 1) % d->frame_count;
  return !block || !failed(d,
                           vkWaitForFences(d->device, 1, &f->fence, VK_TRUE, UINT64_MAX),
                           "Vulkan submit wait");
}

static uint32_t memory_type(VkGpu *d, uint32_t bits, VkMemoryPropertyFlags flags)
{
  for (uint32_t i = 0; i < d->memory.memoryTypeCount; i++) {
    if ((bits & (1u << i)) && (d->memory.memoryTypes[i].propertyFlags & flags) == flags) {
      return i;
    }
  }
  return UINT32_MAX;
}

static int upload(VkGpu *d, size_t bytes, size_t align, Upload *r)
{
  if (!bytes || !commands(d)) {
    return 0;
  }
  Frame *f = &d->frame[d->cur];
  Chunk **slot = &f->chunks;
  size_t offset = 0;
  while (*slot) {
    offset = ((*slot)->used + align - 1) / align * align;
    if (offset <= (*slot)->size && bytes <= (*slot)->size - offset) {
      break;
    }
    slot = &(*slot)->next;
  }
  if (!*slot) {
    Chunk *c = (Chunk *)calloc(1, sizeof(*c));
    if (!c) {
      return 0;
    }
    *slot = c;
    c->size = bytes > UPLOAD_CHUNK ? bytes : UPLOAD_CHUNK;
    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = c->size;
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    if (failed(d, vkCreateBuffer(d->device, &info, NULL, &c->buffer), "Vulkan upload buffer")) {
      return 0;
    }
    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(d->device, c->buffer, &need);
    VkMemoryAllocateInfo alloc = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = need.size;
    alloc.memoryTypeIndex = memory_type(d,
                                        need.memoryTypeBits,
                                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (alloc.memoryTypeIndex == UINT32_MAX ||
        failed(d, vkAllocateMemory(d->device, &alloc, NULL, &c->memory), "Vulkan upload memory") ||
        failed(
            d, vkBindBufferMemory(d->device, c->buffer, c->memory, 0), "Vulkan upload binding") ||
        failed(d,
               vkMapMemory(d->device, c->memory, 0, VK_WHOLE_SIZE, 0, (void **)&c->cpu),
               "Vulkan upload map"))
    {
      return 0;
    }
    offset = 0;
  }
  Chunk *c = *slot;
  if (!c->cpu) {
    return 0;
  }
  c->used = offset + bytes;
  r->buffer = c->buffer;
  r->offset = offset;
  r->cpu = c->cpu + offset;
  return 1;
}

static void image_barrier(VkGpu *d, VkImage image, VkImageLayout before, VkImageLayout after)
{
  end_pass(d);
  VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = before == VK_IMAGE_LAYOUT_UNDEFINED ?
                        0 :
                        VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.oldLayout = before;
  b.newLayout = after;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  b.subresourceRange.levelCount = b.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(d->frame[d->cur].command,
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

static void texture_layout(VkGpu *d, BuiGpuTex *t, VkImageLayout layout)
{
  if (t->borrowed) {
    return; /* sampled read-only; the host supplies the declared layout and barriers */
  }
  if (t->layout != layout) {
    image_barrier(d, t->image, t->layout, layout);
    t->layout = layout;
  }
}

static int format_index(VkFormat format)
{
  for (int i = 0; i < FORMATS; i++) {
    if (target_formats[i] == format) {
      return i;
    }
  }
  return -1;
}

static int begin_pass(VkGpu *d, BuiGpuTex *target)
{
  if (!commands(d) || !target || !target->framebuffer) {
    return 0;
  }
  if (d->active != target) {
    end_pass(d);
    texture_layout(d, target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderPassBeginInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    info.renderPass = d->pass[format_index(target->format)];
    info.framebuffer = target->framebuffer;
    info.renderArea.extent.width = (uint32_t)target->w;
    info.renderArea.extent.height = (uint32_t)target->h;
    vkCmdBeginRenderPass(d->frame[d->cur].command, &info, VK_SUBPASS_CONTENTS_INLINE);
    d->active = target;
    /* Keep the HLSL top-left pixel coordinates without changing the shared shader source. */
    VkViewport vp = {0, (float)target->h, (float)target->w, -(float)target->h, 0, 1};
    vkCmdSetViewport(d->frame[d->cur].command, 0, 1, &vp);
  }
  return 1;
}

static int scissor(VkGpu *d, const int *clip, int w, int h)
{
  int x = clip && clip[0] > 0 ? clip[0] : 0;
  int y = clip && clip[1] > 0 ? clip[1] : 0;
  int right = clip && clip[2] < w ? clip[2] : w;
  int bottom = clip && clip[3] < h ? clip[3] : h;
  if (right <= x || bottom <= y) {
    return 0;
  }
  VkRect2D r = {{x, y}, {(uint32_t)(right - x), (uint32_t)(bottom - y)}};
  vkCmdSetScissor(d->frame[d->cur].command, 0, 1, &r);
  return 1;
}

static void texture_clear(VkGpu *d, BuiGpuTex *t, const float color[4])
{
  if (!commands(d)) {
    return;
  }
  /* Also orders successive clears when the image was already a transfer destination. */
  image_barrier(d, t->image, t->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  t->layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  VkClearColorValue clear;
  memcpy(clear.float32, color, sizeof(clear.float32));
  VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdClearColorImage(d->frame[d->cur].command, t->image, t->layout, &clear, 1, &range);
}

static void vulkan_tex_update(
    BuiGpu *g, BuiGpuTex *t, int x, int y, int w, int h, const void *data, int pitch)
{
  VkGpu *d = DEV(g);
  if (!t || !data || x < 0 || y < 0 || w <= 0 || h <= 0 || x > t->w - w || y > t->h - h ||
      (size_t)w > SIZE_MAX / (size_t)t->texel / (size_t)h || pitch < (size_t)w * t->texel)
  {
    bui_gpu_fail("Vulkan texture update bounds", 0);
    return;
  }
  Upload u;
  const size_t row = (size_t)w * t->texel;
  if (!upload(d, row * h, t->texel > 4 ? (size_t)t->texel : 4, &u)) {
    d->lost = 1;
    return;
  }
  for (int i = 0; i < h; i++) {
    memcpy(u.cpu + row * i, (const uint8_t *)data + (size_t)pitch * i, row);
  }
  end_pass(d);
  texture_layout(d, t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkBufferImageCopy copy = {0};
  copy.bufferOffset = u.offset;
  copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  copy.imageSubresource.layerCount = 1;
  copy.imageOffset.x = x;
  copy.imageOffset.y = y;
  copy.imageExtent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1};
  vkCmdCopyBufferToImage(d->frame[d->cur].command, u.buffer, t->image, t->layout, 1, &copy);
  /* The next upload or draw must see this write, including when it uses the same layout. */
  texture_layout(d, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

static BuiGpuTex *vulkan_tex_create(
    BuiGpu *g, BuiGpuFormat fmt, int w, int h, const void *data, int pitch, int flags)
{
  static const VkFormat formats[] = {VK_FORMAT_R8_UNORM,
                                     VK_FORMAT_R8G8_UNORM,
                                     VK_FORMAT_B8G8R8A8_UNORM,
                                     VK_FORMAT_R8G8B8A8_UNORM,
                                     VK_FORMAT_R16G16B16A16_SFLOAT,
                                     VK_FORMAT_R32G32B32A32_SFLOAT,
                                     VK_FORMAT_R32G32_UINT};
  static const int texels[] = {1, 2, 4, 4, 8, 16, 8};
  VkGpu *d = DEV(g);
  if ((unsigned)fmt >= sizeof(formats) / sizeof(*formats) || w <= 0 || h <= 0 ||
      (uint32_t)w > d->max_texture || (uint32_t)h > d->max_texture || !commands(d))
  {
    return NULL;
  }
  BuiGpuTex *t = (BuiGpuTex *)calloc(1, sizeof(*t));
  if (!t) {
    return NULL;
  }
  t->w = w;
  t->h = h;
  t->format = formats[fmt];
  t->texel = texels[fmt];
  VkImageCreateInfo image = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  image.imageType = VK_IMAGE_TYPE_2D;
  image.format = t->format;
  image.extent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1};
  image.mipLevels = image.arrayLayers = 1;
  image.samples = VK_SAMPLE_COUNT_1_BIT;
  image.tiling = VK_IMAGE_TILING_OPTIMAL;
  image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (flags & BUI_TEX_TARGET) {
    image.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  }
  if (failed(d, vkCreateImage(d->device, &image, NULL, &t->image), "Vulkan texture")) {
    goto fail;
  }
  VkMemoryRequirements need;
  vkGetImageMemoryRequirements(d->device, t->image, &need);
  VkMemoryAllocateInfo alloc = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize = need.size;
  alloc.memoryTypeIndex = memory_type(d, need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (alloc.memoryTypeIndex == UINT32_MAX) {
    alloc.memoryTypeIndex = memory_type(d, need.memoryTypeBits, 0);
  }
  if (alloc.memoryTypeIndex == UINT32_MAX ||
      failed(d, vkAllocateMemory(d->device, &alloc, NULL, &t->memory), "Vulkan texture memory") ||
      failed(d, vkBindImageMemory(d->device, t->image, t->memory, 0), "Vulkan texture binding"))
  {
    goto fail;
  }
  VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  view.image = t->image;
  view.viewType = VK_IMAGE_VIEW_TYPE_2D;
  view.format = t->format;
  view.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (failed(d, vkCreateImageView(d->device, &view, NULL, &t->view), "Vulkan texture view")) {
    goto fail;
  }
  if (flags & BUI_TEX_TARGET) {
    const int format = format_index(t->format);
    if (format < 0) {
      goto fail;
    }
    VkFramebufferCreateInfo fb = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fb.renderPass = d->pass[format];
    fb.attachmentCount = 1;
    fb.pAttachments = &t->view;
    fb.width = (uint32_t)w;
    fb.height = (uint32_t)h;
    fb.layers = 1;
    if (failed(
            d, vkCreateFramebuffer(d->device, &fb, NULL, &t->framebuffer), "Vulkan framebuffer"))
    {
      goto fail;
    }
    const float clear[4] = {0, 0, 0, 0};
    texture_clear(d, t, clear);
  }
  if (data) {
    vulkan_tex_update(g, t, 0, 0, w, h, data, pitch);
  }
  return t;
fail:
  texture_destroy(d, t);
  return NULL;
}

static void vulkan_tex_free(BuiGpu *g, BuiGpuTex *t)
{
  VkGpu *d = DEV(g);
  if ((d->borrowed && d->frame) || commands(d)) {
    /* This context's fence follows all earlier uses, including earlier frames on the queue. */
    t->next = d->frame[d->cur].dead;
    d->frame[d->cur].dead = t;
  }
  else {
    vkDeviceWaitIdle(d->device);
    texture_destroy(d, t);
  }
}

static VkShaderModule shader(VkGpu *d, const uint32_t *data, size_t bytes)
{
  VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  info.codeSize = bytes;
  info.pCode = data;
  VkShaderModule module = VK_NULL_HANDLE;
  failed(d, vkCreateShaderModule(d->device, &info, NULL, &module), "Vulkan shader module");
  return module;
}

static VkPipeline pipeline(VkGpu *d, int kind, int format, VkShaderModule vs, VkShaderModule ps)
{
  VkPipelineShaderStageCreateInfo stages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[0].module = vs;
  stages[1].module = ps;
  static const char *vs_names[] = {"vs_quad", "vs_tri", "vs_mesh", "bui_vs"};
  static const char *ps_names[] = {"ps_quad", "ps_tri", "ps_mesh", "bui_ps"};
  stages[0].pName = vs_names[kind];
  stages[1].pName = ps_names[kind];
  const uint32_t strides[] = {sizeof(BuiGpuInst), sizeof(BuiGpuTriV), sizeof(BuiMeshVertex), 0};
  VkVertexInputBindingDescription binding = {
      0,
      strides[kind],
      kind == BUI_BATCH_QUADS ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX};
  VkVertexInputAttributeDescription attrs[8] = {0};
  int n_attrs = kind == BUI_BATCH_QUADS ? 8 : kind == BUI_BATCH_FX ? 0 : 3;
  for (int i = 0; i < n_attrs; i++) {
    attrs[i].location = (uint32_t)i;
    attrs[i].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attrs[i].offset = (uint32_t)i * 16;
  }
  if (kind == BUI_BATCH_TRIS) {
    attrs[0].format = VK_FORMAT_R32G32_SFLOAT;
    attrs[1].offset = 8;
    attrs[2].offset = 24;
  }
  else if (kind == BUI_BATCH_MESH) {
    attrs[0].format = attrs[1].format = VK_FORMAT_R32G32_SFLOAT;
    attrs[1].offset = 8;
    attrs[2].format = VK_FORMAT_R8G8B8A8_UNORM;
    attrs[2].offset = 16;
  }
  VkPipelineVertexInputStateCreateInfo input = {
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  input.vertexBindingDescriptionCount = n_attrs ? 1 : 0;
  input.pVertexBindingDescriptions = &binding;
  input.vertexAttributeDescriptionCount = (uint32_t)n_attrs;
  input.pVertexAttributeDescriptions = attrs;
  VkPipelineInputAssemblyStateCreateInfo assembly = {
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  assembly.topology = kind == BUI_BATCH_QUADS || kind == BUI_BATCH_FX ?
                          VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP :
                          VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo viewport = {
      VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  viewport.viewportCount = viewport.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo raster = {
      VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  raster.polygonMode = VK_POLYGON_MODE_FILL;
  raster.cullMode = VK_CULL_MODE_NONE;
  raster.lineWidth = 1;
  VkPipelineMultisampleStateCreateInfo sample = {
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  sample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState blend = {0};
  blend.blendEnable = kind != BUI_BATCH_FX || format == 0;
  blend.srcColorBlendFactor = blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  blend.colorBlendOp = blend.alphaBlendOp = VK_BLEND_OP_ADD;
  blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo blending = {
      VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  blending.attachmentCount = 1;
  blending.pAttachments = &blend;
  const VkDynamicState dynamics[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic = {
      VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = 2;
  dynamic.pDynamicStates = dynamics;
  VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  info.stageCount = 2;
  info.pStages = stages;
  info.pVertexInputState = &input;
  info.pInputAssemblyState = &assembly;
  info.pViewportState = &viewport;
  info.pRasterizationState = &raster;
  info.pMultisampleState = &sample;
  info.pColorBlendState = &blending;
  info.pDynamicState = &dynamic;
  info.layout = d->layout;
  info.renderPass = d->pass[format];
  VkPipeline result = VK_NULL_HANDLE;
  failed(d,
         vkCreateGraphicsPipelines(d->device, VK_NULL_HANDLE, 1, &info, NULL, &result),
         "Vulkan graphics pipeline");
  return result;
}

/* Small pools grow with actual draws and are reused only after the frame's fence. */
static int descriptor_set(VkGpu *d, VkDescriptorSet *set)
{
  Frame *f = &d->frame[d->cur];
  Descriptors **slot = f->current_descriptors ? &f->current_descriptors : &f->descriptors;
  for (;;) {
    if (!*slot) {
      Descriptors *p = (Descriptors *)calloc(1, sizeof(*p));
      if (!p) {
        d->lost = 1;
        return 0;
      }
      const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 * SETS},
                                            {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, TEXTURES * SETS},
                                            {VK_DESCRIPTOR_TYPE_SAMPLER, SETS}};
      VkDescriptorPoolCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
      info.maxSets = SETS;
      info.poolSizeCount = 3;
      info.pPoolSizes = sizes;
      if (failed(d,
                 vkCreateDescriptorPool(d->device, &info, NULL, &p->pool),
                 "Vulkan descriptor pool"))
      {
        free(p);
        d->lost = 1;
        return 0;
      }
      *slot = p;
    }
    f->current_descriptors = *slot;
    if ((*slot)->used == SETS) {
      slot = &(*slot)->next;
      continue;
    }
    VkDescriptorSetAllocateInfo alloc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = (*slot)->pool;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &d->descriptors;
    const VkResult result = vkAllocateDescriptorSets(d->device, &alloc, set);
    if (result == VK_SUCCESS) {
      (*slot)->used++;
      return 1;
    }
    if (result != VK_ERROR_OUT_OF_POOL_MEMORY && result != VK_ERROR_FRAGMENTED_POOL) {
      failed(d, result, "Vulkan draw descriptors");
      d->lost = 1;
      return 0;
    }
    slot = &(*slot)->next;
  }
}

static int bind_descriptors(BuiGpu *g,
                            const Upload *frame,
                            const Upload *effect,
                            size_t effect_size,
                            BuiGpuTex *const textures[TEXTURES],
                            int nearest,
                            BuiGpuTex *target)
{
  VkGpu *d = DEV(g);
  VkDescriptorImageInfo images[TEXTURES + 1] = {0};
  for (int i = 0; i < TEXTURES; i++) {
    BuiGpuTex *t = textures[i] ? textures[i] : (i == 3 ? d->uint_zero : g->white);
    if (t == target || t->view == target->view) {
      return 0; /* Sampling the attachment being written is not a supported effect. */
    }
    texture_layout(d, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    images[i].imageView = t->view;
    images[i].imageLayout = t->layout;
  }
  if (!begin_pass(d, target)) {
    return 0;
  }
  images[TEXTURES].sampler = d->sampler[nearest != 0];
  VkDescriptorBufferInfo buffers[2] = {{frame->buffer, frame->offset, 16},
                                       {effect ? effect->buffer : frame->buffer,
                                        effect ? effect->offset : frame->offset,
                                        effect ? effect_size : 16}};
  VkDescriptorSet set;
  if (!descriptor_set(d, &set)) {
    return 0;
  }
  VkWriteDescriptorSet writes[TEXTURES + 3] = {0};
  for (int i = 0; i < TEXTURES + 3; i++) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = set;
    writes[i].dstBinding = (uint32_t)i;
    writes[i].descriptorCount = 1;
    if (i < 2) {
      writes[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      writes[i].pBufferInfo = &buffers[i];
    }
    else {
      writes[i].descriptorType = i == TEXTURES + 2 ? VK_DESCRIPTOR_TYPE_SAMPLER :
                                                     VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      writes[i].pImageInfo = &images[i - 2];
    }
  }
  vkUpdateDescriptorSets(d->device, TEXTURES + 3, writes, 0, NULL);
  vkCmdBindDescriptorSets(
      d->frame[d->cur].command, VK_PIPELINE_BIND_POINT_GRAPHICS, d->layout, 0, 1, &set, 0, NULL);
  return 1;
}

static VkShaderModule effect_stage(VkGpu *d,
                                   shaderc_compiler_t compiler,
                                   shaderc_compile_options_t options,
                                   const char *source,
                                   const char *name,
                                   const char *entry,
                                   shaderc_shader_kind kind,
                                   char *log,
                                   size_t log_n)
{
  shaderc_compilation_result_t result = shader_api.shaderc_compile_into_spv(
      compiler, source, strlen(source), kind, name, entry, options);
  if (!result) {
    snprintf(log, log_n, "the shader compiler could not allocate a result");
    return VK_NULL_HANDLE;
  }
  VkShaderModule module = VK_NULL_HANDLE;
  if (shader_api.shaderc_result_get_compilation_status(result) ==
      shaderc_compilation_status_success)
  {
    module = shader(d,
                    (const uint32_t *)shader_api.shaderc_result_get_bytes(result),
                    shader_api.shaderc_result_get_length(result));
    if (!module) {
      snprintf(log, log_n, "the device rejected the compiled shader");
    }
  }
  else {
    snprintf(log, log_n, "%s", shader_api.shaderc_result_get_error_message(result));
  }
  shader_api.shaderc_result_release(result);
  return module;
}

static BuiGpuProg *vulkan_fx_build(BuiGpu *g, const BuiEffectView *view, char *log, size_t log_n)
{
  VkGpu *d = DEV(g);
  static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
  InitOnceExecuteOnce(&once, shaderc_load, NULL, NULL);
  if (!shaderc_available) {
    snprintf(log,
             log_n,
             "shaderc_shared.dll is not available beside the application: the effect cannot run");
    return NULL;
  }
  BuiGpuProg *p = (BuiGpuProg *)calloc(1, sizeof(*p));
  char *source = bui_effect_assemble(BUI_FX_HLSL, view);
  shaderc_compiler_t compiler = shader_api.shaderc_compiler_initialize();
  shaderc_compile_options_t options = shader_api.shaderc_compile_options_initialize();
  if (!p || !source || !compiler || !options) {
    snprintf(log, log_n, "could not initialize the Vulkan shader compiler");
  }
  else {
    shader_api.shaderc_compile_options_set_source_language(options, shaderc_source_language_hlsl);
    shader_api.shaderc_compile_options_set_target_env(
        options, shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_1);
    shader_api.shaderc_compile_options_set_auto_map_locations(options, true);
    shader_api.shaderc_compile_options_set_binding_base(options, shaderc_uniform_kind_texture, 2);
    shader_api.shaderc_compile_options_set_binding_base(options, shaderc_uniform_kind_sampler, 18);
    p->ps = effect_stage(
        d, compiler, options, source, view->name, "bui_ps", shaderc_fragment_shader, log, log_n);
    if (p->ps) {
      p->vs = effect_stage(d,
                           compiler,
                           options,
                           bui_fx_hlsl_vs,
                           "effect_vs",
                           "bui_vs",
                           shaderc_vertex_shader,
                           log,
                           log_n);
    }
  }
  if (options) {
    shader_api.shaderc_compile_options_release(options);
  }
  if (compiler) {
    shader_api.shaderc_compiler_release(compiler);
  }
  free(source);
  if (p && p->vs && p->ps) {
    return p;
  }
  if (p) {
    program_destroy(d, p);
  }
  return NULL;
}

static void vulkan_fx_free(BuiGpu *g, BuiGpuProg *p)
{
  VkGpu *d = DEV(g);
  if ((d->borrowed && d->frame) || commands(d)) {
    p->next = d->frame[d->cur].dead_programs;
    d->frame[d->cur].dead_programs = p;
  }
  else {
    vkDeviceWaitIdle(d->device);
    program_destroy(d, p);
  }
}

static int vulkan_target(BuiGpu *g, int tw, int th)
{
  VkGpu *d = DEV(g);
  if (!d->target || d->target->w != tw || d->target->h != th) {
    BuiGpuTex *t = vulkan_tex_create(g, BUI_FMT_BGRA8, tw, th, NULL, 0, BUI_TEX_TARGET);
    if (!t) {
      return 0;
    }
    if (d->target) {
      end_pass(d);
      vulkan_tex_free(g, d->target);
    }
    d->target = t;
  }
  const float clear[4] = {0, 0, 0, g->alpha ? 0.0f : 1.0f};
  texture_clear(d, d->target, clear);
  return !d->lost;
}

static void draw_effect(BuiGpu *g, const BuiGpuFxCall *fc, const Upload *frame)
{
  VkGpu *d = DEV(g);
  const BuiGpuDevTex *dst = fc->dst ? bui_gpu_dtex(g, fc->dst) : NULL;
  BuiGpuTex *target = dst ? dst->tex : d->target;
  if (!target || !target->framebuffer || (fc->dst && !dst)) {
    return;
  }
  if (!fc->effect) {
    texture_clear(d, target, g->fxf + fc->floats);
    return;
  }
  const BuiGpuDevFx *f = bui_gpu_dfx(g, fc->effect);
  if (!f) {
    return;
  }
  const int format = format_index(target->format);
  if (!f->prog->pipeline[format]) {
    f->prog->pipeline[format] = pipeline(d, BUI_BATCH_FX, format, f->prog->vs, f->prog->ps);
    if (!f->prog->pipeline[format]) {
      d->lost = 1;
      return;
    }
  }
  BuiGpuFxConsts constants;
  const size_t size = bui_gpu_fx_consts(g, fc, f->n_floats, target->w, target->h, &constants);
  Upload cb;
  if (!upload(d, size, d->uniform_align, &cb)) {
    d->lost = 1;
    return;
  }
  memcpy(cb.cpu, constants.data, size);
  BuiGpuTex *textures[TEXTURES] = {0};
  for (int i = 0; i < f->n_inputs; i++) {
    textures[8 + i] = bui_gpu_dtex_tex(g, fc->inputs[i]);
  }
  if (bind_descriptors(g, frame, &cb, size, textures, 0, target) &&
      scissor(d, fc->clip, target->w, target->h))
  {
    vkCmdBindPipeline(
        d->frame[d->cur].command, VK_PIPELINE_BIND_POINT_GRAPHICS, f->prog->pipeline[format]);
    vkCmdDraw(d->frame[d->cur].command, 4, 1, 0, 0);
  }
}

static void vulkan_draw(BuiGpu *g)
{
  VkGpu *d = DEV(g);
  Upload vertex[3] = {0}, indices = {0}, cb;
  const size_t stride[] = {sizeof(BuiGpuInst), sizeof(BuiGpuTriV), sizeof(BuiMeshVertex)};
  for (int i = 0; i < 3; i++) {
    int n;
    const void *data = bui_gpu_batch_data(g, (BuiGpuBatchKind)i, &n);
    if (n && !upload(d, stride[i] * (size_t)n, 4, &vertex[i])) {
      d->lost = 1;
      return;
    }
    if (n) {
      memcpy(vertex[i].cpu, data, stride[i] * (size_t)n);
    }
  }
  if (g->n_mi) {
    const size_t bytes = sizeof(uint32_t) * (size_t)g->n_mi;
    if (!upload(d, bytes, 4, &indices)) {
      d->lost = 1;
      return;
    }
    memcpy(indices.cpu, g->mi, bytes);
  }
  if (!upload(d, 16, d->uniform_align, &cb)) {
    d->lost = 1;
    return;
  }
  const float constants[4] = {2.0f / d->target->w, 2.0f / d->target->h, 0, 0};
  memcpy(cb.cpu, constants, sizeof(constants));
  for (int i = 0; i < g->n_b && !d->lost; i++) {
    const BuiGpuBatch *b = &g->b[i];
    if (!b->count) {
      continue;
    }
    if (b->kind == BUI_BATCH_FX) {
      draw_effect(g, &g->fx[b->first], &cb);
      continue;
    }
    BuiGpuTex *textures[TEXTURES] = {0};
    textures[0] = g->mask.tex;
    textures[2] = g->curve_tex;
    textures[3] = g->band_tex;
    textures[1] = bui_gpu_batch_image(g, b, &textures[5]);
    if (b->kind == BUI_BATCH_MESH) {
      textures[4] = bui_gpu_dtex_tex(g, b->tex);
    }
    Upload mesh_cb = cb;
    if (b->kind == BUI_BATCH_MESH && textures[4]->linear) {
      float encoded[4] = {constants[0], constants[1], 1, 0};
      if (!upload(d, sizeof(encoded), d->uniform_align, &mesh_cb)) {
        d->lost = 1;
        return;
      }
      memcpy(mesh_cb.cpu, encoded, sizeof(encoded));
    }
    if (!bind_descriptors(g, &mesh_cb, NULL, 0, textures, b->nearest, d->target) ||
        !scissor(d, b->kind == BUI_BATCH_MESH ? b->clip : NULL, d->target->w, d->target->h))
    {
      continue;
    }
    VkCommandBuffer command = d->frame[d->cur].command;
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, d->pipeline[b->kind]);
    vkCmdBindVertexBuffers(command, 0, 1, &vertex[b->kind].buffer, &vertex[b->kind].offset);
    if (b->kind == BUI_BATCH_QUADS) {
      vkCmdDraw(command, 4, (uint32_t)b->count, 0, (uint32_t)b->first);
    }
    else if (b->kind == BUI_BATCH_MESH) {
      vkCmdBindIndexBuffer(command, indices.buffer, indices.offset, VK_INDEX_TYPE_UINT32);
      vkCmdDrawIndexed(command, (uint32_t)b->count, 1, (uint32_t)b->first, 0, 0);
    }
    else {
      vkCmdDraw(command, (uint32_t)b->count, 1, (uint32_t)b->first, 0);
    }
  }
}

static void vulkan_clear(BuiGpu *g, const RECT *rect)
{
  VkGpu *d = DEV(g);
  if (!begin_pass(d, d->target)) {
    return;
  }
  int x = rect->left > 0 ? rect->left : 0, y = rect->top > 0 ? rect->top : 0;
  int right = rect->right < d->target->w ? rect->right : d->target->w;
  int bottom = rect->bottom < d->target->h ? rect->bottom : d->target->h;
  if (right > x && bottom > y) {
    VkClearAttachment clear = {0};
    clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    VkClearRect r = {{{x, y}, {(uint32_t)(right - x), (uint32_t)(bottom - y)}}, 0, 1};
    vkCmdClearAttachments(d->frame[d->cur].command, 1, &clear, 1, &r);
  }
}

static void swap_destroy(VkGpu *d)
{
  for (uint32_t i = 0; i < d->n_back; i++) {
    if (d->finished) {
      vkDestroySemaphore(d->device, d->finished[i], NULL);
    }
  }
  free(d->finished);
  free(d->back);
  d->finished = NULL;
  d->back = NULL;
  d->n_back = 0;
  if (d->swap) {
    vkDestroySwapchainKHR(d->device, d->swap, NULL);
  }
  d->swap = VK_NULL_HANDLE;
}

static int vulkan_swap(BuiGpu *g, int cw, int ch)
{
  VkGpu *d = DEV(g);
  if (!d->surface || !submit(d, VK_NULL_HANDLE, VK_NULL_HANDLE, 1) ||
      failed(d, vkDeviceWaitIdle(d->device), "Vulkan swap wait"))
  {
    return 0;
  }
  VkSurfaceCapabilitiesKHR caps;
  if (failed(d,
             vkGetPhysicalDeviceSurfaceCapabilitiesKHR(d->physical, d->surface, &caps),
             "Vulkan surface capabilities") ||
      !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
  {
    return 0;
  }
  VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  if (g->alpha) {
    if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)) {
      return bui_gpu_fail("Vulkan surface does not support premultiplied alpha", 0);
    }
    alpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
  }
  else if (!(caps.supportedCompositeAlpha & alpha)) {
    alpha = (VkCompositeAlphaFlagBitsKHR)(caps.supportedCompositeAlpha &
                                          -(int)caps.supportedCompositeAlpha);
  }
  VkExtent2D extent = caps.currentExtent;
  if (extent.width == UINT32_MAX) {
    extent.width = (uint32_t)cw < caps.minImageExtent.width ? caps.minImageExtent.width :
                                                              (uint32_t)cw;
    extent.height = (uint32_t)ch < caps.minImageExtent.height ? caps.minImageExtent.height :
                                                                (uint32_t)ch;
    if (extent.width > caps.maxImageExtent.width) {
      extent.width = caps.maxImageExtent.width;
    }
    if (extent.height > caps.maxImageExtent.height) {
      extent.height = caps.maxImageExtent.height;
    }
  }
  if (!extent.width || !extent.height) {
    return 0;
  }
  uint32_t count = 0;
  if (failed(d,
             vkGetPhysicalDeviceSurfaceFormatsKHR(d->physical, d->surface, &count, NULL),
             "Vulkan surface formats") ||
      !count)
  {
    return 0;
  }
  VkSurfaceFormatKHR *formats = (VkSurfaceFormatKHR *)malloc(sizeof(*formats) * count);
  if (!formats) {
    return 0;
  }
  if (failed(d,
             vkGetPhysicalDeviceSurfaceFormatsKHR(d->physical, d->surface, &count, formats),
             "Vulkan surface formats"))
  {
    free(formats);
    return 0;
  }
  VkSurfaceFormatKHR format = formats[0];
  if (count == 1 && format.format == VK_FORMAT_UNDEFINED) {
    format.format = VK_FORMAT_B8G8R8A8_UNORM;
  }
  for (uint32_t i = 0; i < count; i++) {
    if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM) {
      format = formats[i];
      break;
    }
  }
  free(formats);
  /* Copying preserves the widget shader's encoded colors (an sRGB attachment would convert). */
  if (format.format != VK_FORMAT_B8G8R8A8_UNORM) {
    return bui_gpu_fail("Vulkan surface needs BGRA8 UNORM", 0);
  }
  count = 0;
  if (failed(d,
             vkGetPhysicalDeviceSurfacePresentModesKHR(d->physical, d->surface, &count, NULL),
             "Vulkan present modes") ||
      !count)
  {
    return 0;
  }
  VkPresentModeKHR *modes = (VkPresentModeKHR *)malloc(sizeof(*modes) * count);
  if (!modes) {
    return 0;
  }
  if (failed(d,
             vkGetPhysicalDeviceSurfacePresentModesKHR(d->physical, d->surface, &count, modes),
             "Vulkan present modes"))
  {
    free(modes);
    return 0;
  }
  /* The window host paces frames, as on Direct3D's Present1(0). Prefer replacing a queued
   * frame to adding FIFO backpressure; FIFO remains the guaranteed fallback. */
  VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
  for (uint32_t i = 0; i < count; i++) {
    if (modes[i] == VK_PRESENT_MODE_MAILBOX_KHR) {
      mode = modes[i];
      break;
    }
    if (modes[i] == VK_PRESENT_MODE_IMMEDIATE_KHR) {
      mode = modes[i];
    }
  }
  free(modes);
  VkSwapchainCreateInfoKHR info = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  info.surface = d->surface;
  info.minImageCount = caps.minImageCount + 1;
  if (mode == VK_PRESENT_MODE_MAILBOX_KHR && info.minImageCount < 3) {
    info.minImageCount = 3;
  }
  if (caps.maxImageCount && info.minImageCount > caps.maxImageCount) {
    info.minImageCount = caps.maxImageCount;
  }
  info.imageFormat = format.format;
  info.imageColorSpace = format.colorSpace;
  info.imageExtent = extent;
  info.imageArrayLayers = 1;
  info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  info.preTransform = caps.currentTransform;
  info.compositeAlpha = alpha;
  info.presentMode = mode;
  info.clipped = VK_TRUE;
  info.oldSwapchain = d->swap;
  VkSwapchainKHR swap;
  if (failed(d, vkCreateSwapchainKHR(d->device, &info, NULL, &swap), "Vulkan swap chain")) {
    return 0;
  }
  swap_destroy(d);
  d->swap = swap;
  d->extent = extent;
  d->swap_format = format.format;
  if (failed(d, vkGetSwapchainImagesKHR(d->device, swap, &d->n_back, NULL), "Vulkan swap images"))
  {
    goto fail;
  }
  d->back = (VkImage *)calloc(d->n_back, sizeof(*d->back));
  d->finished = (VkSemaphore *)calloc(d->n_back, sizeof(*d->finished));
  if (!d->back || !d->finished ||
      failed(
          d, vkGetSwapchainImagesKHR(d->device, swap, &d->n_back, d->back), "Vulkan swap images"))
  {
    goto fail;
  }
  VkSemaphoreCreateInfo semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (uint32_t i = 0; i < d->n_back; i++) {
    if (failed(d,
               vkCreateSemaphore(d->device, &semaphore, NULL, &d->finished[i]),
               "Vulkan present semaphore"))
    {
      goto fail;
    }
  }
  return 1;
fail:
  swap_destroy(d);
  return 0;
}

static int vulkan_present(
    BuiGpu *g, int whole, const RECT *copy, int n_copy, const RECT *dirty, int n_dirty)
{
  if (g->borrowed) {
    return BUI_PRESENT_LOST;
  }
  (void)whole;
  (void)copy;
  (void)n_copy;
  (void)dirty;
  (void)n_dirty;
  VkGpu *d = DEV(g);
  uint32_t image;
  RECT client;
  if (!GetClientRect(g->hwnd, &client)) {
    return BUI_PRESENT_LOST;
  }
  if (IsIconic(g->hwnd) || client.right <= 0 || client.bottom <= 0) {
    return submit(d, VK_NULL_HANDLE, VK_NULL_HANDLE, 0) ? BUI_PRESENT_OCCLUDED : BUI_PRESENT_LOST;
  }
  if (!commands(d) || !d->swap) {
    return BUI_PRESENT_LOST;
  }
  Frame *f = &d->frame[d->cur];
  VkResult result = vkAcquireNextImageKHR(
      d->device, d->swap, UINT64_MAX, f->acquired, VK_NULL_HANDLE, &image);
  if (result == VK_ERROR_OUT_OF_DATE_KHR) {
    if (!vulkan_swap(g, g->sw, g->sh) || !commands(d)) {
      return BUI_PRESENT_OCCLUDED;
    }
    f = &d->frame[d->cur];
    result = vkAcquireNextImageKHR(
        d->device, d->swap, UINT64_MAX, f->acquired, VK_NULL_HANDLE, &image);
  }
  if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
    failed(d, result, "Vulkan acquire");
    return BUI_PRESENT_LOST;
  }
  texture_layout(d, d->target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  image_barrier(
      d, d->back[image], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkClearColorValue clear = {{0, 0, 0, g->alpha ? 0.0f : 1.0f}};
  VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdClearColorImage(
      f->command, d->back[image], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);
  image_barrier(d,
                d->back[image],
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkImageCopy region = {0};
  region.srcSubresource = region.dstSubresource = (VkImageSubresourceLayers){
      VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  region.extent.width = (uint32_t)g->w < d->extent.width ? (uint32_t)g->w : d->extent.width;
  region.extent.height = (uint32_t)g->h < d->extent.height ? (uint32_t)g->h : d->extent.height;
  region.extent.depth = 1;
  vkCmdCopyImage(f->command,
                 d->target->image,
                 d->target->layout,
                 d->back[image],
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 1,
                 &region);
  image_barrier(
      d, d->back[image], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
  VkSemaphore finished = d->finished[image];
  if (!submit(d, f->acquired, finished, 0)) {
    return BUI_PRESENT_LOST;
  }
  VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
  present.waitSemaphoreCount = 1;
  present.pWaitSemaphores = &finished;
  present.swapchainCount = 1;
  present.pSwapchains = &d->swap;
  present.pImageIndices = &image;
  result = vkQueuePresentKHR(d->queue, &present);
  if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
    return vulkan_swap(g, g->sw, g->sh) ? BUI_PRESENT_OK : BUI_PRESENT_OCCLUDED;
  }
  return failed(d, result, "Vulkan present") ? BUI_PRESENT_LOST : BUI_PRESENT_OK;
}

static void vulkan_submit(BuiGpu *g)
{
  submit(DEV(g), VK_NULL_HANDLE, VK_NULL_HANDLE, 0);
}

static int vulkan_read(BuiGpu *g, uint32_t *dst, int w, int h)
{
  if (g->borrowed) {
    return 0;
  }
  VkGpu *d = DEV(g);
  Upload u;
  if (!dst || w <= 0 || h <= 0 || !d->target || w > d->target->w || h > d->target->h ||
      (size_t)w > SIZE_MAX / sizeof(uint32_t) / (size_t)h ||
      !upload(d, sizeof(uint32_t) * (size_t)w * h, 4, &u))
  {
    return 0;
  }
  end_pass(d);
  texture_layout(d, d->target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy copy = {0};
  copy.bufferOffset = u.offset;
  copy.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1};
  vkCmdCopyImageToBuffer(
      d->frame[d->cur].command, d->target->image, d->target->layout, u.buffer, 1, &copy);
  VkMemoryBarrier host = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d->frame[d->cur].command,
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_HOST_BIT,
                       0,
                       1,
                       &host,
                       0,
                       NULL,
                       0,
                       NULL);
  if (!submit(d, VK_NULL_HANDLE, VK_NULL_HANDLE, 1)) {
    return 0;
  }
  memcpy(dst, u.cpu, sizeof(uint32_t) * (size_t)w * h);
  return 1;
}

static int physical_device(BuiGpu *g)
{
  VkGpu *d = DEV(g);
  uint32_t n = 0;
  if (failed(d, vkEnumeratePhysicalDevices(d->instance, &n, NULL), "Vulkan physical devices") ||
      !n)
  {
    return 0;
  }
  VkPhysicalDevice *devices = (VkPhysicalDevice *)malloc(sizeof(*devices) * n);
  if (!devices) {
    return 0;
  }
  if (failed(d, vkEnumeratePhysicalDevices(d->instance, &n, devices), "Vulkan physical devices")) {
    free(devices);
    return 0;
  }
  int best = -1;
  for (uint32_t i = 0; i < n; i++) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(devices[i], &props);
    if (props.apiVersion < VK_API_VERSION_1_1 ||
        props.limits.maxPerStageDescriptorSampledImages < TEXTURES)
    {
      continue;
    }
    uint32_t count;
    vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &count, NULL);
    VkQueueFamilyProperties *families = (VkQueueFamilyProperties *)malloc(sizeof(*families) *
                                                                          count);
    if (!families) {
      continue;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &count, families);
    for (uint32_t j = 0; j < count; j++) {
      VkBool32 present = !d->surface;
      if (d->surface &&
          vkGetPhysicalDeviceSurfaceSupportKHR(devices[i], j, d->surface, &present) != VK_SUCCESS)
      {
        continue;
      }
      if (families[j].queueCount && (families[j].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
        int score = 1;
        if (BUI_gpu_adapter() == BUI_GPU_ADAPTER_HIGH_PERFORMANCE &&
            props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
        {
          score = 2;
        }
        if (score > best) {
          best = score;
          d->physical = devices[i];
          d->family = j;
          d->uniform_align = (size_t)props.limits.minUniformBufferOffsetAlignment;
          if (d->uniform_align < 16) {
            d->uniform_align = 16;
          }
          d->max_texture = props.limits.maxImageDimension2D;
          g->max_tex = (int)d->max_texture;
        }
        break;
      }
    }
    free(families);
  }
  free(devices);
  if (!d->physical) {
    return bui_gpu_fail("no Vulkan 1.1 graphics/present device", 0);
  }
  vkGetPhysicalDeviceMemoryProperties(d->physical, &d->memory);
  if (bui_gpu_debug()) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(d->physical, &props);
    fprintf(stderr, "bui gpu: Vulkan 1.1 on %s\n", props.deviceName);
  }
  return 1;
}

static int loader_ready(void)
{
  static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
  InitOnceExecuteOnce(&once, vulkan_load, NULL, NULL);
  if (!vulkan_available) {
    return bui_gpu_fail("Vulkan 1.1 loader is not available", 0);
  }
  return 1;
}

static int device_objects(BuiGpu *g)
{
  VkGpu *d = DEV(g);
  d->frame = (Frame *)calloc(d->frame_count, sizeof(*d->frame));
  if (!d->frame) {
    return 0;
  }
  VkDescriptorSetLayoutBinding bindings[TEXTURES + 3] = {0};
  for (uint32_t i = 0; i < TEXTURES + 3; i++) {
    bindings[i].binding = i;
    bindings[i].descriptorCount = 1;
    bindings[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[i].descriptorType = i < 2             ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
                                 i == TEXTURES + 2 ? VK_DESCRIPTOR_TYPE_SAMPLER :
                                                     VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  }
  VkDescriptorSetLayoutCreateInfo descriptors = {
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  descriptors.bindingCount = TEXTURES + 3;
  descriptors.pBindings = bindings;
  if (failed(d,
             vkCreateDescriptorSetLayout(d->device, &descriptors, NULL, &d->descriptors),
             "Vulkan descriptor layout"))
  {
    return 0;
  }
  VkPipelineLayoutCreateInfo layout = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout.setLayoutCount = 1;
  layout.pSetLayouts = &d->descriptors;
  if (failed(d,
             vkCreatePipelineLayout(d->device, &layout, NULL, &d->layout),
             "Vulkan pipeline layout"))
  {
    return 0;
  }
  for (int i = 0; i < FORMATS; i++) {
    VkAttachmentDescription attachment = {0};
    attachment.format = target_formats[i];
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.initialLayout = attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass = {0};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;
    VkSubpassDependency dependencies[2] = {0};
    dependencies[0].srcSubpass = dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].srcStageMask = dependencies[1].dstStageMask =
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    dependencies[0].dstStageMask = dependencies[1].srcStageMask =
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[0].srcAccessMask = dependencies[1].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT |
                                                                    VK_ACCESS_MEMORY_WRITE_BIT;
    dependencies[0].dstAccessMask = dependencies[1].srcAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo pass = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    pass.attachmentCount = 1;
    pass.pAttachments = &attachment;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = 2;
    pass.pDependencies = dependencies;
    if (failed(d, vkCreateRenderPass(d->device, &pass, NULL, &d->pass[i]), "Vulkan render pass")) {
      return 0;
    }
  }
  const struct {
    const uint32_t *vs, *ps;
    size_t vs_n, ps_n;
  } programs[] = {
      {bui_vk_vs_quad, bui_vk_ps_quad, sizeof(bui_vk_vs_quad), sizeof(bui_vk_ps_quad)},
      {bui_vk_vs_tri, bui_vk_ps_tri, sizeof(bui_vk_vs_tri), sizeof(bui_vk_ps_tri)},
      {bui_vk_vs_mesh, bui_vk_ps_mesh, sizeof(bui_vk_vs_mesh), sizeof(bui_vk_ps_mesh)}};
  for (int i = 0; i < 3; i++) {
    VkShaderModule vs = shader(d, programs[i].vs, programs[i].vs_n);
    VkShaderModule ps = shader(d, programs[i].ps, programs[i].ps_n);
    d->pipeline[i] = vs && ps ? pipeline(d, i, 0, vs, ps) : VK_NULL_HANDLE;
    vkDestroyShaderModule(d->device, vs, NULL);
    vkDestroyShaderModule(d->device, ps, NULL);
    if (!d->pipeline[i]) {
      return 0;
    }
  }
  for (int i = 0; i < 2; i++) {
    VkSamplerCreateInfo sampler = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = i ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.maxLod = VK_LOD_CLAMP_NONE;
    if (failed(d, vkCreateSampler(d->device, &sampler, NULL, &d->sampler[i]), "Vulkan sampler")) {
      return 0;
    }
  }
  for (uint32_t i = 0; i < d->frame_count; i++) {
    Frame *f = &d->frame[i];
    if (d->borrowed) {
      continue;
    }
    VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.queueFamilyIndex = d->family;
    pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    if (failed(d, vkCreateCommandPool(d->device, &pool, NULL, &f->pool), "Vulkan command pool")) {
      return 0;
    }
    VkCommandBufferAllocateInfo command = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    command.commandPool = f->pool;
    command.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    command.commandBufferCount = 1;
    VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkSemaphoreCreateInfo semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    if (failed(d,
               vkAllocateCommandBuffers(d->device, &command, &f->command),
               "Vulkan command buffer") ||
        failed(d, vkCreateFence(d->device, &fence, NULL, &f->fence), "Vulkan fence") ||
        failed(d,
               vkCreateSemaphore(d->device, &semaphore, NULL, &f->acquired),
               "Vulkan acquire semaphore"))
    {
      return 0;
    }
  }
  return 1;
}

int bui_gpu_vulkan_init_host(BuiGpu *g, const BuiVulkanContext *context)
{
  if (!context || !context->instance || !context->physical_device || !context->device ||
      !context->frame_count || context->frame_count > 64 || !loader_ready())
  {
    return 0;
  }
  VkPhysicalDeviceProperties props;
  vkGetPhysicalDeviceProperties(context->physical_device, &props);
  if (props.apiVersion < VK_API_VERSION_1_1 ||
      props.limits.maxPerStageDescriptorSampledImages < TEXTURES)
  {
    return 0;
  }
  uint32_t count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(context->physical_device, &count, NULL);
  if (context->queue_family >= count) {
    return 0;
  }
  VkQueueFamilyProperties *families = (VkQueueFamilyProperties *)malloc(sizeof(*families) * count);
  if (!families) {
    return 0;
  }
  vkGetPhysicalDeviceQueueFamilyProperties(context->physical_device, &count, families);
  const int graphics = (families[context->queue_family].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
  free(families);
  if (!graphics) {
    return 0;
  }
  VkGpu *d = (VkGpu *)calloc(1, sizeof(*d));
  if (!d) {
    return 0;
  }
  g->dev = d;
  d->borrowed = 1;
  d->instance = context->instance;
  d->physical = context->physical_device;
  d->device = context->device;
  d->family = context->queue_family;
  d->frame_count = context->frame_count;
  d->uniform_align = (size_t)props.limits.minUniformBufferOffsetAlignment;
  if (d->uniform_align < 16) {
    d->uniform_align = 16;
  }
  d->max_texture = props.limits.maxImageDimension2D;
  g->max_tex = (int)d->max_texture;
  vkGetPhysicalDeviceMemoryProperties(d->physical, &d->memory);
  return device_objects(g);
}

int bui_gpu_vulkan_begin_host(BuiGpu *g, VkCommandBuffer command, uint32_t slot)
{
  VkGpu *d = DEV(g);
  if (!d || !d->borrowed || d->lost || d->open || !command || slot >= d->frame_count) {
    return 0;
  }
  d->cur = (int)slot;
  Frame *f = &d->frame[slot];
  frame_collect(d, f); /* the host has waited for this slot */
  for (Chunk *c = f->chunks; c; c = c->next) {
    c->used = 0;
  }
  for (Descriptors *p = f->descriptors; p; p = p->next) {
    if (failed(d, vkResetDescriptorPool(d->device, p->pool, 0), "Vulkan host descriptors")) {
      return 0;
    }
    p->used = 0;
  }
  f->current_descriptors = f->descriptors;
  f->command = command;
  d->open = 1;
  if (!d->initialized) {
    const uint32_t zero[2] = {0, 0};
    d->uint_zero = vulkan_tex_create(
        g, BUI_FMT_RG32UI, 1, 1, zero, sizeof(zero), BUI_TEX_IMMUTABLE);
    if (!d->uint_zero || !bui_gpu_init_resources(g)) {
      d->lost = 1;
      return 0;
    }
    d->initialized = 1;
  }
  return 1;
}

int bui_gpu_vulkan_end_host(BuiGpu *g, BuiVulkanImage *image)
{
  VkGpu *d = DEV(g);
  if (!d || !d->borrowed || d->lost || !d->open || !d->target || !image) {
    return 0;
  }
  end_pass(d);
  texture_layout(d, d->target, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  image->image = d->target->image;
  image->view = d->target->view;
  image->sampler = d->sampler[0];
  image->layout = d->target->layout;
  image->width = (uint32_t)d->target->w;
  image->height = (uint32_t)d->target->h;
  g->n_dmg = g->dmg_full = 0;
  d->open = 0;
  return 1;
}

int bui_gpu_vulkan_is_output(const BuiGpu *g, VkImageView view)
{
  const VkGpu *d = (const VkGpu *)g->dev;
  return d && d->target && d->target->view == view;
}

BuiGpuTex *bui_gpu_vulkan_import(BuiGpu *g, const BuiTexView *view)
{
  if (!g->borrowed || view->external_owner != g || !view->external_view) {
    return NULL;
  }
  BuiGpuTex *t = (BuiGpuTex *)calloc(1, sizeof(*t));
  if (t) {
    t->borrowed = 1;
    t->view = (VkImageView)(uintptr_t)view->external_view;
    t->layout = (VkImageLayout)view->external_layout;
    t->w = view->w;
    t->h = view->h;
    t->linear = view->external_linear;
  }
  return t;
}

static int vulkan_init(BuiGpu *g)
{
  if (!loader_ready()) {
    return 0;
  }
  VkGpu *d = (VkGpu *)calloc(1, sizeof(*d));
  if (!d) {
    return 0;
  }
  g->dev = d;
  const char *extensions[3];
  uint32_t n_extensions = 0;
  if (g->hwnd) {
    extensions[n_extensions++] = VK_KHR_SURFACE_EXTENSION_NAME;
    extensions[n_extensions++] = VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
  }
  const char *validation = "VK_LAYER_KHRONOS_validation";
  int has_validation = 0;
  if (bui_gpu_debug() >= 2) {
    uint32_t count = 0;
    vkEnumerateInstanceLayerProperties(&count, NULL);
    VkLayerProperties *layers = (VkLayerProperties *)malloc(sizeof(*layers) * count);
    if (layers && vkEnumerateInstanceLayerProperties(&count, layers) == VK_SUCCESS) {
      for (uint32_t i = 0; i < count; i++) {
        has_validation |= strcmp(layers[i].layerName, validation) == 0;
      }
    }
    free(layers);
    if (!has_validation) {
      return bui_gpu_fail("Vulkan validation layer is not available (BUI_GPU_DEBUG=2)", 0);
    }
    extensions[n_extensions++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
  }
  VkDebugUtilsMessengerCreateInfoEXT debug = {
      VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
  debug.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
  debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                      VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                      VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
  debug.pfnUserCallback = validation_message;
  debug.pUserData = d;
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "BUI";
  app.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo instance = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  instance.pNext = has_validation ? &debug : NULL;
  instance.pApplicationInfo = &app;
  instance.enabledExtensionCount = n_extensions;
  instance.ppEnabledExtensionNames = extensions;
  instance.enabledLayerCount = (uint32_t)has_validation;
  instance.ppEnabledLayerNames = &validation;
  if (failed(d, vkCreateInstance(&instance, NULL, &d->instance), "Vulkan instance")) {
    return 0;
  }
  if (has_validation) {
    PFN_vkCreateDebugUtilsMessengerEXT create = (PFN_vkCreateDebugUtilsMessengerEXT)
        vkGetInstanceProcAddr(d->instance, "vkCreateDebugUtilsMessengerEXT");
    d->destroy_messenger = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
        d->instance, "vkDestroyDebugUtilsMessengerEXT");
    if (!create || !d->destroy_messenger ||
        failed(d, create(d->instance, &debug, NULL, &d->messenger), "Vulkan validation messenger"))
    {
      return 0;
    }
    fprintf(stderr, "bui gpu: Vulkan validation enabled\n");
  }
  if (g->hwnd) {
    VkWin32SurfaceCreateInfoKHR surface = {VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    surface.hinstance = GetModuleHandleW(NULL);
    surface.hwnd = g->hwnd;
    if (failed(d,
               vkCreateWin32SurfaceKHR(d->instance, &surface, NULL, &d->surface),
               "Vulkan Win32 surface"))
    {
      return 0;
    }
  }
  if (!physical_device(g)) {
    return 0;
  }
  const float priority = 1;
  VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  queue.queueFamilyIndex = d->family;
  queue.queueCount = 1;
  queue.pQueuePriorities = &priority;
  VkDeviceCreateInfo device = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  device.queueCreateInfoCount = 1;
  device.pQueueCreateInfos = &queue;
  const char *swap_extension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
  device.enabledExtensionCount = d->surface ? 1 : 0;
  device.ppEnabledExtensionNames = &swap_extension;
  if (failed(d, vkCreateDevice(d->physical, &device, NULL, &d->device), "Vulkan device")) {
    return 0;
  }
  vkGetDeviceQueue(d->device, d->family, 0, &d->queue);
  d->frame_count = FRAMES;
  if (!device_objects(g)) {
    return 0;
  }
  const uint32_t zero[2] = {0, 0};
  d->uint_zero = vulkan_tex_create(g, BUI_FMT_RG32UI, 1, 1, zero, sizeof(zero), BUI_TEX_IMMUTABLE);
  return d->uint_zero && submit(d, VK_NULL_HANDLE, VK_NULL_HANDLE, 1);
}

static void vulkan_exit(BuiGpu *g)
{
  VkGpu *d = DEV(g);
  if (!d) {
    return;
  }
  if (d->device) {
    if (!d->borrowed) {
      submit(d, VK_NULL_HANDLE, VK_NULL_HANDLE, 0);
      vkDeviceWaitIdle(d->device);
    }
    swap_destroy(d);
    texture_destroy(d, d->target);
    texture_destroy(d, d->uint_zero);
    for (uint32_t i = 0; d->frame && i < d->frame_count; i++) {
      Frame *f = &d->frame[i];
      frame_collect(d, f);
      while (f->chunks) {
        Chunk *c = f->chunks;
        f->chunks = c->next;
        if (c->cpu) {
          vkUnmapMemory(d->device, c->memory);
        }
        vkDestroyBuffer(d->device, c->buffer, NULL);
        vkFreeMemory(d->device, c->memory, NULL);
        free(c);
      }
      while (f->descriptors) {
        Descriptors *p = f->descriptors;
        f->descriptors = p->next;
        vkDestroyDescriptorPool(d->device, p->pool, NULL);
        free(p);
      }
      vkDestroySemaphore(d->device, f->acquired, NULL);
      vkDestroyFence(d->device, f->fence, NULL);
      vkDestroyCommandPool(d->device, f->pool, NULL);
    }
    for (int i = 0; i < 3; i++) {
      vkDestroyPipeline(d->device, d->pipeline[i], NULL);
    }
    for (int i = 0; i < 2; i++) {
      vkDestroySampler(d->device, d->sampler[i], NULL);
    }
    for (int i = 0; i < FORMATS; i++) {
      vkDestroyRenderPass(d->device, d->pass[i], NULL);
    }
    vkDestroyPipelineLayout(d->device, d->layout, NULL);
    vkDestroyDescriptorSetLayout(d->device, d->descriptors, NULL);
    if (!d->borrowed) {
      vkDestroyDevice(d->device, NULL);
    }
  }
  if (d->instance && !d->borrowed) {
    if (d->surface) {
      vkDestroySurfaceKHR(d->instance, d->surface, NULL);
    }
    if (d->messenger) {
      d->destroy_messenger(d->instance, d->messenger, NULL);
    }
    vkDestroyInstance(d->instance, NULL);
    if (d->messenger) {
      fprintf(stderr,
              "bui gpu: Vulkan validation: %ld warnings, %ld errors\n",
              d->validation_warnings,
              d->validation_errors);
    }
  }
  free(d->frame);
  free(d);
}

const BuiGpuOps bui_gpu_vulkan_ops = {BUI_GPU_API_VULKAN,
                                      vulkan_init,
                                      vulkan_exit,
                                      vulkan_tex_create,
                                      vulkan_tex_update,
                                      vulkan_tex_free,
                                      vulkan_fx_build,
                                      vulkan_fx_free,
                                      vulkan_target,
                                      vulkan_draw,
                                      vulkan_clear,
                                      vulkan_swap,
                                      vulkan_present,
                                      vulkan_submit,
                                      vulkan_read};

#endif /* _WIN32 && BUI_GPU && BUI_GPU_VULKAN */
