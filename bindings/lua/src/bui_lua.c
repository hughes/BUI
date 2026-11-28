/* BUI Lua binding: module entry point and constant registration.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <ctype.h>

#include "bui_internal.h"

/* Numeric property keys (for node:get() dispatch) */
static const char *g_numeric_keys[] = {
  "value", "min", "max", "step", "precision", "padding", "margin",
  "width", "height", "reqwidth", "reqheight", "fill", "expand",
  "padx0", "padx1", "pady0", "pady1", "ipadx", "ipady",
  "row", "column", "rowspan", "columnspan", "sticky",
  "relx", "rely", "relwidth", "relheight",
  "anchor", "scale", "factor", "progress", "value_min", "value_max",
  "mode", "multiple", "hidden", "sort", "state", "count", "filter", "execute",
  "dialog_width", "dialog_height",
  "icon", "checked", "enabled", "selected", "open", "invert",
  "rows", "cols", "wrap", "readonly", "password",
  "x", "y", "w", "h",
  "html", "editable",
  "weight", "scroll", "tile", "current", "default",
  "size", "overlap", "resizable", "maxsize", "pinned", /* regions and panels */
  "low", "high", "optimum",
  NULL
};

int luabui_is_numeric_key(const char *key) {
  for (int i = 0; g_numeric_keys[i]; i++) {
    if (strcmp(key, g_numeric_keys[i]) == 0) return 1;
  }
  return 0;
}

/* ------------------------------------------------------------------ */
/* Global functions                                                   */
/* ------------------------------------------------------------------ */

static int l_run(lua_State *L) {
  (void)L;
  BK_window_run();
  return 0;
}

static int l_pump(lua_State *L) {
  int open = BK_window_pump();
  lua_pushinteger(L, open);
  return 1;
}

static int l_set_scale(lua_State *L) {
  BK_set_scale((float)luaL_checknumber(L, 1));
  return 0;
}

static int l_set_theme(lua_State *L) {
  int ok = BK_set_theme(luaL_checkstring(L, 1));
  lua_pushinteger(L, ok);
  return 1;
}

/* bui.load_theme(source): register the themes of a theme file (a path) or of theme JSON text.
 * Returns how many were added, or nil and the message (the line and column of a mistake). */
static int l_load_theme(lua_State *L) {
  const char *src = luaL_checkstring(L, 1);
  while (isspace((unsigned char)*src)) src++;
  const int n = (*src == '{') ? BK_theme_load_json(lua_tostring(L, 1)) : BK_theme_load_file(lua_tostring(L, 1));
  if (n < 0) {
    lua_pushnil(L);
    lua_pushstring(L, BK_theme_error());
    return 2;
  }
  lua_pushinteger(L, n);
  return 1;
}

/* bui.themes(): the names of the loaded themes. */
static int l_themes(lua_State *L) {
  lua_newtable(L);
  for (int i = 0; BK_theme_at(i); i++) {
    lua_pushstring(L, BK_theme_at(i));
    lua_rawseti(L, -2, i + 1);
  }
  return 1;
}

/* bui.set_theme_color(key, r, g, b [, a]): one color of the active theme (0..1); false for an unknown key. */
static int l_set_theme_color(lua_State *L) {
  const float rgba[4] = {(float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3),
                         (float)luaL_checknumber(L, 4), (float)luaL_optnumber(L, 5, 1.0)};
  lua_pushboolean(L, BK_theme_set_color(luaL_checkstring(L, 1), rgba));
  return 1;
}

/* bui.set_theme_value(key, number | boolean): roundness, border.width, corners.*, ...; false for an unknown key. */
static int l_set_theme_value(lua_State *L) {
  const double v = lua_isboolean(L, 2) ? (lua_toboolean(L, 2) ? 1.0 : 0.0) : luaL_checknumber(L, 2);
  lua_pushboolean(L, BK_theme_set_num(luaL_checkstring(L, 1), v));
  return 1;
}

/* bui.theme_value(key): a number of the active theme, or nil. */
static int l_theme_value(lua_State *L) {
  double v;
  if (BK_theme_num(luaL_checkstring(L, 1), &v)) {
    lua_pushnumber(L, v);
    return 1;
  }
  lua_pushnil(L);
  return 1;
}

static int l_theme_name(lua_State *L) {
  lua_pushstring(L, BK_theme_name());
  return 1;
}

static int l_theme_color(lua_State *L) {
  float rgba[4];
  if (BK_theme_color(luaL_checkstring(L, 1), rgba)) {
    lua_pushnumber(L, rgba[0]);
    lua_pushnumber(L, rgba[1]);
    lua_pushnumber(L, rgba[2]);
    lua_pushnumber(L, rgba[3]);
    return 4;
  }
  return 0;
}

static int l_unit(lua_State *L) {
  lua_pushinteger(L, BK_unit());
  return 1;
}

static int l_version(lua_State *L) {
  int major, minor, patch;
  bui_get_version(&major, &minor, &patch);
  lua_pushinteger(L, major);
  lua_pushinteger(L, minor);
  lua_pushinteger(L, patch);
  return 3;
}

static int l_eval(lua_State *L) {
  double result;
  if (BK_eval_number(luaL_checkstring(L, 1), &result)) {
    lua_pushnumber(L, result);
    return 1;
  }
  return 0;
}

static int l_quit(lua_State *L) {
  BK_window_quit();
  return 0;
}

static int l_window_supported(lua_State *L) {
  lua_pushboolean(L, BK_window_supported());
  return 1;
}

static int l_set_animations(lua_State *L) {
  BK_set_animations(lua_toboolean(L, 1));
  return 0;
}

static int l_icon_names(lua_State *L) {
  int n = BK_icon_list_count();
  lua_createtable(L, n, 0);
  for (int i = 0; i < n; i++) {
    lua_pushstring(L, BK_icon_list_name(i));
    lua_rawseti(L, -2, i + 1);
  }
  return 1;
}

static int l_icon_id(lua_State *L) {
  lua_pushinteger(L, BK_icon_id(luaL_checkstring(L, 1)));
  return 1;
}

static int l_icon_count(lua_State *L) {
  lua_pushinteger(L, BK_icon_count());
  return 1;
}

static int l_icon_name(lua_State *L) {
  int id = (int)luaL_checkinteger(L, 1);
  const char *name = BK_icon_name(id);
  if (name) lua_pushstring(L, name);
  else lua_pushnil(L);
  return 1;
}

static int l_image_probe(lua_State *L) {
  size_t len;
  const char *data = luaL_checklstring(L, 1, &len);
  BKImageInfo info;
  if (!BK_image_probe(data, len, &info)) { lua_pushnil(L); return 1; }
  lua_pushstring(L, BK_image_format_name(info.format));
  lua_pushinteger(L, info.width);
  lua_pushinteger(L, info.height);
  lua_pushinteger(L, info.frames);
  return 4;
}

static int l_image_probe_file(lua_State *L) {
  BKImageInfo info;
  if (!BK_image_probe_file(luaL_checkstring(L, 1), &info)) { lua_pushnil(L); return 1; }
  lua_pushstring(L, BK_image_format_name(info.format));
  lua_pushinteger(L, info.width);
  lua_pushinteger(L, info.height);
  lua_pushinteger(L, info.frames);
  return 4;
}

static int l_image_info(lua_State *L) {
  BKImageInfo info;
  if (!BK_image_info(luaL_checkstring(L, 1), &info)) { lua_pushnil(L); return 1; }
  lua_pushstring(L, BK_image_format_name(info.format));
  lua_pushinteger(L, info.width);
  lua_pushinteger(L, info.height);
  lua_pushinteger(L, info.frames);
  return 4;
}

static int l_image_set_threads(lua_State *L) {
  BK_image_set_threads((int)luaL_checkinteger(L, 1));
  return 0;
}

static int l_image_clear_cache(lua_State *L) {
  BK_image_clear_cache();
  return 0;
}

static int l_image_exit(lua_State *L) {
  BK_image_exit();
  return 0;
}

static int l_image_prefetch(lua_State *L) {
  const char *src = luaL_checkstring(L, 1);
  int w = (int)luaL_optinteger(L, 2, 0);
  int h = (int)luaL_optinteger(L, 3, 0);
  int fit = (int)luaL_optinteger(L, 4, 0);
  BK_image_prefetch(src, w, h, fit);
  return 0;
}

static int l_video_backends(lua_State *L) {
  const char *s = BK_video_backends();
  lua_pushstring(L, s ? s : "");
  return 1;
}

static int l_image_stats(lua_State *L) {
  BKImageStats st;
  BK_image_stats(&st);
  lua_createtable(L, 0, 9);
  lua_pushinteger(L, (lua_Integer)st.bytes);    lua_setfield(L, -2, "bytes");
  lua_pushinteger(L, (lua_Integer)st.budget);   lua_setfield(L, -2, "budget");
  lua_pushinteger(L, st.entries);               lua_setfield(L, -2, "entries");
  lua_pushinteger(L, st.pending);               lua_setfield(L, -2, "pending");
  lua_pushinteger(L, st.decoded);               lua_setfield(L, -2, "decoded");
  lua_pushinteger(L, st.failed);                lua_setfield(L, -2, "failed");
  lua_pushinteger(L, st.cancelled);             lua_setfield(L, -2, "cancelled");
  lua_pushinteger(L, st.evicted);               lua_setfield(L, -2, "evicted");
  lua_pushnumber(L, st.decode_ms);              lua_setfield(L, -2, "decode_ms");
  return 1;
}

static int l_image_decode_frame(lua_State *L) {
  size_t len;
  const char *data = luaL_checklstring(L, 1, &len);
  int index = (int)luaL_checkinteger(L, 2);
  int max_w = (int)luaL_optinteger(L, 3, 0);
  int max_h = (int)luaL_optinteger(L, 4, 0);
  BKImBuf *ib = BK_imbuf_decode_frame(data, len, index, max_w, max_h);
  if (!ib) { lua_pushnil(L); return 1; }
  int w, h;
  BK_imbuf_size(ib, &w, &h);
  const char *fmt = BK_image_format_name(BK_imbuf_format(ib));
  /* Return pixel data as Lua string */
  lua_pushstring(L, fmt);
  lua_pushinteger(L, w);
  lua_pushinteger(L, h);
  /* Allocate buffer and copy RGBA pixels */
  luaL_Buffer buf;
  luaL_buffinit(L, &buf);
  size_t pixsize = (size_t)w * h * 4;
  char *pix = (char *)malloc(pixsize);
  if (pix) {
    BK_imbuf_rgba(ib, 0, (unsigned char *)pix);
    luaL_addlstring(&buf, pix, pixsize);
    free(pix);
  }
  luaL_pushresult(&buf);
  BK_imbuf_free(ib);
  return 4; /* format, width, height, rgba_bytes */
}

static int l_image_poll(lua_State *L) {
  lua_pushinteger(L, BK_image_poll());
  return 1;
}

static int l_image_set_budget(lua_State *L) {
  BK_image_set_budget((size_t)luaL_checkinteger(L, 1));
  return 0;
}

static int l_set_font(lua_State *L) {
  BK_set_font(luaL_checkstring(L, 1));
  return 0;
}

static int l_set_font_size(lua_State *L) {
  BK_set_font_size((float)luaL_checknumber(L, 1));
  return 0;
}

static int l_font_size(lua_State *L) {
  lua_pushnumber(L, BK_font_size_points());
  return 1;
}

static int l_set_text_shadow(lua_State *L) {
  BK_set_text_shadow(lua_toboolean(L, 1));
  return 0;
}

static int l_text_shadow(lua_State *L) {
  lua_pushboolean(L, BK_text_shadow());
  return 1;
}

/* The width of `s` in the UI font at bui.scale(), in pixels. */
static int l_text_width(lua_State *L) {
  size_t len;
  const char *s = luaL_checklstring(L, 1, &len);
  lua_pushnumber(L, BK_text_width(s, (int)len));
  return 1;
}

static int l_theme_mode(lua_State *L) {
  lua_pushstring(L, BK_theme_mode());
  return 1;
}

static int l_theme_generation(lua_State *L) {
  lua_pushinteger(L, BK_theme_generation());
  return 1;
}

/* Keys of the last theme load that BUI has no field for (they are still the theme's own
 * and read back by theme_color/theme_value). */
static int l_theme_ignored(lua_State *L) {
  lua_pushinteger(L, BK_theme_ignored());
  return 1;
}

/* Whether new native windows use the GPU (BUI_GPU=1 also sets it). */
static int l_set_gpu_default(lua_State *L) {
  BUI_gpu_set_default(lua_toboolean(L, 1));
  return 0;
}

static int l_gpu_default(lua_State *L) {
  lua_pushboolean(L, BUI_gpu_default());
  return 1;
}

static int l_set_gpu_api(lua_State *L) {
  lua_Integer api = luaL_checkinteger(L, 1);
  luaL_argcheck(L, api >= BUI_GPU_API_DEFAULT && api <= BUI_GPU_API_VULKAN, 1, "unknown GPU API");
  BUI_gpu_set_api((int)api);
  return 0;
}

static int l_gpu_api(lua_State *L) {
  lua_pushinteger(L, BUI_gpu_api());
  return 1;
}

/* bui.effect_create(name, source, [n_inputs], [n_floats]): a GPU pixel shader for canvas
 * effect items (canvas_set {type = bui.ITEM_EFFECT, effect = id, ...}). The source is one
 * GLSL-like `vec4 effect(vec2 p)`. The id, or 0 for bad arguments; nothing compiles until
 * a GPU frame draws it. Free with bui.effect_free(id). */
static int l_effect_create(lua_State *L) {
  const char *name = luaL_checkstring(L, 1);
  size_t len;
  const char *src = luaL_checklstring(L, 2, &len);
  if (len == 0 || len > BK_EFFECT_MAX_SOURCE) { lua_pushinteger(L, 0); return 1; }
  int n_inputs = (int)luaL_optinteger(L, 3, 0);
  int n_floats = (int)luaL_optinteger(L, 4, 0);
  lua_pushinteger(L, BK_effect_create(name, src, n_inputs, n_floats));
  return 1;
}

static int l_effect_free(lua_State *L) {
  BK_effect_free((int)luaL_checkinteger(L, 1));
  return 0;
}

/* bui.effect_error(id): the compile/link log of the last GPU attempt ("" when fine or not
 * tried yet), or nil for an id that is not live. */
static int l_effect_error(lua_State *L) {
  const char *log = BK_effect_error((int)luaL_checkinteger(L, 1));
  if (log) lua_pushstring(L, log);
  else lua_pushnil(L);
  return 1;
}

/* bui.draw_widget(raster, spec): one of Blender's widgets drawn straight into a
 * raster (a window's win:raster(), or a custom node's on_draw handle) — the same
 * drawing the kit's own nodes use, for other toolkits drawing Blender's widgets.
 * spec: {kind, state, corners = 15, align = -1, rect = {x, y, w, h},
 *        clip = {x0, y0, x1, y1}, text_rect = {x, y, w, h}, value,
 *        color = {r, g, b, a}, aux = {a, b, c, d}, text, text2}. */
static void opt_float4(lua_State *L, int tbl, const char *key, float r_val[4], float dflt) {
  lua_getfield(L, tbl, key);
  if (lua_istable(L, -1)) {
    for (int i = 0; i < 4; i++) {
      lua_rawgeti(L, -1, i + 1);
      r_val[i] = (float)luaL_optnumber(L, -1, dflt);
      lua_pop(L, 1);
    }
  }
  lua_pop(L, 1);
}

static int l_draw_widget(lua_State *L) {
  BuiRaster *r = (BuiRaster *)lua_touserdata(L, 1);
  if (!r) return luaL_error(L, "draw_widget: expected a raster (win:raster())");
  luaL_checktype(L, 2, LUA_TTABLE);
  BKWidgetDraw w;
  memset(&w, 0, sizeof(w));
  lua_getfield(L, 2, "kind");    w.kind = (int)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
  lua_getfield(L, 2, "state");   w.state = (int)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
  lua_getfield(L, 2, "corners"); w.corners = (int)luaL_optinteger(L, -1, BK_CORNERS_ALL); lua_pop(L, 1);
  lua_getfield(L, 2, "align");   w.align = (int)luaL_optinteger(L, -1, -1); lua_pop(L, 1);
  lua_getfield(L, 2, "value");   w.value = (float)luaL_optnumber(L, -1, 0); lua_pop(L, 1);
  opt_float4(L, 2, "rect", w.rect, 0);
  opt_float4(L, 2, "clip", w.clip, 0);
  opt_float4(L, 2, "text_rect", w.text_rect, 0);
  opt_float4(L, 2, "color", w.color, 0);
  opt_float4(L, 2, "aux", w.aux, 0);
  lua_getfield(L, 2, "text");    w.text = lua_tostring(L, -1); lua_pop(L, 1);
  lua_getfield(L, 2, "text2");   w.text2 = lua_tostring(L, -1); lua_pop(L, 1);
  BK_draw_widget(r, &w);
  return 0;
}

/* bui.texture_free(tex): free a BUI_texture made by imbuf:texture / video:texture. */
static int l_texture_free(lua_State *L) {
  BUI_texture_free((int)luaL_checkinteger(L, 1));
  return 0;
}

/* bui.file_dialog{title, mode, dir, file, filters, multiple}: Blender's File Browser in
 * its own native window until answered. mode: 0 open, 1 save, 2 directory.
 * filters: one "Label\tpattern pattern" per entry. Returns the chosen paths (an empty
 * table when cancelled), or nil with no window host. */
static int l_file_dialog(lua_State *L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  lua_getfield(L, 1, "title");
  const char *title = lua_tostring(L, -1);
  lua_pop(L, 1);
  lua_getfield(L, 1, "mode");
  int mode = (int)luaL_optinteger(L, -1, 0);
  lua_pop(L, 1);
  lua_getfield(L, 1, "dir");
  const char *dir = lua_tostring(L, -1);
  lua_pop(L, 1);
  lua_getfield(L, 1, "file");
  const char *file = lua_tostring(L, -1);
  lua_pop(L, 1);
  lua_getfield(L, 1, "multiple");
  int multiple = lua_toboolean(L, -1);
  lua_pop(L, 1);

  /* The filter and option strings must stay on the stack (reachable) across the call. */
  const char **filters = NULL;
  int nfilters = 0;
  lua_getfield(L, 1, "filters");
  if (lua_istable(L, -1)) {
    nfilters = (int)lua_rawlen(L, -1);
    if (nfilters > 0) {
      int tbl = lua_gettop(L);
      filters = (const char **)lua_newuserdata(L, (size_t)nfilters * sizeof(char *));
      for (int i = 0; i < nfilters; i++) {
        lua_rawgeti(L, tbl, i + 1); /* the string stays: it backs filters[i] */
        filters[i] = lua_tostring(L, -1);
      }
    }
  }

  char **paths = NULL;
  const int n = BK_file_dialog(title, mode, dir, file, filters, nfilters, multiple, &paths);
  lua_settop(L, 1); /* drop the filters table, its userdata and the filter strings */
  if (n < 0) { lua_pushnil(L); return 1; }
  lua_createtable(L, n, 0);
  for (int i = 0; i < n; i++) {
    lua_pushstring(L, paths[i]);
    lua_rawseti(L, -2, i + 1);
  }
  BK_file_dialog_free(paths);
  return 1;
}

static int l_recent_searches_enable(lua_State *L) {
  BK_recent_searches_enable(lua_toboolean(L, 1));
  return 0;
}

static int l_recent_searches_clear(lua_State *L) {
  (void)L;
  BK_recent_searches_clear();
  return 0;
}

static int l_recent_searches_load(lua_State *L) {
  BK_recent_searches_load(luaL_checkstring(L, 1));
  return 0;
}

static int l_recent_searches_save(lua_State *L) {
  BK_recent_searches_save(luaL_checkstring(L, 1));
  return 0;
}

/* Waking the window loop from other threads (a UI thread driven by another runtime).
 * The callback runs on the loop's thread, so calling Lua from it is safe. */
static int g_wake_ref = LUA_NOREF;

static void window_wake_cb(void) {
  lua_State *L = luabui_module_state();
  if (!L || g_wake_ref == LUA_NOREF) return;
  int top = lua_gettop(L);
  lua_rawgeti(L, LUA_REGISTRYINDEX, g_wake_ref);
  if (!lua_isfunction(L, -1)) {
    lua_settop(L, top);
    return;
  }
  if (lua_pcall(L, 0, 0, 0) != LUA_OK) luabui_report_error(L);
  lua_settop(L, top);
}

/* bui.wake_init(fn): fn runs on the loop's thread when bui.wake() is called from another. */
static int l_wake_init(lua_State *L) {
  if (g_wake_ref != LUA_NOREF) {
    luaL_unref(L, LUA_REGISTRYINDEX, g_wake_ref);
    g_wake_ref = LUA_NOREF;
  }
  if (lua_isfunction(L, 1)) {
    lua_pushvalue(L, 1);
    g_wake_ref = luaL_ref(L, LUA_REGISTRYINDEX);
  }
  lua_pushboolean(L, BK_window_wake_init(window_wake_cb));
  return 1;
}

static int l_wake(lua_State *L) {
  (void)L;
  BK_window_wake();
  return 0;
}

static int l_set_keep_alive(lua_State *L) {
  BK_window_set_keep_alive(lua_toboolean(L, 1));
  return 0;
}

/* bui.set_stop_check(fn): fn() is polled after each message of bui.run(); true leaves it. */
static int g_stop_ref = LUA_NOREF;

static int window_stop_check(void) {
  lua_State *L = luabui_module_state();
  if (!L || g_stop_ref == LUA_NOREF) return 0;
  int top = lua_gettop(L);
  lua_rawgeti(L, LUA_REGISTRYINDEX, g_stop_ref);
  if (!lua_isfunction(L, -1)) {
    lua_settop(L, top);
    return 0;
  }
  if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
    luabui_report_error(L);
    return 1; /* an error stops: a runaway loop is worse than a closed window */
  }
  const int stop = lua_toboolean(L, -1);
  lua_settop(L, top);
  return stop;
}

static int l_set_stop_check(lua_State *L) {
  if (g_stop_ref != LUA_NOREF) {
    luaL_unref(L, LUA_REGISTRYINDEX, g_stop_ref);
    g_stop_ref = LUA_NOREF;
  }
  if (lua_isfunction(L, 1)) {
    lua_pushvalue(L, 1);
    g_stop_ref = luaL_ref(L, LUA_REGISTRYINDEX);
  }
  BK_window_set_stop_check(g_stop_ref == LUA_NOREF ? NULL : window_stop_check);
  return 0;
}

static int l_link_fields(lua_State *L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  int n = (int)lua_rawlen(L, 1);
  BKNode **fields = (BKNode **)malloc((size_t)n * sizeof(BKNode *));
  for (int i = 0; i < n; i++) {
    lua_rawgeti(L, 1, i + 1);
    luabui_Node *ud = (luabui_Node *)luaL_checkudata(L, -1, LUABUI_NODE_MT);
    fields[i] = ud->node;
    lua_pop(L, 1);
  }
  BK_link_fields(fields, n);
  free(fields);
  return 0;
}

static int l_scale(lua_State *L) {
  lua_pushnumber(L, BK_scale());
  return 1;
}

/* ------------------------------------------------------------------ */
/* Factory functions                                                  */
/* ------------------------------------------------------------------ */

static int l_new_node(lua_State *L) {
  const char *type = luaL_checkstring(L, 1);
  BKNode *node = BK_node_new(type);
  if (!node) { lua_pushnil(L); return 1; }

  luabui_Node *ud = (luabui_Node *)lua_newuserdata(L, sizeof(luabui_Node));
  ud->node = node;
  luaL_getmetatable(L, LUABUI_NODE_MT);
  lua_setmetatable(L, -2);

  /* Create uservalue table for event callbacks */
  lua_newtable(L);
  lua_setuservalue(L, -2);

  luabui_map_node(L, node, -1);
  return 1;
}

static int l_new_context(lua_State *L) {
  luabui_Node *ud = CHECK_NODE(L, 1);
  if (!ud->node) { lua_pushnil(L); return 1; }

  BKContext *ctx = BK_context_new(ud->node);
  if (!ctx) { lua_pushnil(L); return 1; }

  luabui_Context *cud = (luabui_Context *)lua_newuserdata(L, sizeof(luabui_Context));
  cud->ctx = ctx;
  cud->raster = NULL;
  luaL_getmetatable(L, LUABUI_CONTEXT_MT);
  lua_setmetatable(L, -2);
  luabui_map_ctx(L, ctx, -1);

  /* Set up host callbacks with Lua state as data */
  luabui_init_host_callbacks(L, ctx);
  return 1;
}

static int l_new_window(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) { lua_pushnil(L); return 1; }

  /* Headless mode: --headless flag or BUI_HEADLESS env var skips native windows */
  const char *hl = getenv("BUI_HEADLESS");
  if (hl && hl[0] == '1') { lua_pushnil(L); return 1; }

  const char *title = luaL_checkstring(L, 2);
  int w = (int)luaL_checkinteger(L, 3);
  int h = (int)luaL_checkinteger(L, 4);

  if (!BK_window_supported()) { lua_pushnil(L); return 1; }

  BKWindow *win = BK_window_new(cud->ctx, title, w, h);
  if (!win) { lua_pushnil(L); return 1; }

  luabui_Window *wud = (luabui_Window *)lua_newuserdata(L, sizeof(luabui_Window));
  wud->win = win;
  wud->L = L;
  wud->on_close_ref = LUA_NOREF;
  wud->on_timer_ref = LUA_NOREF;
  wud->on_frame_ref = LUA_NOREF;
  wud->on_focus_ref = LUA_NOREF;
  wud->self_ref = LUA_NOREF;
  wud->depth = 0;
  wud->zombie = NULL;
  lua_pushvalue(L, 1); /* the window draws this context: keep it alive as long as the window is */
  wud->ctx_ref = luaL_ref(L, LUA_REGISTRYINDEX);
  luaL_getmetatable(L, LUABUI_WINDOW_MT);
  lua_setmetatable(L, -2);
  return 1;
}

static int l_new_treeitem(lua_State *L) {
  const char *label = luaL_checkstring(L, 1);
  int icon = (int)luaL_optinteger(L, 2, 0);

  BKTreeItem *item = BK_tree_item_new(label, icon);
  if (!item) { lua_pushnil(L); return 1; }

  luabui_TreeItem *tud = (luabui_TreeItem *)lua_newuserdata(L, sizeof(luabui_TreeItem));
  tud->item = item;
  luaL_getmetatable(L, LUABUI_TREEITEM_MT);
  lua_setmetatable(L, -2);
  luabui_map_treeitem(L, item, -1);
  return 1;
}

/* ------------------------------------------------------------------ */
/* Module entry point                                                 */
/* ------------------------------------------------------------------ */

static int l_headless(lua_State *L) {
  const char *hl = getenv("BUI_HEADLESS");
  lua_pushboolean(L, hl && hl[0] == '1');
  return 1;
}

static int l_set_headless(lua_State *L) {
  int v = lua_toboolean(L, 1);
  setenv("BUI_HEADLESS", v ? "1" : "0", 1);
  return 0;
}

static const struct luaL_Reg bui_module[] = {
  {"Node",      l_new_node},
  {"Context",   l_new_context},
  {"Window",    l_new_window},
  {"TreeItem",  l_new_treeitem},
  {"run",       l_run},
  {"pump",      l_pump},
  {"quit",      l_quit},
  {"headless",  l_headless},
  {"set_headless", l_set_headless},
  {"window_supported", l_window_supported},
  {"set_animations", l_set_animations},
  {"set_scale", l_set_scale},
  {"scale",     l_scale},
  {"set_theme", l_set_theme},
  {"load_theme", l_load_theme},
  {"themes", l_themes},
  {"set_theme_color", l_set_theme_color},
  {"set_theme_value", l_set_theme_value},
  {"theme_value", l_theme_value},
  {"set_font",  l_set_font},
  {"set_font_size", l_set_font_size},
  {"font_size", l_font_size},
  {"set_text_shadow", l_set_text_shadow},
  {"text_shadow", l_text_shadow},
  {"text_width", l_text_width},
  {"theme_name",l_theme_name},
  {"theme_mode",l_theme_mode},
  {"theme_generation", l_theme_generation},
  {"theme_ignored", l_theme_ignored},
  {"theme_color",l_theme_color},
  {"set_gpu_default", l_set_gpu_default},
  {"gpu_default", l_gpu_default},
  {"set_gpu_api", l_set_gpu_api},
  {"gpu_api", l_gpu_api},
  {"effect_create", l_effect_create},
  {"effect_free", l_effect_free},
  {"effect_error", l_effect_error},
  {"draw_widget", l_draw_widget},
  {"texture_free", l_texture_free},
  {"file_dialog", l_file_dialog},
  {"recent_searches_enable", l_recent_searches_enable},
  {"recent_searches_clear", l_recent_searches_clear},
  {"recent_searches_load", l_recent_searches_load},
  {"recent_searches_save", l_recent_searches_save},
  {"wake_init", l_wake_init},
  {"wake", l_wake},
  {"set_keep_alive", l_set_keep_alive},
  {"set_stop_check", l_set_stop_check},
  {"unit",      l_unit},
  {"version",   l_version},
  {"eval",      l_eval},
  {"icon_names",   l_icon_names},
  {"icon_id",      l_icon_id},
  {"icon_count",   l_icon_count},
  {"icon_name",    l_icon_name},
  {"image_probe",      l_image_probe},
  {"image_probe_file", l_image_probe_file},
  {"image_info",       l_image_info},
  {"image_stats",      l_image_stats},
  {"image_poll",       l_image_poll},
  {"image_set_budget", l_image_set_budget},
  {"image_set_threads", l_image_set_threads},
  {"image_clear_cache", l_image_clear_cache},
  {"image_exit",       l_image_exit},
  {"image_prefetch",   l_image_prefetch},
  {"image_decode", l_image_decode},
  {"image_decode_frame", l_image_decode_frame},
  {"image_from_rgba", l_image_from_rgba},
  {"image_from_argb", l_image_from_argb},
  {"image_load",   l_image_load},
  {"link_fields", l_link_fields},
  {"video_backends", l_video_backends},
  {"Video",        l_video_new},
  {"Anim",         l_anim_open},
  {NULL, NULL}
};

BUI_LUA_ENTRY int luaopen_bui(lua_State *L) {
  /* Version check: refuse to load if the kit version doesn't match the header */
  int kit_ver = BK_version();
  int hdr_ver = BUI_KIT_VERSION;
  if (kit_ver != hdr_ver) {
    int kmaj = kit_ver / 10000, kmin = (kit_ver % 10000) / 100, kpat = kit_ver % 100;
    int hmaj = hdr_ver / 10000, hmin = (hdr_ver % 10000) / 100, hpat = hdr_ver % 100;
    lua_pushfstring(L, "bui: kit version mismatch (runtime %d.%d.%d, header %d.%d.%d). "
                       "Recompile the binding.\n"
                       "Expected \"%s\", linked \"%s\".",
                     kmaj, kmin, kpat, hmaj, hmin, hpat,
                     BUI_KIT_VERSION_STRING, BK_version_string());
    return lua_error(L);
  }

  /* Menu/hotkey ref hooks (retain/release), as in the Python binding */
  luabui_set_ref_state(L);

  /* Weak-keyed node map in registry */
  lua_newtable(L);
  lua_newtable(L);
  lua_pushstring(L, "k");
  lua_setfield(L, -2, "__mode");
  lua_setmetatable(L, -2);
  lua_setfield(L, LUA_REGISTRYINDEX, LUABUI_NODE_MAP);

  /* Weak-keyed tree item map in registry */
  lua_newtable(L);
  lua_newtable(L);
  lua_pushstring(L, "k");
  lua_setfield(L, -2, "__mode");
  lua_setmetatable(L, -2);
  lua_setfield(L, LUA_REGISTRYINDEX, LUABUI_TREEITEM_MAP);

  /* Weak-keyed context map in registry (so node:ctx() finds the script's context) */
  lua_newtable(L);
  lua_newtable(L);
  lua_pushstring(L, "k");
  lua_setfield(L, -2, "__mode");
  lua_setmetatable(L, -2);
  lua_setfield(L, LUA_REGISTRYINDEX, LUABUI_CTX_MAP);

  /* Register types */
  luabui_register_node(L);
  luabui_register_context(L);
  luabui_register_window(L);
  luabui_register_treeitem(L);
  luabui_register_imbuf(L);
  luabui_register_video(L);
  luabui_register_anim_ud(L);

  /* Module table */
  lua_newtable(L);
  luaL_setfuncs(L, bui_module, 0);
  luabui_register_anim(L);

  const char *gpu_names[] = {"GPU_API_DEFAULT", "GPU_API_D3D11", "GPU_API_D3D12", "GPU_API_OPENGL", "GPU_API_VULKAN"};
  for (int api = BUI_GPU_API_DEFAULT; api <= BUI_GPU_API_VULKAN; api++) {
    lua_pushinteger(L, api);
    lua_setfield(L, -2, gpu_names[api]);
  }

  /* Version constants */
  lua_pushstring(L, BUI_KIT_VERSION_STRING); lua_setfield(L, -2, "KIT_VERSION");
  {
    int vmaj, vmin, vpat;
    bui_get_version(&vmaj, &vmin, &vpat);
    char vbuf[32];
    int n = snprintf(vbuf, sizeof(vbuf), "%d.%d.%d", vmaj, vmin, vpat);
    lua_pushlstring(L, vbuf, (size_t)n);
    lua_setfield(L, -2, "_VERSION");
  }

  /* Event constants */
  lua_pushinteger(L, BK_EV_CHANGE); lua_setfield(L, -2, "EV_CHANGE");   lua_pushinteger(L, BK_EV_CLICK); lua_setfield(L, -2, "EV_CLICK");
  lua_pushinteger(L, BK_EV_CALL); lua_setfield(L, -2, "EV_CALL");     lua_pushinteger(L, BK_EV_RENAME); lua_setfield(L, -2, "EV_RENAME");
  lua_pushinteger(L, BK_EV_ACTIVATE); lua_setfield(L, -2, "EV_ACTIVATE"); lua_pushinteger(L, BK_EV_TOGGLE); lua_setfield(L, -2, "EV_TOGGLE");
  lua_pushinteger(L, BK_EV_BROWSE); lua_setfield(L, -2, "EV_BROWSE");   lua_pushinteger(L, BK_EV_PRESS); lua_setfield(L, -2, "EV_PRESS");
  lua_pushinteger(L, BK_EV_RELEASE); lua_setfield(L, -2, "EV_RELEASE");  lua_pushinteger(L, BK_EV_DOUBLE); lua_setfield(L, -2, "EV_DOUBLE");
  lua_pushinteger(L, BK_EV_MOTION); lua_setfield(L, -2, "EV_MOTION");   lua_pushinteger(L, BK_EV_ENTER); lua_setfield(L, -2, "EV_ENTER");
  lua_pushinteger(L, BK_EV_LEAVE); lua_setfield(L, -2, "EV_LEAVE");    lua_pushinteger(L, BK_EV_KEY); lua_setfield(L, -2, "EV_KEY");
  lua_pushinteger(L, BK_EV_WHEEL); lua_setfield(L, -2, "EV_WHEEL");    lua_pushinteger(L, BK_EV_SUBMIT); lua_setfield(L, -2, "EV_SUBMIT");
  lua_pushinteger(L, BK_EV_VIEW); lua_setfield(L, -2, "EV_VIEW");     lua_pushinteger(L, BK_EV_SCROLL); lua_setfield(L, -2, "EV_SCROLL");
  lua_pushinteger(L, BK_EV_CONFIGURE); lua_setfield(L, -2, "EV_CONFIGURE");lua_pushinteger(L, BK_EV_KEYRELEASE); lua_setfield(L, -2, "EV_KEYRELEASE");
  /* screens: areas made / closed / dragged out, panels moved, regions resized */
  lua_pushinteger(L, BK_EV_AREA); lua_setfield(L, -2, "EV_AREA");       lua_pushinteger(L, BK_EV_MOVE); lua_setfield(L, -2, "EV_MOVE");
  lua_pushinteger(L, BK_EV_RESIZE); lua_setfield(L, -2, "EV_RESIZE");
  /* pinches and turns over "events" nodes: the handler's 4th argument is "mods kind x y" */
  lua_pushinteger(L, BK_EV_GESTURE); lua_setfield(L, -2, "EV_GESTURE");
  lua_pushinteger(L, BK_GESTURE_MAGNIFY); lua_setfield(L, -2, "GESTURE_MAGNIFY"); lua_pushinteger(L, BK_GESTURE_ROTATE); lua_setfield(L, -2, "GESTURE_ROTATE");
  lua_pushinteger(L, BK_AREA_NEW); lua_setfield(L, -2, "AREA_NEW");     lua_pushinteger(L, BK_AREA_CLOSE); lua_setfield(L, -2, "AREA_CLOSE");
  lua_pushinteger(L, BK_AREA_WINDOW); lua_setfield(L, -2, "AREA_WINDOW");

  /* Cursor constants */
  lua_pushinteger(L, BK_CURSOR_DEFAULT); lua_setfield(L, -2, "CURSOR_DEFAULT");  lua_pushinteger(L, BK_CURSOR_EW); lua_setfield(L, -2, "CURSOR_EW");
  lua_pushinteger(L, BK_CURSOR_NS); lua_setfield(L, -2, "CURSOR_NS");       lua_pushinteger(L, BK_CURSOR_TEXT); lua_setfield(L, -2, "CURSOR_TEXT");
  lua_pushinteger(L, BK_CURSOR_CROSSHAIR); lua_setfield(L, -2, "CURSOR_CROSSHAIR");lua_pushinteger(L, BK_CURSOR_HAND); lua_setfield(L, -2, "CURSOR_HAND");
  lua_pushinteger(L, BK_CURSOR_MOVE); lua_setfield(L, -2, "CURSOR_MOVE");     lua_pushinteger(L, BK_CURSOR_NONE); lua_setfield(L, -2, "CURSOR_NONE");

  /* Geometry constants */
  lua_pushinteger(L, BK_GEOM_NONE); lua_setfield(L, -2, "GEOM_NONE");  lua_pushinteger(L, BK_GEOM_PACK); lua_setfield(L, -2, "GEOM_PACK");
  lua_pushinteger(L, BK_GEOM_GRID); lua_setfield(L, -2, "GEOM_GRID");  lua_pushinteger(L, BK_GEOM_PLACE); lua_setfield(L, -2, "GEOM_PLACE");

  /* Modifier bits */
  lua_pushinteger(L, BK_SHIFT); lua_setfield(L, -2, "MOD_SHIFT");  lua_pushinteger(L, BK_CTRL); lua_setfield(L, -2, "MOD_CTRL");
  lua_pushinteger(L, BK_ALT); lua_setfield(L, -2, "MOD_ALT");     lua_pushinteger(L, BK_BUTTON1); lua_setfield(L, -2, "MOD_BUTTON1");
  lua_pushinteger(L, BK_BUTTON2); lua_setfield(L, -2, "MOD_BUTTON2"); lua_pushinteger(L, BK_BUTTON3); lua_setfield(L, -2, "MOD_BUTTON3");
  lua_pushinteger(L, BK_FROM_TOUCH); lua_setfield(L, -2, "MOD_FROM_TOUCH");

  /* Touch contact phases (ctx:touch) */
  lua_pushinteger(L, BK_TOUCH_DOWN); lua_setfield(L, -2, "TOUCH_DOWN");     lua_pushinteger(L, BK_TOUCH_MOVE); lua_setfield(L, -2, "TOUCH_MOVE");
  lua_pushinteger(L, BK_TOUCH_UP); lua_setfield(L, -2, "TOUCH_UP");         lua_pushinteger(L, BK_TOUCH_CANCEL); lua_setfield(L, -2, "TOUCH_CANCEL");

  /* Image formats */
  lua_pushinteger(L, BK_IMAGE_NONE); lua_setfield(L, -2, "IMAGE_NONE");  lua_pushinteger(L, BK_IMAGE_PNG); lua_setfield(L, -2, "IMAGE_PNG");
  lua_pushinteger(L, BK_IMAGE_JPEG); lua_setfield(L, -2, "IMAGE_JPEG");  lua_pushinteger(L, BK_IMAGE_WEBP); lua_setfield(L, -2, "IMAGE_WEBP");
  lua_pushinteger(L, BK_IMAGE_GIF); lua_setfield(L, -2, "IMAGE_GIF");   lua_pushinteger(L, BK_IMAGE_BMP); lua_setfield(L, -2, "IMAGE_BMP");
  lua_pushinteger(L, BK_IMAGE_TGA); lua_setfield(L, -2, "IMAGE_TGA");   lua_pushinteger(L, BK_IMAGE_QOI); lua_setfield(L, -2, "IMAGE_QOI");
  lua_pushinteger(L, BK_IMAGE_HDR); lua_setfield(L, -2, "IMAGE_HDR");   lua_pushinteger(L, BK_IMAGE_PNM); lua_setfield(L, -2, "IMAGE_PNM");
  lua_pushinteger(L, BK_IMAGE_SVG); lua_setfield(L, -2, "IMAGE_SVG");
  lua_pushinteger(L, BK_IMAGE_VIDEO); lua_setfield(L, -2, "IMAGE_VIDEO");
  lua_pushinteger(L, BK_IMAGE_TIFF); lua_setfield(L, -2, "IMAGE_TIFF");  lua_pushinteger(L, BK_IMAGE_EXR); lua_setfield(L, -2, "IMAGE_EXR");
  lua_pushinteger(L, BK_IMAGE_AVIF); lua_setfield(L, -2, "IMAGE_AVIF");  lua_pushinteger(L, BK_IMAGE_JXL); lua_setfield(L, -2, "IMAGE_JXL");
  lua_pushinteger(L, BK_IMAGE_HEIC); lua_setfield(L, -2, "IMAGE_HEIC");

  /* Object-fit */
  lua_pushinteger(L, BK_FIT_FILL); lua_setfield(L, -2, "FIT_FILL");    lua_pushinteger(L, BK_FIT_CONTAIN); lua_setfield(L, -2, "FIT_CONTAIN");
  lua_pushinteger(L, BK_FIT_COVER); lua_setfield(L, -2, "FIT_COVER");   lua_pushinteger(L, BK_FIT_NONE); lua_setfield(L, -2, "FIT_NONE");
  lua_pushinteger(L, BK_FIT_SCALE_DOWN); lua_setfield(L, -2, "FIT_SCALE_DOWN");

  /* Video states */
  lua_pushinteger(L, BK_VIDEO_LOADING); lua_setfield(L, -2, "VIDEO_LOADING"); lua_pushinteger(L, BK_VIDEO_PLAYING); lua_setfield(L, -2, "VIDEO_PLAYING");
  lua_pushinteger(L, BK_VIDEO_PAUSED); lua_setfield(L, -2, "VIDEO_PAUSED");  lua_pushinteger(L, BK_VIDEO_ENDED); lua_setfield(L, -2, "VIDEO_ENDED");
  lua_pushinteger(L, BK_VIDEO_ERROR); lua_setfield(L, -2, "VIDEO_ERROR");

  /* Canvas item types */
  lua_pushinteger(L, BK_ITEM_RECT); lua_setfield(L, -2, "ITEM_RECT");     lua_pushinteger(L, BK_ITEM_OVAL); lua_setfield(L, -2, "ITEM_OVAL");
  lua_pushinteger(L, BK_ITEM_LINE); lua_setfield(L, -2, "ITEM_LINE");     lua_pushinteger(L, BK_ITEM_POLYGON); lua_setfield(L, -2, "ITEM_POLYGON");
  lua_pushinteger(L, BK_ITEM_TEXT); lua_setfield(L, -2, "ITEM_TEXT");     lua_pushinteger(L, BK_ITEM_ARC); lua_setfield(L, -2, "ITEM_ARC");
  lua_pushinteger(L, BK_ITEM_IMAGE); lua_setfield(L, -2, "ITEM_IMAGE");    lua_pushinteger(L, BK_ITEM_ROUNDRECT); lua_setfield(L, -2, "ITEM_ROUNDRECT");
  lua_pushinteger(L, BK_ITEM_EFFECT); lua_setfield(L, -2, "ITEM_EFFECT");

  /* Geometry anchors, text flags */
  lua_pushinteger(L, BK_ANCHOR_N); lua_setfield(L, -2, "ANCHOR_N");  lua_pushinteger(L, BK_ANCHOR_S); lua_setfield(L, -2, "ANCHOR_S");
  lua_pushinteger(L, BK_ANCHOR_W); lua_setfield(L, -2, "ANCHOR_W");  lua_pushinteger(L, BK_ANCHOR_E); lua_setfield(L, -2, "ANCHOR_E");
  lua_pushinteger(L, BUI_FONT_BOLD); lua_setfield(L, -2, "FONT_BOLD");  lua_pushinteger(L, BUI_FONT_ITALIC); lua_setfield(L, -2, "FONT_ITALIC");
  lua_pushinteger(L, BUI_FONT_UNDERLINE); lua_setfield(L, -2, "FONT_UNDERLINE");

  /* Effect limits */
  lua_pushinteger(L, BK_EFFECT_MAX_INPUTS); lua_setfield(L, -2, "EFFECT_MAX_INPUTS");
  lua_pushinteger(L, BK_EFFECT_MAX_FLOATS); lua_setfield(L, -2, "EFFECT_MAX_FLOATS");

  /* Custom node events (the `type` of a custom node's on_event table) */
  lua_pushinteger(L, BK_CUSTOM_PRESS); lua_setfield(L, -2, "CUSTOM_PRESS");
  lua_pushinteger(L, BK_CUSTOM_RELEASE); lua_setfield(L, -2, "CUSTOM_RELEASE");
  lua_pushinteger(L, BK_CUSTOM_MOTION); lua_setfield(L, -2, "CUSTOM_MOTION");
  lua_pushinteger(L, BK_CUSTOM_LEAVE); lua_setfield(L, -2, "CUSTOM_LEAVE");
  lua_pushinteger(L, BK_CUSTOM_WHEEL); lua_setfield(L, -2, "CUSTOM_WHEEL");
  lua_pushinteger(L, BK_CUSTOM_KEY); lua_setfield(L, -2, "CUSTOM_KEY");
  lua_pushinteger(L, BK_CUSTOM_KEYUP); lua_setfield(L, -2, "CUSTOM_KEYUP");
  lua_pushinteger(L, BK_CUSTOM_FOCUS); lua_setfield(L, -2, "CUSTOM_FOCUS");
  lua_pushinteger(L, BK_CUSTOM_BLUR); lua_setfield(L, -2, "CUSTOM_BLUR");
  lua_pushinteger(L, BK_CUSTOM_TOUCH); lua_setfield(L, -2, "CUSTOM_TOUCH");
  lua_pushinteger(L, BK_CUSTOM_MAGNIFY); lua_setfield(L, -2, "CUSTOM_MAGNIFY");
  lua_pushinteger(L, BK_CUSTOM_ROTATE); lua_setfield(L, -2, "CUSTOM_ROTATE");
  /* What a finger does on a custom node (node:custom_set_touch) */
  lua_pushinteger(L, BK_TOUCH_MODE_SCROLL); lua_setfield(L, -2, "TOUCH_MODE_SCROLL");
  lua_pushinteger(L, BK_TOUCH_MODE_POINTER); lua_setfield(L, -2, "TOUCH_MODE_POINTER");
  lua_pushinteger(L, BK_TOUCH_MODE_RAW); lua_setfield(L, -2, "TOUCH_MODE_RAW");

  /* IME composition event kinds (ctx:ime_event) */
  lua_pushinteger(L, BK_IME_COMPOSITION_START); lua_setfield(L, -2, "IME_COMPOSITION_START");
  lua_pushinteger(L, BK_IME_COMPOSITION); lua_setfield(L, -2, "IME_COMPOSITION");
  lua_pushinteger(L, BK_IME_COMPOSITION_END); lua_setfield(L, -2, "IME_COMPOSITION_END");

  /* Cursors the kit can ask a host for */
  lua_pushinteger(L, BK_CURSOR_NESW); lua_setfield(L, -2, "CURSOR_NESW");
  lua_pushinteger(L, BK_CURSOR_NWSE); lua_setfield(L, -2, "CURSOR_NWSE");
  lua_pushinteger(L, BK_CURSOR_NOT_ALLOWED); lua_setfield(L, -2, "CURSOR_NOT_ALLOWED");
  lua_pushinteger(L, BK_CURSOR_WAIT); lua_setfield(L, -2, "CURSOR_WAIT");
  lua_pushinteger(L, BK_CURSOR_PROGRESS); lua_setfield(L, -2, "CURSOR_PROGRESS");

  /* Widget draw ids (bui.draw_widget) */
  lua_pushinteger(L, BK_WIDGET_BUTTON); lua_setfield(L, -2, "WIDGET_BUTTON");  lua_pushinteger(L, BK_WIDGET_TOGGLE); lua_setfield(L, -2, "WIDGET_TOGGLE");
  lua_pushinteger(L, BK_WIDGET_CHECKBOX); lua_setfield(L, -2, "WIDGET_CHECKBOX");lua_pushinteger(L, BK_WIDGET_RADIO); lua_setfield(L, -2, "WIDGET_RADIO");
  lua_pushinteger(L, BK_WIDGET_NUMBER); lua_setfield(L, -2, "WIDGET_NUMBER");  lua_pushinteger(L, BK_WIDGET_SLIDER); lua_setfield(L, -2, "WIDGET_SLIDER");
  lua_pushinteger(L, BK_WIDGET_TEXT); lua_setfield(L, -2, "WIDGET_TEXT");      lua_pushinteger(L, BK_WIDGET_MENU); lua_setfield(L, -2, "WIDGET_MENU");
  lua_pushinteger(L, BK_WIDGET_PULLDOWN); lua_setfield(L, -2, "WIDGET_PULLDOWN"); lua_pushinteger(L, BK_WIDGET_MENU_ITEM); lua_setfield(L, -2, "WIDGET_MENU_ITEM");
  lua_pushinteger(L, BK_WIDGET_LIST_ITEM); lua_setfield(L, -2, "WIDGET_LIST_ITEM"); lua_pushinteger(L, BK_WIDGET_SWATCH); lua_setfield(L, -2, "WIDGET_SWATCH");
  lua_pushinteger(L, BK_WIDGET_PROGRESS); lua_setfield(L, -2, "WIDGET_PROGRESS"); lua_pushinteger(L, BK_WIDGET_TAB); lua_setfield(L, -2, "WIDGET_TAB");
  lua_pushinteger(L, BK_WIDGET_PANEL_HEADER); lua_setfield(L, -2, "WIDGET_PANEL_HEADER"); lua_pushinteger(L, BK_WIDGET_DISCLOSURE); lua_setfield(L, -2, "WIDGET_DISCLOSURE");
  lua_pushinteger(L, BK_WIDGET_MENU_BACK); lua_setfield(L, -2, "WIDGET_MENU_BACK"); lua_pushinteger(L, BK_WIDGET_TOOLTIP_BACK); lua_setfield(L, -2, "WIDGET_TOOLTIP_BACK");
  lua_pushinteger(L, BK_WIDGET_LABEL); lua_setfield(L, -2, "WIDGET_LABEL");   lua_pushinteger(L, BK_WIDGET_SEPARATOR); lua_setfield(L, -2, "WIDGET_SEPARATOR");
  lua_pushinteger(L, BK_WIDGET_ARROW); lua_setfield(L, -2, "WIDGET_ARROW");   lua_pushinteger(L, BK_WIDGET_BOX); lua_setfield(L, -2, "WIDGET_BOX");
  lua_pushinteger(L, BK_CORNERS_ALL); lua_setfield(L, -2, "CORNERS_ALL");

  /* Widget states */
  lua_pushinteger(L, BK_WS_HOVER); lua_setfield(L, -2, "WS_HOVER");     lua_pushinteger(L, BK_WS_PRESSED); lua_setfield(L, -2, "WS_PRESSED");
  lua_pushinteger(L, BK_WS_SELECTED); lua_setfield(L, -2, "WS_SELECTED");  lua_pushinteger(L, BK_WS_DISABLED); lua_setfield(L, -2, "WS_DISABLED");
  lua_pushinteger(L, BK_WS_EDITING); lua_setfield(L, -2, "WS_EDITING");   lua_pushinteger(L, BK_WS_OPEN); lua_setfield(L, -2, "WS_OPEN");
  lua_pushinteger(L, BK_WS_MIXED); lua_setfield(L, -2, "WS_MIXED");       lua_pushinteger(L, BK_WS_FLAT); lua_setfield(L, -2, "WS_FLAT");

  return 1;
}

/* The loadable module is the CMake target `_bui` (the name avoids a clash with bui.lua), and Lua looks
 * for luaopen_<file name> in it: luaopen__bui. */
BUI_LUA_ENTRY int luaopen__bui(lua_State *L) {
  return luaopen_bui(L);
}
