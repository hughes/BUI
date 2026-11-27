/* Vulkan resource lifetime: frames survive texture updates, resize, native present and
 * release/reattach. The explicitly selected backend is required throughout; CPU fallback fails.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "GPU_raster.h"

#include <stdio.h>
#include <stdlib.h>

static int check(const char *what, int ok)
{
  if (!ok) {
    fprintf(stderr, "Vulkan lifecycle: %s failed\n", what);
  }
  return ok;
}

static int is_vulkan(const BuiRaster *r)
{
  return check("device remains Vulkan",
               BUI_raster_is_gpu(r) && BUI_raster_gpu_api(r) == BUI_GPU_API_VULKAN);
}

static int resize_window(HWND window, int width, int height)
{
  RECT rect = {0, 0, width, height};
  if (!AdjustWindowRect(&rect, WS_POPUP, FALSE) ||
      !SetWindowPos(window,
                    NULL,
                    0,
                    0,
                    rect.right - rect.left,
                    rect.bottom - rect.top,
                    SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE))
  {
    return check("native resize", 0);
  }
  RECT client;
  return check("native client size",
               GetClientRect(window, &client) && client.right == width && client.bottom == height);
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

static void frame(BuiRaster *r, int width, int height, int texture)
{
  const float bg[4] = {0.1f, 0.2f, 0.3f, 1};
  BUI_raster_begin_frame(r, width, height);
  BUI_raster_fill_rect(r, 0, 0, (float)width, (float)height, bg);
  mesh_rect(r, texture, 3, 4, (float)width - 6, (float)height - 8);
  BUI_raster_end_frame(r);
}

static int same_frame(const BuiRaster *cpu, const BuiRaster *gpu, int width, int height)
{
  const uint32_t *a = BUI_raster_pixels(cpu), *b = BUI_raster_pixels(gpu);
  if (!check("frame readback", a && b) || !is_vulkan(gpu)) {
    return 0;
  }
  for (int i = 0; i < width * height; i++) {
    for (int shift = 0; shift < 24; shift += 8) {
      if (abs((int)((a[i] >> shift) & 255) - (int)((b[i] >> shift) & 255)) > 3) {
        fprintf(stderr,
                "Vulkan lifecycle: pixel (%d, %d) differs: CPU %08x, GPU %08x\n",
                i % width,
                i / width,
                (unsigned)a[i],
                (unsigned)b[i]);
        return 0;
      }
    }
  }
  return 1;
}

static int frames(BuiRaster *cpu, BuiRaster *gpu, HWND window, int cycle)
{
  static const int sizes[][2] = {{32, 24}, {74, 52}, {20, 38}, {32, 24}};
  uint8_t rgba[3 * 2 * 4];
  for (int i = 0; i < 6; i++) {
    rgba[i * 4] = (uint8_t)(30 + i * 35);
    rgba[i * 4 + 1] = (uint8_t)(210 - i * 25);
    rgba[i * 4 + 2] = (uint8_t)(40 + cycle * 50);
    rgba[i * 4 + 3] = 255;
  }
  int texture = BUI_texture_create(2, 2, rgba, 0);
  int ok = check("texture creation", texture > 0);
  for (int n = 0; n < 4 && ok; n++) {
    const int width = sizes[n][0], height = sizes[n][1];
    if (n == 2) {
      BUI_texture_free(texture);
      texture = BUI_texture_create(3, 2, rgba, 0);
      ok &= check("replacement texture", texture > 0);
    }
    if (n & 1) {
      const uint8_t patch[4] = {240, (uint8_t)(20 + cycle * 50), 180, 255};
      ok &= check("update after GPU upload", BUI_texture_update(texture, 1, 0, 1, 1, patch, 0));
    }
    if (window) {
      ok &= resize_window(window, width, height);
    }
    if (!ok) {
      break;
    }
    frame(cpu, width, height, texture);
    frame(gpu, width, height, texture);
    ok &= check("raster resize",
                BUI_raster_width(gpu) == width && BUI_raster_height(gpu) == height);
    if (window) {
      ok &= check("native present", BUI_raster_present_native(gpu, window, n == 0));
      ok &= is_vulkan(gpu);
    }
    ok &= same_frame(cpu, gpu, width, height);
  }
  BUI_texture_free(texture);
  return ok;
}

/* Earlier meshes keep their sampled values when a later mesh updates or frees their texture.
 * Partial frames then preserve every pixel outside the redrawn region, across submissions. */
static int ordered_frames(BuiRaster *cpu, BuiRaster *gpu, HWND window)
{
  BuiRaster *rasters[2] = {cpu, gpu};
  const uint8_t colors[3][4] = {{240, 30, 50, 255}, {30, 220, 60, 255}, {40, 60, 230, 255}};
  const float bg[4] = {0.1f, 0.2f, 0.3f, 1};
  int texture = BUI_texture_create(1, 1, colors[0], 0);
  int ok = check("ordered texture creation", texture > 0);
  for (int k = 0; k < 2; k++) {
    BUI_raster_begin_frame(rasters[k], 32, 24);
    BUI_raster_fill_rect(rasters[k], 0, 0, 32, 24, bg);
    mesh_rect(rasters[k], texture, 2, 2, 8, 8);
  }
  ok &= check("update between draws", BUI_texture_update(texture, 0, 0, 1, 1, colors[1], 0));
  for (int k = 0; k < 2; k++) {
    mesh_rect(rasters[k], texture, 12, 2, 8, 8);
  }
  BUI_texture_free(texture);
  texture = BUI_texture_create(1, 1, colors[2], 0);
  ok &= check("replacement between draws", texture > 0);
  for (int k = 0; k < 2; k++) {
    mesh_rect(rasters[k], texture, 22, 2, 8, 8);
    BUI_raster_end_frame(rasters[k]);
  }
  BUI_texture_free(texture);
  ok &= check("ordered native/offscreen present", BUI_raster_present_native(gpu, window, 1));
  ok &= is_vulkan(gpu);
  ok &= same_frame(cpu, gpu, 32, 24);
  for (int n = 0; n < 6 && ok; n++) {
    const int x = 2 + n * 4, y = 14;
    const float patch[4] = {(float)n / 6, 0.8f, 0.6f, 1};
    for (int k = 0; k < 2; k++) {
      BUI_raster_begin_frame(rasters[k], 32, 24);
      BUI_raster_set_clip(rasters[k], x, y, 3, 5);
      BUI_raster_fill_rect(rasters[k], 0, 0, 32, 24, patch);
      BUI_raster_end_frame_region(rasters[k], x, y, 3, 5);
    }
    /* No readback between these frames: GPU work may remain in flight at the next draw. */
    ok &= check("partial native/offscreen present", BUI_raster_present_native(gpu, window, 0));
    ok &= is_vulkan(gpu);
  }
  ok &= same_frame(cpu, gpu, 32, 24);
  return ok;
}

/* Alternating mesh and quad draws cannot coalesce: one frame needs more than 4096 descriptor
 * sets without a readback or present splitting its command recording. */
static int many_batches(BuiRaster *cpu, BuiRaster *gpu, HWND window)
{
  BuiRaster *rasters[2] = {cpu, gpu};
  const uint8_t rgba[4] = {230, 40, 70, 255};
  const float bg[4] = {0.1f, 0.2f, 0.3f, 1};
  const int texture = BUI_texture_create(1, 1, rgba, 0);
  int ok = check("many-batch texture creation", texture > 0);
  if (window) {
    ok &= resize_window(window, 64, 64);
  }
  if (ok) {
    for (int k = 0; k < 2; k++) {
      BUI_raster_begin_frame(rasters[k], 64, 64);
      BUI_raster_fill_rect(rasters[k], 0, 0, 64, 64, bg);
      for (int n = 0; n < 4100; n++) {
        const float x = (float)(n % 32 * 2), y = (float)(n / 32 % 32 * 2);
        const float color[4] = {(float)(n / 1024) / 5, 0.4f, 0.9f, 1};
        mesh_rect(rasters[k], texture, x, y, 2, 2);
        BUI_raster_fill_rect(rasters[k], x, y, 1, 1, color);
      }
      BUI_raster_end_frame(rasters[k]);
    }
    ok &= check("many-batch native/offscreen present", BUI_raster_present_native(gpu, window, 1));
    ok &= is_vulkan(gpu);
    ok &= same_frame(cpu, gpu, 64, 64);
  }
  BUI_texture_free(texture);
  if (window) {
    ok &= resize_window(window, 32, 24);
  }
  return ok;
}

static int lifecycle(HWND window)
{
  BuiRaster *cpu = BUI_raster_create(32, 24), *gpu = BUI_raster_create(32, 24);
  if (!check("raster creation", cpu && gpu)) {
    BUI_raster_free(cpu);
    BUI_raster_free(gpu);
    return 0;
  }
  int ok = check("asynchronous device start", BUI_raster_gpu_attach(gpu, window, 0));
  BUI_raster_gpu_release(gpu); /* joins device creation before the host may destroy its window */
  ok &= check("pending device released", !BUI_raster_gpu_pending(gpu) && !BUI_raster_is_gpu(gpu));
  for (int cycle = 0; cycle < 3 && ok; cycle++) {
    ok &= check("device attach", BUI_raster_gpu_attach(gpu, window, 1));
    ok &= is_vulkan(gpu);
    if (ok) {
      ok &= frames(cpu, gpu, window, cycle);
      if (cycle == 0) {
        ok &= many_batches(cpu, gpu, window);
      }
      ok &= ordered_frames(cpu, gpu, window);
    }
    if (ok) {
      /* Release with a submitted frame still outstanding, without a synchronizing readback. */
      frame(gpu, 32, 24, 0);
      ok &= check("last native/offscreen present", BUI_raster_present_native(gpu, window, 1));
      ok &= is_vulkan(gpu);
    }
    BUI_raster_gpu_release(gpu);
    ok &= check("device released", !BUI_raster_gpu_pending(gpu) && !BUI_raster_is_gpu(gpu));
    if (ok) {
      /* The same raster remains usable on the CPU between devices. */
      frame(cpu, 32, 24, 0);
      frame(gpu, 32, 24, 0);
      const uint32_t *a = BUI_raster_pixels(cpu), *b = BUI_raster_pixels(gpu);
      ok &= check("software frame after release",
                  a && b && a[0] == b[0] && a[16 * 32 + 16] == b[16 * 32 + 16]);
    }
  }
  BUI_raster_free(gpu);
  BUI_raster_free(cpu);
  printf(
      "Vulkan lifecycle (%s): %s\n", window ? "native window" : "offscreen", ok ? "ok" : "FAILED");
  return ok;
}

int main(void)
{
  BUI_gpu_set_api(BUI_GPU_API_VULKAN);
  if (!check("Vulkan selected", BUI_gpu_api() == BUI_GPU_API_VULKAN)) {
    return 1;
  }
  int ok = lifecycle(NULL);
  /* Owned, hidden native window: exercise swapchain lifetime without disturbing other windows. */
  HWND window = CreateWindowExA(0,
                                "STATIC",
                                "BUI Vulkan lifecycle",
                                WS_POPUP,
                                0,
                                0,
                                160,
                                120,
                                NULL,
                                NULL,
                                GetModuleHandleA(NULL),
                                NULL);
  if (check("native window creation", window != NULL)) {
    ok &= lifecycle(window);
    ok &= check("native window destruction", DestroyWindow(window));
  }
  else {
    ok = 0;
  }
  return ok ? 0 : 1;
}
