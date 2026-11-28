/* Borrowed Vulkan frames: three host-owned slots, sampled scene views, color encoding,
 * resize and release without a second device, implicit submission or CPU texture backing.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "../../examples/vulkan_host_support.h"

static int pixel_check(const char *what, uint32_t pixel, const int rgba[4], int tolerance)
{
  for (int channel = 0; channel < 4; channel++) {
    const int actual = (pixel >> (channel == 3 ? 24 : 16 - channel * 8)) & 255;
    if (abs(actual - rgba[channel]) > tolerance) {
      fprintf(stderr, "Vulkan host: %s pixel %08x, channel %d: expected %d, got %d\n", what,
              (unsigned)pixel, channel, rgba[channel], actual);
      return 0;
    }
  }
  return 1;
}

static int slot_check(Host *h, Slot *s)
{
  if (vkWaitForFences(h->device, 1, &s->fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
    return 0;
  }
  if (s->pending) {
    const uint32_t center = s->pixels[(s->height / 2) * s->width + s->width / 2];
    const int expected[2][4] = {{64, 128, 191, 255}, {137, 188, 225, 255}};
    if (!pixel_check("imported", center, expected[s->linear], 2)) {
      return 0;
    }
  }
  s->pending = 0;
  return 1;
}

static void mesh_rect(BuiRaster *r, int texture, float x, float y, float width, float height)
{
  const BuiMeshVertex vertices[4] = {{x, y, 0, 0, 0xFFFFFFFFu},
                                     {x + width, y, 1, 0, 0xFFFFFFFFu},
                                     {x + width, y + height, 1, 1, 0xFFFFFFFFu},
                                     {x, y + height, 0, 1, 0xFFFFFFFFu}};
  const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
  BUI_raster_mesh(r, vertices, 4, indices, 6, BUI_MESH_NEAREST, texture, NULL, 0, 0);
}

static int submit_image(Host *h, Slot *s, const BuiVulkanImage *image)
{
  barrier(s->command, image->image, image->layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy copy = {0};
  copy.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = (VkExtent3D){image->width, image->height, 1};
  vkCmdCopyImageToBuffer(s->command, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s->buffer,
                         1, &copy);
  barrier(s->command, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->layout);
  VkMemoryBarrier read = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  read.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(s->command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                       &read, 0, NULL, 0, NULL);
  if (!check("host still owns command recording", vkEndCommandBuffer(s->command) == VK_SUCCESS) ||
      vkResetFences(h->device, 1, &s->fence) != VK_SUCCESS)
  {
    return 0;
  }
  VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &s->command;
  return vkQueueSubmit(h->queue, 1, &submit, s->fence) == VK_SUCCESS;
}

static int begin_frame(Host *h, BuiRaster *r, uint32_t slot)
{
  Slot *s = &h->slots[slot];
  if (!slot_check(h, s) || vkResetCommandBuffer(s->command, 0) != VK_SUCCESS) {
    return 0;
  }
  VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  return vkBeginCommandBuffer(s->command, &begin) == VK_SUCCESS &&
         BUI_raster_vulkan_begin(r, s->command, slot);
}

static int render(Host *h, BuiRaster *r, BuiRaster *peer, int texture, int effect, int n)
{
  const uint32_t slot = (uint32_t)n % SLOTS;
  Slot *s = &h->slots[slot];
  if (!begin_frame(h, r, slot)) {
    return 0;
  }
  barrier(s->command, h->source, h->source_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  const VkClearColorValue source = {{0.25f, 0.5f, 0.75f, 1}};
  const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdClearColorImage(s->command, h->source, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &source, 1,
                       &range);
  h->source_layout =
      n % 3 == 0 ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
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
  mesh_rect(r, texture, 2, 3, (float)s->width - 4, (float)s->height - 6);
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
  /* Same logical device, different raster owner: reject before effect
   * compilation or drawing. */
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
  if (!submit_image(h, s, &image)) {
    return 0;
  }
  s->pending = 1;
  return 1;
}

/* Replacement must flush earlier meshes with the old view, and freeing an
 * import must not discard meshes still queued for end(). Later empty/partial
 * frames keep the same target. */
static int preserved_frames(Host *h, const BuiVulkanContext *context)
{
  enum { WIDTH = 32, HEIGHT = 24 };
  BuiRaster *r = BUI_raster_create(WIDTH, HEIGHT);
  VkImage sources[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  VkDeviceMemory memory[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  VkImageView views[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  int texture = 0, ok = r != NULL;
  if (ok) {
    BUI_raster_set_alpha(r, 1);
    ok = BUI_raster_vulkan_attach(r, context);
  }
  for (int i = 0; i < 2 && ok; i++) {
    ok = host_source_create(h, &sources[i], &memory[i], &views[i]);
  }
  Slot *s = &h->slots[0];
  if (ok) {
    ok = begin_frame(h, r, 0);
  }
  if (ok) {
    const VkClearColorValue colors[2] = {{{1.0f, 0.125f, 0.25f, 0.5f}},
                                         {{0.125f, 0.25f, 1.0f, 0.25f}}};
    const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    for (int i = 0; i < 2; i++) {
      barrier(s->command, sources[i], VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      vkCmdClearColorImage(s->command, sources[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colors[i],
                           1, &range);
      barrier(s->command, sources[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    BuiVulkanTexture imported = {views[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 1, 0};
    texture = BUI_texture_vulkan_import(r, &imported);
    ok = check("ordered import", texture > 0);
    if (ok) {
      BUI_raster_begin_frame(r, WIDTH, HEIGHT);
      mesh_rect(r, texture, 2, 3, 10, 8);
      imported.view = views[1];
      ok = check("replace import between draws", BUI_texture_vulkan_update(texture, &imported));
      mesh_rect(r, texture, 17, 3, 10, 8);
      BUI_texture_free(texture);
      ok = ok && check("free import before flushing", !BUI_texture_size(texture, NULL, NULL));
      texture = 0;
      BUI_raster_end_frame(r);
      BuiVulkanImage image;
      ok = ok && BUI_raster_vulkan_end(r, &image) && submit_image(h, s, &image) && slot_check(h, s);
    }
  }
  uint32_t original[WIDTH * HEIGHT];
  if (ok) {
    const int expected[3][4] = {{0, 0, 0, 0}, {128, 16, 32, 128}, {8, 16, 64, 64}};
    for (int y = 0; y < HEIGHT && ok; y++) {
      for (int x = 0; x < WIDTH && ok; x++) {
        const int rect = y >= 3 && y < 11 ? (x >= 2 && x < 12 ? 1 : x >= 17 && x < 27 ? 2 : 0) : 0;
        ok = pixel_check("ordered premultiplied import", s->pixels[y * WIDTH + x], expected[rect],
                         2);
      }
    }
    memcpy(original, s->pixels, sizeof(original));
  }
  for (uint32_t slot = 1; slot <= 2 && ok; slot++) {
    s = &h->slots[slot];
    ok = begin_frame(h, r, slot);
    if (!ok) {
      break;
    }
    BUI_raster_begin_frame(r, WIDTH, HEIGHT);
    if (slot == 2) {
      const float patch[4] = {0.25f, 0.75f, 0.5f, 0.5f};
      BUI_raster_set_clip(r, 4, 15, 6, 4);
      BUI_raster_fill_rect(r, 0, 0, WIDTH, HEIGHT, patch);
      BUI_raster_end_frame_region(r, 4, 15, 6, 4);
    }
    else {
      BUI_raster_end_frame(r); /* no draws: every premultiplied pixel must survive */
    }
    BuiVulkanImage image;
    ok = BUI_raster_vulkan_end(r, &image) && submit_image(h, s, &image) && slot_check(h, s);
    const int expected[4] = {32, 96, 64, 128};
    for (int y = 0; y < HEIGHT && ok; y++) {
      for (int x = 0; x < WIDTH && ok; x++) {
        const int offset = y * WIDTH + x;
        if (slot == 2 && x >= 4 && x < 10 && y >= 15 && y < 19) {
          ok = pixel_check("partial premultiplied patch", s->pixels[offset], expected, 2);
        }
        else {
          ok = check("preserved pixels outside drawing", s->pixels[offset] == original[offset]);
        }
      }
    }
  }
  if (ok) {
    /* Initialization uploads were never executed: the documented recovery is discard,
     * release and reattach, rather than resuming the raster's recorded layout state. */
    BUI_raster_gpu_release(r);
    ok = BUI_raster_vulkan_attach(r, context) && begin_frame(h, r, 0);
    if (ok) {
      BUI_raster_begin_frame(r, WIDTH, HEIGHT);
      BUI_raster_end_frame(r);
      BuiVulkanImage discarded;
      ok = BUI_raster_vulkan_end(r, &discarded) &&
           vkResetCommandBuffer(h->slots[0].command, 0) == VK_SUCCESS;
    }
    if (ok) {
      BUI_raster_gpu_release(r);
      ok = BUI_raster_vulkan_attach(r, context) && begin_frame(h, r, 1);
    }
    if (ok) {
      const float color[4] = {0.75f, 0.25f, 0.5f, 1};
      const int expected[4] = {191, 64, 128, 255};
      s = &h->slots[1];
      BUI_raster_begin_frame(r, WIDTH, HEIGHT);
      BUI_raster_fill_rect(r, 0, 0, WIDTH, HEIGHT, color);
      BUI_raster_end_frame(r);
      BuiVulkanImage image;
      ok = BUI_raster_vulkan_end(r, &image) && submit_image(h, s, &image) && slot_check(h, s) &&
           pixel_check("reattach after discarded uploads", s->pixels[0], expected, 2);
    }
  }
  /* On failure, discard any unsubmitted recording before releasing resources it
   * references. */
  vkDeviceWaitIdle(h->device);
  for (int i = 0; i < SLOTS; i++) {
    vkResetCommandBuffer(h->slots[i].command, 0);
  }
  BUI_texture_free(texture);
  BUI_raster_free(r);
  for (int i = 0; i < 2; i++) {
    host_source_free(h, sources[i], memory[i], views[i]);
  }
  return ok;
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
  ok =
      ok && check("second raster on same device", peer && BUI_raster_vulkan_attach(peer, &context));
  const int effect = BUI_effect_create("foreign_import",
                                       "vec4 effect(vec2 p) { return input_color(0, p); }", 1, 0);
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
  ok = ok && check("ordered imports and persistent alpha frames", preserved_frames(&h, &context));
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
    puts("Vulkan host: three slots, ordered imports, encoded/linear sampling, "
         "resize, ownership, "
         "empty/partial frames and premultiplied alpha passed");
  }
  return ok ? 0 : 1;
}
