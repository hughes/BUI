/* Themes: BK_set_theme switches between Blender's Dark and Light presets,
 * every context redraws, and switching back to dark gives the same pixels.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "BUI_kit.h"
#include "GPU_raster.h"

static int g_fail = 0;
static int g_requests = 0;
#define CHECK(c) \
  do { \
    if (!(c)) { \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
      g_fail = 1; \
    } \
  } while (0)

static void on_request(void *data)
{
  (void)data;
  g_requests++;
}

static int near(const float c[4], float r, float g, float b, float a)
{
  return fabsf(c[0] - r) < 1e-3f && fabsf(c[1] - g) < 1e-3f && fabsf(c[2] - b) < 1e-3f &&
         fabsf(c[3] - a) < 1e-3f;
}

static uint32_t *render(BKContext *ctx, BuiRaster *r, int w, int h)
{
  BK_render(ctx, r, w, h, 1);
  uint32_t *copy = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)(w * h));
  memcpy(copy, BUI_raster_pixels(r), sizeof(uint32_t) * (size_t)(w * h));
  return copy;
}

/* Native menu arrows keep a readable right gutter at each UI scale. Give text
 * and arrows different colors so this checks their drawn pixels, not internals. */
typedef struct InkBounds {
  int count, xmin, xmax;
} InkBounds;

static InkBounds ink_bounds(const uint32_t *pixels, int width, const int rect[4], int channel)
{
  InkBounds ink = {0, rect[0] + rect[2], rect[0] - 1};
  for (int y = rect[1]; y < rect[1] + rect[3]; y++) {
    for (int x = rect[0]; x < rect[0] + rect[2]; x++) {
      const uint32_t pixel = pixels[y * width + x];
      const int red = (pixel >> 16) & 255, green = (pixel >> 8) & 255, blue = pixel & 255;
      const int selected = channel == 0 ? red : green;
      const int other = channel == 0 ? green : red;
      if (selected > 80 && selected > other + 40 && selected > blue + 40) {
        ink.count++;
        ink.xmin = x < ink.xmin ? x : ink.xmin;
        ink.xmax = x > ink.xmax ? x : ink.xmax;
      }
    }
  }
  return ink;
}

static void check_menu_spacing(float scale)
{
  BK_set_scale(scale);
  const int unit = BK_unit(), width = 36 * unit, height = 16 * unit;
  const float arrow[4] = {1, 0, 0, 1}, text[4] = {0, 1, 0, 1};
  CHECK(BK_theme_set_color("menu.fill", arrow));
  CHECK(BK_theme_set_color("menu.text", text));
  CHECK(BK_theme_set_color("text", text)); /* monochrome icons */
  BKNode *frame = BK_node_new("frame");
  BKNode *nodes[7];
  int natural[7][2];
  const char *items[] = {"Viewport Camera"}, *icons[] = {"ADD"};
  for (int i = 0; i < 7; i++) {
    nodes[i] = BK_node_new(i == 3 ? "popover" : "dropdown");
    CHECK(nodes[i]);
    if (i == 3) {
      BK_set_str(nodes[i], "text", items[0]);
    }
    else {
      BK_set_strs(nodes[i], "items", items, 1);
      BK_set_num(nodes[i], "value", 0);
    }
    if (i == 1 || i == 4 || i == 6) {
      BK_set_str(nodes[i], "label", "Mode");
    }
    if (i == 2) {
      BK_set_num(nodes[i], "icon_only", 1);
      BK_set_strs(nodes[i], "icons", icons, 1);
    }
    CHECK(BK_node_add(frame, nodes[i], -1));
    BK_node_natural(nodes[i], natural[i]);
    BK_geom_set_manager(nodes[i], BK_GEOM_PLACE);
    BK_geom_set(nodes[i], "x", unit);
    BK_geom_set(nodes[i], "y", unit + i * 2 * unit);
    BK_geom_set(nodes[i], "width", i == 4 ? 4 * unit : natural[i][0] + (i >= 5 ? 5 * unit : 0));
    BK_geom_set(nodes[i], "height", natural[i][1]);
  }
  CHECK(natural[1][0] > natural[0][0]); /* The optional label contributes to natural width. */
  BKContext *ctx = BK_context_new(frame);
  BuiRaster *raster = BUI_raster_create(width, height);
  CHECK(ctx && raster);
  BK_render(ctx, raster, width, height, 1);
  const uint32_t *pixels = BUI_raster_pixels(raster);
  InkBounds text_ink[7];
  for (int i = 0; i < 7; i++) {
    int rect[4];
    BK_node_rect(nodes[i], rect);
    CHECK(rect[2] > 0 && rect[3] == unit);
    const InkBounds arrow_ink = ink_bounds(pixels, width, rect, 0);
    text_ink[i] = ink_bounds(pixels, width, rect, 1);
    CHECK(arrow_ink.count > 0 && text_ink[i].count > 0);
    const int gutter = rect[0] + rect[2] - 1 - arrow_ink.xmax;
    /* At 20px and 40px widget heights there is a visibly balanced gutter,
     * with rounding allowed, and the text/icon never touches the arrow. */
    CHECK(gutter >= (int)ceilf(0.28f * unit));
    CHECK(gutter <= (int)ceilf(0.42f * unit));
    CHECK(arrow_ink.xmin - text_ink[i].xmax >= (int)ceilf(0.08f * unit));
  }
  /* Natural-sized controls preserve all the text a wider control draws. */
  CHECK(text_ink[0].count == text_ink[5].count);
  CHECK(text_ink[1].count == text_ink[6].count);
  printf("native menu spacing: scale %.0f, unit %d, natural widths %d/%d/%d\n",
         scale, unit, natural[0][0], natural[1][0], natural[2][0]);
  BK_context_free(ctx);
  BK_node_free(frame);
  BUI_raster_free(raster);
}

int main(void)
{
  const int W = 240, H = 160;
  float c[4];

  /* the default is Blender's dark theme */
  CHECK(strcmp(BK_theme_name(), "dark") == 0);
  CHECK(BK_theme_color("region_bg", c) && near(c, 48 / 255.0f, 48 / 255.0f, 48 / 255.0f, 1));
  CHECK(BK_theme_color("regular.inner", c) && near(c, 84 / 255.0f, 84 / 255.0f, 84 / 255.0f, 1));
  CHECK(BK_theme_color("text", c) && near(c, 230 / 255.0f, 230 / 255.0f, 230 / 255.0f, 1));
  CHECK(!BK_theme_color("nope", c));
  CHECK(!BK_theme_color("regular.nope", c));
  CHECK(!BK_theme_color("nope.inner", c));

  BKNode *col = BK_node_new("column");
  const char *types[] = {"button", "number", "checkbox", "text", "slider", "dropdown"};
  for (int i = 0; i < 6; i++) {
    BKNode *n = BK_node_new(types[i]);
    BK_set_str(n, "text", "Widget");
    BK_node_add(col, n, -1);
  }
  BKContext *ctx = BK_context_new(col);
  BKHost host = {0};
  host.request = on_request;
  BK_context_set_host(ctx, &host);
  BuiRaster *r = BUI_raster_create(W, H);

  uint32_t *dark = render(ctx, r, W, H);
  CHECK((dark[(H - 2) * W + W / 2] & 0xffffffu) == 0x303030u); /* region background */
  CHECK(BK_render(ctx, r, W, H, 0) == 0);                      /* nothing to redraw */

  /* light: Blender_Light.xml */
  CHECK(BK_set_theme("light") == 1);
  CHECK(strcmp(BK_theme_name(), "light") == 0);
  CHECK(g_requests >= 1); /* the host was asked to redraw */
  CHECK(BK_theme_color("region_bg", c) && near(c, 179 / 255.0f, 179 / 255.0f, 179 / 255.0f, 1));
  CHECK(BK_theme_color("regular.inner", c) && near(c, 219 / 255.0f, 219 / 255.0f, 219 / 255.0f, 1));
  CHECK(BK_theme_color("text", c) && near(c, 0, 0, 0, 1));
  CHECK(BK_render(ctx, r, W, H, 0) != 0); /* the theme change damaged the frame */
  uint32_t *light = render(ctx, r, W, H);
  CHECK((light[(H - 2) * W + W / 2] & 0xffffffu) == 0xb3b3b3u);
  int differ = 0;
  for (int i = 0; i < W * H; i++) {
    differ += dark[i] != light[i];
  }
  CHECK(differ > W * H / 2);

  /* unknown names keep the theme; Blender's preset names and any case work */
  CHECK(BK_set_theme("solarized") == 0);
  CHECK(strcmp(BK_theme_name(), "light") == 0);
  CHECK(BK_set_theme("Blender Dark") == 1);
  CHECK(strcmp(BK_theme_name(), "dark") == 0);
  CHECK(BK_set_theme("LIGHT") == 1 && BK_set_theme(NULL) == 1); /* NULL: dark */
  CHECK(strcmp(BK_theme_name(), "dark") == 0);

  /* back to dark: pixel-identical to the first frame */
  uint32_t *dark2 = render(ctx, r, W, H);
  CHECK(memcmp(dark, dark2, sizeof(uint32_t) * (size_t)(W * H)) == 0);

  free(dark);
  free(light);
  free(dark2);
  BUI_raster_free(r);
  BK_context_free(ctx);
  BK_node_free(col);
  const int shadow = BK_text_shadow();
  BK_set_text_shadow(0);
  check_menu_spacing(1.0f);
  check_menu_spacing(2.0f);
  BK_set_scale(1.0f);
  BK_set_text_shadow(shadow);
  BK_set_theme("dark");
  if (!g_fail) {
    printf("theme tests passed\n");
  }
  return g_fail;
}
