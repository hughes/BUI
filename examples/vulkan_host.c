/* Embed the native kit into host-owned Vulkan frames, with no window or engine.
 * Build: BUI_GPU_VULKAN=ON and BUI_BUILD_EXAMPLES=ON, target bui_vulkan_host.
 * Run: bui_vulkan_host [output-prefix] (default: vulkan-host).
 * Writes matching *-unorm.ppm and *-srgb.ppm after GPU composition and a resize.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "BUI_kit.h"
#define SIDE 512
#include "vulkan_composite.h"

static void draw_viewport(void *data, BKNode *node, BuiRaster *r, const int *rect)
{
  (void)node;
  const float x = (float)rect[0], y = (float)rect[1];
  const float w = (float)rect[2], h = (float)rect[3];
  const BuiMeshVertex vertices[] = {{x, y, 0, 0, 0xffffffff},
                                    {x + w, y, 1, 0, 0xffffffff},
                                    {x + w, y + h, 1, 1, 0xffffffff},
                                    {x, y + h, 0, 1, 0xffffffff}};
  const uint16_t indices[] = {0, 1, 2, 0, 2, 3};
  /* The 1x1 floating-point source needs sampled access, but no optional linear filtering. */
  BUI_raster_mesh(r, vertices, 4, indices, 6, BUI_MESH_NEAREST, *(int *)data, NULL, 0, 0);
}

static BKContext *make_ui(BKNode **root, BKNode **viewport, int *texture)
{
  *root = BK_node_new("column");
  if (!*root) {
    return NULL;
  }
  BK_set_num(*root, "padding", 12);
  const char *types[] = {"label", "slider", "custom"};
  for (int i = 0; i < 3; i++) {
    BKNode *node = BK_node_new(types[i]);
    if (!node) {
      return NULL;
    }
    BK_node_add(*root, node, -1);
    if (i == 0) {
      BK_set_str(node, "text", "BUI / host-owned Vulkan frame");
    } else if (i == 1) {
      BK_set_str(node, "label", "Exposure");
      BK_set_num(node, "min", 0);
      BK_set_num(node, "max", 1);
      BK_set_num(node, "value", 0.5);
    } else {
      *viewport = node;
      BKCustomClass custom = {0};
      custom.draw = draw_viewport;
      custom.natural_w = 300;
      custom.natural_h = 120;
      BK_set_num(node, "weight", 1);
      BK_custom_set(node, &custom, texture);
    }
  }
  return BK_context_new(*root);
}

static int save_ppm(const char *prefix, const char *name, const Slot *s)
{
  char path[1024];
  const int length = snprintf(path, sizeof(path), "%s-%s.ppm", prefix, name);
  if (length < 0 || (size_t)length >= sizeof(path)) {
    return 0;
  }
  FILE *file = fopen(path, "wb");
  if (!file) {
    return 0;
  }
  int ok = fprintf(file, "P6\n%d %d\n255\n", s->width, s->height) > 0;
  for (int i = 0; i < s->width * s->height && ok; i++) {
    const uint32_t pixel = s->pixels[i];
    const unsigned char rgb[] = {(unsigned char)(pixel >> 16), (unsigned char)(pixel >> 8),
                                 (unsigned char)pixel};
    ok = fwrite(rgb, 1, 3, file) == 3;
  }
  ok = fclose(file) == 0 && ok;
  if (ok) {
    printf("Wrote %s\n", path);
  }
  return ok;
}

int main(int argc, char **argv)
{
  Host host = {0};
  Composite composite = {0};
  BuiRaster *raster = NULL;
  BKNode *root = NULL;
  BKNode *viewport = NULL;
  BKContext *ui = NULL;
  int texture = 0;
  if (argc > 2) {
    fprintf(stderr, "Usage: %s [output-prefix]\n", argv[0]);
    return 1;
  }
  int ok = check("host device", host_create(&host));
  if (!ok) {
    host_free(&host);
    return 1;
  }
  raster = BUI_raster_create(400, 240);
  const BuiVulkanContext borrowed = {host.instance, host.physical, host.device, host.family, SLOTS};
  ok = check("attach", raster && BUI_raster_vulkan_attach(raster, &borrowed)) &&
       check("presentation targets", composite_create(&host, &composite));
  BuiVulkanTexture imported = {host.source_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 1, 1};
  if (ok) {
    texture = BUI_texture_vulkan_import(raster, &imported);
  }
  if (texture) {
    ui = make_ui(&root, &viewport, &texture);
  }
  ok = ok && check("kit and source import", ui && texture);
  for (int n = 0; n < 9 && ok; n++) {
    const int slot = n % SLOTS;
    Slot *s = &host.slots[slot];
    s->width = n < 3 ? 400 : 512;
    s->height = n < 3 ? 240 : 320;
    /* Resize/source replacement is infrequent. Waiting all slots makes old views safe to free.
     * A real host may retire them per fence instead; BUI never owns the imported source. */
    if (n == 3) {
      ok = vkDeviceWaitIdle(host.device) == VK_SUCCESS;
      host_source_free(&host, host.source, host.source_memory, host.source_view);
      host.source = VK_NULL_HANDLE;
      host.source_memory = VK_NULL_HANDLE;
      host.source_view = VK_NULL_HANDLE;
      host.source_layout = VK_IMAGE_LAYOUT_UNDEFINED;
      ok = ok && host_source_create(&host, &host.source, &host.source_memory, &host.source_view);
      imported.view = host.source_view;
    }
    ok = ok && vkWaitForFences(host.device, 1, &s->fence, VK_TRUE, UINT64_MAX) == VK_SUCCESS &&
         vkResetCommandBuffer(s->command, 0) == VK_SUCCESS;
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    ok = ok && vkBeginCommandBuffer(s->command, &begin) == VK_SUCCESS &&
         BUI_raster_vulkan_begin(raster, s->command, (uint32_t)slot);
    if (!ok) {
      break;
    }
    /* Stand-in for the host renderer: a linear float scene image, read by the custom viewport. */
    barrier(s->command, host.source, host.source_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkClearColorValue scene = {{0.25f, 0.5f, 0.75f, 1}};
    const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(s->command, host.source, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &scene, 1,
                         &range);
    host.source_layout = imported.layout;
    barrier(s->command, host.source, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, imported.layout);
    ok = BUI_texture_vulkan_update(texture, &imported);
    BK_render(ui, raster, s->width, s->height, 1);
    BuiVulkanImage output = {0};
    ok = BUI_raster_vulkan_end(raster, &output) && ok;
    if (ok) {
      composite_record(&host, &composite, slot, &output, s->width, s->height);
    }
    /* Every successful begin/end is submitted in this same queue's order. No BUI submission. */
    ok = vkEndCommandBuffer(s->command) == VK_SUCCESS && ok;
    ok = ok && vkResetFences(host.device, 1, &s->fence) == VK_SUCCESS;
    VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &s->command;
    ok = ok && vkQueueSubmit(host.queue, 1, &submit, s->fence) == VK_SUCCESS;
  }
  vkDeviceWaitIdle(host.device);
  if (ok) {
    const Slot *unorm = &host.slots[2], *srgb = &host.slots[1];
    int rect[4];
    BK_node_rect(viewport, rect);
    const int x = rect[0] + rect[2] / 2, y = rect[1] + rect[3] / 2;
    ok = check("viewport geometry", rect[2] > 0 && rect[3] > 0 && x >= 0 && y >= 0 &&
                                        x < unorm->width && y < unorm->height);
    if (ok) {
      const uint32_t pixel = unorm->pixels[y * unorm->width + x];
      const int expected[] = {137, 188, 225}; /* sRGB encoding of linear .25, .5, .75 */
      for (int channel = 0; channel < 3; channel++) {
        ok = ok && abs((int)((pixel >> (16 - channel * 8)) & 255) - expected[channel]) <= 2;
      }
      ok = check("linear imported viewport color", ok && (pixel >> 24) == 255);
    }
    /* Both attachments contain the same display bytes: the sRGB pass decoded exactly once. */
    for (int i = 0; i < unorm->width * unorm->height && ok; i++) {
      for (int shift = 0; shift <= 24; shift += 8) {
        ok = ok && abs((int)((unorm->pixels[i] >> shift) & 255) -
                       (int)((srgb->pixels[i] >> shift) & 255)) <= 2;
      }
    }
    ok = check("UNORM/sRGB composition agrees", ok);
    const char *prefix = argc > 1 ? argv[1] : "vulkan-host";
    ok = ok && save_ppm(prefix, "unorm", unorm) && save_ppm(prefix, "srgb", srgb);
  }
  /* Only after the host's final fence may either BUI or the compositor release GPU objects. */
  BK_context_free(ui);
  BK_node_free(root);
  BUI_texture_free(texture);
  BUI_raster_free(raster);
  composite_free(&host, &composite);
  host_free(&host);
  ok = check("no validation messages", host.validation_messages == 0) && ok;
  return ok ? 0 : 1;
}
