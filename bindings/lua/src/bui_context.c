/* BUI Lua binding: BKContext userdata and BKHost callback bridge.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "bui_internal.h"
#include "../../../kit/intern/kit_intern.h"

int luabui_host_requested = 0;

/* The Lua state used by the host callbacks. Since contexts are per-window
 * but all share one Lua state, we store it as a global reference.
 * This is set during luabui_init_host_callbacks. */
static lua_State *g_host_L = NULL;

/* The module's Lua state, set at module load. Menu refs can be created
 * (set_menus) before any context exists, so the ref hooks run against this
 * state from the start, mirroring the Python binding installing its hooks
 * at module init. */
static lua_State *g_ref_L = NULL;

/* Forward: host callbacks */
static void host_request(void *data);
static void host_set_cursor(void *data, int cursor);
static char *host_clipboard_get(void *data);
static void host_clipboard_set(void *data, const char *text);
static void host_schedule(void *data, int ms, int timer);
static void host_emit(void *data, BKNode *node, int kind, void *ref, double a, double b);
static void ref_retain(void *ref);
static void ref_release(void *ref);

void luabui_set_ref_state(lua_State *L) {
  g_ref_L = L;
  BK_set_ref_hooks(ref_retain, ref_release);
}

/* The module's Lua state (callbacks that run on the UI thread call into it). */
lua_State *luabui_module_state(void) {
  return g_ref_L;
}

/* ------------------------------------------------------------------ */
/* BKHost implementation                                              */
/* ------------------------------------------------------------------ */

static void host_request(void *data) {
  (void)data;
  luabui_host_requested = 1;
}

static void host_set_cursor(void *data, int cursor) {
  (void)data;
  (void)cursor;
  /* In a native window BK_window handles this automatically via the host.
   * For headless/custom: store the cursor and let the host query it. */
}

static char *host_clipboard_get(void *data) {
  (void)data;
  return NULL;
}

static void host_clipboard_set(void *data, const char *text) {
  (void)data;
  (void)text;
}

static void host_schedule(void *data, int ms, int timer_id) {
  (void)data;
  /* For native windows, BK_window handles timers automatically.
   * For headless/embedded: queue the timer and dispatch from pump loop. */
  if (BK_window_supported()) {
    /* Native windows: schedule a one-shot timer via BK_window_timer.
     * We need a BKWindow handle here - this callback comes from the context.
     * In native mode the window host handles this through the BKHost interface
     * that the native window always installs on top of our host. */
  }
}

/* Call debug.traceback on the error at the top of the stack, write to stderr,
 * then pop the error and any temporaries. Leaves the stack one item lighter. */
void luabui_report_error(lua_State *L) {
  const char *err = lua_tostring(L, -1);
  if (!err) err = "(error without message)";
  fprintf(stderr, "bui: callback error: %s\n", err);
  lua_pop(L, 1);
}

/* The areas whose close handler is running, innermost first (handlers may close other areas). */
typedef struct CloseNotice {
  const BKNode *area;
  const struct CloseNotice *outer;
} CloseNotice;
static const CloseNotice *g_closing;

int luabui_in_close_notice(const BKNode *n) {
  for (const CloseNotice *c = g_closing; c; c = c->outer) {
    for (const BKNode *p = c->area; p; p = BK_node_parent(p)) {
      if (p == n) return 1;
    }
  }
  return 0;
}

static void host_emit(void *data, BKNode *node, int kind, void *ref, double a, double b) {
  lua_State *L = g_host_L;
  if (!L) return;
  int top = lua_gettop(L);

  if (kind == BK_EV_CALL && ref) {
    int func_ref = (int)(intptr_t)ref;
    lua_rawgeti(L, LUA_REGISTRYINDEX, func_ref);
    if (!lua_isfunction(L, -1)) {
      lua_settop(L, top);
      return;
    }
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
      luabui_report_error(L);
    }
    lua_settop(L, top);
    return;
  }

  if (!node) return;
  lua_getfield(L, LUA_REGISTRYINDEX, LUABUI_NODE_MAP);
  lua_pushlightuserdata(L, node);
  lua_rawget(L, -2);
  if (lua_isnil(L, -1)) { lua_settop(L, top); return; }
  if (lua_getuservalue(L, -1) == LUA_TNIL) { lua_settop(L, top); return; }
  lua_pushinteger(L, kind);
  lua_rawget(L, -2);

  if (lua_isfunction(L, -1)) {
    /* The screen frees a closed area after this notice: a handler that frees it (or its screen)
     * would release the node the screen is still using. It is guarded until the handler returns. */
    const CloseNotice notice = {node, g_closing};
    const int closing = kind == BK_EV_AREA && (int)b == BK_AREA_CLOSE;
    if (closing) g_closing = &notice;
    lua_pushvalue(L, -3);
    lua_pushnumber(L, a);
    lua_pushnumber(L, b);
    /* raw events and gestures: their text ("mods button ...", "mods kind x y") */
    const int text = ref && ((kind >= BK_EV_PRESS && kind <= BK_EV_WHEEL) ||
                             kind == BK_EV_KEYRELEASE || kind == BK_EV_GESTURE);
    if (text) lua_pushstring(L, (const char *)ref);
    if (lua_pcall(L, 3 + text, 0, 0) != LUA_OK) {
      luabui_report_error(L);
    }
    if (closing) g_closing = notice.outer;
  }
  lua_settop(L, top);
  if (kind == BK_EV_AREA && (int)b == BK_AREA_CLOSE) {
    luabui_invalidate_subtree(L, node); /* the screen frees a closed area after this */
  }
}

/* ------------------------------------------------------------------ */
/* Ref hooks (retain/release for BKMenuSpec refs embedded in menu
 * copies).  Same model as the Python binding's Py_INCREF/DECREF hooks:
 * every copy the engine makes (bk_menuspec_copy / menu_filter / pick
 * across close) retains, every free (bk_menuspec_free / pie_free)
 * releases.  A registry ref is owned by the builder's luaL_ref and by
 * exactly the live engine copies, so the last release unrefs it.       */
/* ------------------------------------------------------------------ */

/* Registry table ref-id -> live-copy count.  Refs the engine never
 * retained (host-owned BK_bind keys) are absent and stay untouched. */
#define LUABUI_MENU_REFCNT "bui._menu_refcnt"

static void ref_retain(void *ref) {
  lua_State *L = g_ref_L ? g_ref_L : g_host_L;
  int r = (int)(intptr_t)ref;
  if (!L || !r) return;
  int top = lua_gettop(L);
  lua_getfield(L, LUA_REGISTRYINDEX, LUABUI_MENU_REFCNT);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_setfield(L, LUA_REGISTRYINDEX, LUABUI_MENU_REFCNT);
  }
  lua_pushinteger(L, r);
  lua_rawget(L, -2);
  lua_Integer count = lua_isnil(L, -1) ? 0 : (lua_Integer)lua_tointeger(L, -1);
  lua_pop(L, 1);
  lua_pushinteger(L, r);
  lua_pushinteger(L, count + 1);
  lua_rawset(L, -3);
  lua_settop(L, top);
}

static void ref_release(void *ref) {
  lua_State *L = g_ref_L ? g_ref_L : g_host_L;
  int r = (int)(intptr_t)ref;
  if (!L || !r) return;
  int top = lua_gettop(L);
  lua_getfield(L, LUA_REGISTRYINDEX, LUABUI_MENU_REFCNT);
  if (lua_istable(L, -1)) {
    lua_pushinteger(L, r);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) {
      lua_Integer count = (lua_Integer)lua_tointeger(L, -1) - 1;
      lua_pop(L, 1);
      if (count <= 0) {
        luaL_unref(L, LUA_REGISTRYINDEX, r);
        lua_pushinteger(L, r);
        lua_pushnil(L);
        lua_rawset(L, -3);
      } else {
        lua_pushinteger(L, r);
        lua_pushinteger(L, count);
        lua_rawset(L, -3);
      }
    } else {
      lua_pop(L, 1);
    }
  }
  lua_settop(L, top);
}

/* ------------------------------------------------------------------ */
/* Initialization                                                     */
/* ------------------------------------------------------------------ */

void luabui_init_host_callbacks(lua_State *L, BKContext *ctx) {
  g_host_L = L;

  BKHost host;
  memset(&host, 0, sizeof(host));
  host.data = L;
  host.request       = host_request;
  host.set_cursor    = host_set_cursor;
  host.clipboard_get = host_clipboard_get;
  host.clipboard_set = host_clipboard_set;
  host.schedule      = host_schedule;
  host.emit          = host_emit;
  BK_context_set_host(ctx, &host);
}

/* ------------------------------------------------------------------ */
/* Context methods                                                    */
/* ------------------------------------------------------------------ */

static int l_ctx_set_header(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return luaL_error(L, "context was freed");
  luabui_Node *ud = CHECK_NODE(L, 2);
  BK_context_set_header(cud->ctx, ud->node);
  return 0;
}

static int l_ctx_root(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  return luabui_push_node(L, BK_context_root(cud->ctx));
}

static int l_ctx_render(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int w = (int)luaL_checkinteger(L, 2);
  int h = (int)luaL_checkinteger(L, 3);
  int full = (int)luaL_optinteger(L, 4, 0);

  /* One raster per context, kept: the context reads its last frame later (the eyedropper),
   * and BK_render only redraws what changed in it. It takes the new size as it draws. */
  if (!cud->raster) cud->raster = BUI_raster_create(w, h);
  if (!cud->raster) { lua_pushnil(L); return 1; }
  BuiRaster *r = cud->raster;

  int regions = BK_render(cud->ctx, r, w, h, full);

  /* Return pixel data as a Lua string (BGRA premultiplied) */
  const int rw = BUI_raster_width(r), rh = BUI_raster_height(r);
  lua_pushlstring(L, (const char *)BUI_raster_pixels(r), (size_t)rw * rh * 4);
  lua_pushinteger(L, regions);
  lua_pushinteger(L, rw);
  lua_pushinteger(L, rh);
  return 4;
}

static int l_ctx_needs_render(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushboolean(L, cud->ctx ? BK_needs_render(cud->ctx) : 0);
  return 1;
}

/* Render once to allocate the context's headless raster, then attach a selected GPU. */
static int l_ctx_gpu_attach(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->raster) return luaL_error(L, "render the context once before attaching a GPU");
  lua_pushboolean(L, BUI_raster_gpu_attach(cud->raster, NULL, 1));
  return 1;
}

static int l_ctx_gpu_api(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushinteger(L, cud->raster ? BUI_raster_gpu_api(cud->raster) : BUI_GPU_API_DEFAULT);
  return 1;
}

static int l_ctx_gpu_release(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (cud->raster) BUI_raster_gpu_release(cud->raster);
  return 0;
}

/* Input forwarding */

static int l_ctx_press(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  int mods = (int)luaL_optinteger(L, 4, 0);
  lua_pushboolean(L, BK_press(cud->ctx, x, y, mods));
  return 1;
}

static int l_ctx_release(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  int mods = (int)luaL_optinteger(L, 4, 0);
  lua_pushboolean(L, BK_release(cud->ctx, x, y, mods));
  return 1;
}

static int l_ctx_motion(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  int mods = (int)luaL_optinteger(L, 4, 0);
  lua_pushboolean(L, BK_motion(cud->ctx, x, y, mods));
  return 1;
}

static int l_ctx_wheel(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  int delta = (int)luaL_checkinteger(L, 4);
  int mods = (int)luaL_optinteger(L, 5, 0);
  lua_pushboolean(L, BK_wheel(cud->ctx, x, y, delta, mods));
  return 1;
}

static int l_ctx_scroll(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  float dx = (float)luaL_checknumber(L, 4);
  float dy = (float)luaL_checknumber(L, 5);
  int mods = (int)luaL_optinteger(L, 6, 0);
  lua_pushboolean(L, BK_scroll(cud->ctx, x, y, dx, dy, mods));
  return 1;
}

/* ctx:touch(id, phase, x, y [, time_ms [, mods]]): a touch screen contact (bui.TOUCH_*) */
static int l_ctx_touch(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int id = (int)luaL_checkinteger(L, 2);
  int phase = (int)luaL_checkinteger(L, 3);
  float x = (float)luaL_checknumber(L, 4);
  float y = (float)luaL_checknumber(L, 5);
  double time_ms = luaL_optnumber(L, 6, 0.0);
  int mods = (int)luaL_optinteger(L, 7, 0);
  lua_pushboolean(L, BK_touch(cud->ctx, id, phase, x, y, time_ms, mods));
  return 1;
}

/* ctx:magnify / ctx:rotate(x, y, amount [, mods]): a trackpad pinch or turn about x, y */
static int ctx_gesture(lua_State *L, int (*call)(BKContext *, int, int, float, int)) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  float amount = (float)luaL_checknumber(L, 4);
  int mods = (int)luaL_optinteger(L, 5, 0);
  lua_pushboolean(L, call(cud->ctx, x, y, amount, mods));
  return 1;
}

static int l_ctx_magnify(lua_State *L) { return ctx_gesture(L, BK_magnify); }
static int l_ctx_rotate(lua_State *L) { return ctx_gesture(L, BK_rotate); }

static int l_ctx_key(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  const char *text = luaL_checkstring(L, 2);
  const char *keysym = luaL_optstring(L, 3, "");
  int mods = (int)luaL_optinteger(L, 4, 0);
  lua_pushboolean(L, BK_key(cud->ctx, text, keysym, mods));
  return 1;
}

static int l_ctx_key_release(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  const char *keysym = luaL_checkstring(L, 2);
  int mods = (int)luaL_optinteger(L, 3, 0);
  lua_pushboolean(L, BK_key_release(cud->ctx, keysym, mods));
  return 1;
}

static int l_ctx_button(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  int button = (int)luaL_checkinteger(L, 4);
  int release = (int)luaL_checkinteger(L, 5);
  int mods = (int)luaL_optinteger(L, 6, 0);
  lua_pushboolean(L, BK_button(cud->ctx, x, y, button, release, mods));
  return 1;
}

static int l_ctx_context_menu(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int x = (int)luaL_checkinteger(L, 2);
  int y = (int)luaL_checkinteger(L, 3);
  int mods = (int)luaL_optinteger(L, 4, 0);
  lua_pushboolean(L, BK_context_menu(cud->ctx, x, y, mods));
  return 1;
}

static int l_ctx_timer(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (cud->ctx) BK_timer(cud->ctx, (int)luaL_checkinteger(L, 2));
  return 0;
}

/* Hotkey ref: BK_bind retains it and BK_context_free releases it, so the
 * registry ref's lifetime is owned by the engine (as in the Python
 * binding, which hands the callable straight to BK_bind). */
static int l_ctx_bind(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  const char *combo = luaL_checkstring(L, 2);
  luaL_checktype(L, 3, LUA_TFUNCTION);
  lua_pushvalue(L, 3);
  int ref = luaL_ref(L, LUA_REGISTRYINDEX);
  BK_bind(cud->ctx, combo, (void *)(intptr_t)ref);
  return 0;
}

static int l_ctx_close_popups(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (cud->ctx) BK_close_popups(cud->ctx);
  return 0;
}

/* ------------------------------------------------------------------ */
/* Context map (BKContext* <-> userdata, so node:ctx() finds the one  */
/* the script made)                                                   */
/* ------------------------------------------------------------------ */

void luabui_map_ctx(lua_State *L, BKContext *ctx, int ud_idx) {
  lua_getfield(L, LUA_REGISTRYINDEX, LUABUI_CTX_MAP);
  lua_pushlightuserdata(L, ctx);
  lua_pushvalue(L, ud_idx < 0 ? ud_idx - 2 : ud_idx);
  lua_rawset(L, -3);
  lua_pop(L, 1);
}

int luabui_lookup_ctx(lua_State *L, BKContext *ctx) {
  int top = lua_gettop(L);
  lua_getfield(L, LUA_REGISTRYINDEX, LUABUI_CTX_MAP);
  lua_pushlightuserdata(L, ctx);
  lua_rawget(L, -2);
  if (lua_isnil(L, -1)) {
    lua_settop(L, top);
    return 0;
  }
  lua_remove(L, -2); /* pop map table, keep userdata */
  return 1;
}

void luabui_unmap_ctx(lua_State *L, BKContext *ctx) {
  lua_getfield(L, LUA_REGISTRYINDEX, LUABUI_CTX_MAP);
  lua_pushlightuserdata(L, ctx);
  lua_pushnil(L);
  lua_rawset(L, -3);
  lua_pop(L, 1);
}

static int l_ctx_focus(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  return luabui_push_node(L, BK_focus(cud->ctx));
}

static int l_ctx_hover(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  return luabui_push_node(L, BK_hover(cud->ctx));
}

static int l_ctx_hit(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  return luabui_push_node(L, BK_hit_at(cud->ctx, (int)luaL_checkinteger(L, 2),
                                (int)luaL_checkinteger(L, 3)));
}

static int l_ctx_cursor(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushinteger(L, cud->ctx ? BK_cursor(cud->ctx) : 0);
  return 1;
}

static int l_ctx_focus_node(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  if (lua_isnil(L, 2)) {
    BK_focus_node(cud->ctx, NULL);
  } else {
    luabui_Node *ud = CHECK_NODE(L, 2);
    BK_focus_node(cud->ctx, ud->node);
  }
  return 0;
}

static int l_ctx_popup_owner(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int i = (int)luaL_checkinteger(L, 2);
  if (i < 0) i = BK_popup_count(cud->ctx) + i;
  return luabui_push_node(L, BK_popup_owner(cud->ctx, i));
}

static int l_ctx_menu_rows(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int i = (int)luaL_checkinteger(L, 2);
  if (i < 0) i = BK_popup_count(cud->ctx) + i;
  BKNode *p = BK_popup(cud->ctx, i);
  if (!p) { lua_pushnil(L); return 1; }
  int n = BK_menu_row_count(p);
  lua_createtable(L, n, 0);
  for (int k = 0; k < n; k++) {
    int r[4];
    BK_menu_row_rect(p, k, r);
    lua_createtable(L, 0, 5);
    lua_pushstring(L, BK_menu_row_text(p, k)); lua_setfield(L, -2, "text");
    lua_pushinteger(L, r[0]); lua_setfield(L, -2, "x");
    lua_pushinteger(L, r[1]); lua_setfield(L, -2, "y");
    lua_pushinteger(L, r[2]); lua_setfield(L, -2, "w");
    lua_pushinteger(L, r[3]); lua_setfield(L, -2, "h");
    lua_rawseti(L, -2, k + 1);
  }
  return 1;
}

static int l_ctx_picker_part(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  const char *name = luaL_checkstring(L, 2);
  int i = (int)luaL_optinteger(L, 3, -1);
  if (i < 0) i = BK_popup_count(cud->ctx) + i;
  BKNode *p = BK_popup(cud->ctx, i);
  if (!p) return 0;
  return luabui_push_node(L, BK_picker_part(p, name));
}

static int l_ctx_modal(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushboolean(L, cud->ctx ? BK_modal_active(cud->ctx) : 0);
  return 1;
}

static int l_ctx_tooltip(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushboolean(L, cud->ctx ? BK_tooltip_visible(cud->ctx) : 0);
  return 1;
}

static int l_ctx_undo(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushboolean(L, cud->ctx ? BK_undo(cud->ctx) : 0);
  return 1;
}

static int l_ctx_redo(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushboolean(L, cud->ctx ? BK_redo(cud->ctx) : 0);
  return 1;
}

static int l_ctx_undo_depth(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  int redo = 0;
  int undo = cud->ctx ? BK_undo_depth(cud->ctx, &redo) : 0;
  lua_pushinteger(L, undo);
  lua_pushinteger(L, redo);
  return 2;
}

static int l_ctx_animating(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushboolean(L, cud->ctx ? BK_animating(cud->ctx) : 0);
  return 1;
}

static int l_ctx_clipboard_get(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  char *text = BK_clipboard_get(cud->ctx);
  lua_pushstring(L, text ? text : "");
  free(text);
  return 1;
}

static int l_ctx_clipboard_set(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (cud->ctx) BK_clipboard_set(cud->ctx, luaL_checkstring(L, 2));
  return 0;
}

static int l_ctx_set_pointer(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (cud->ctx) BK_set_pointer(cud->ctx, (int)luaL_checkinteger(L, 2), (int)luaL_checkinteger(L, 3));
  return 0;
}

/* ctx:configure(w, h): the window is now w x h: lays out and reports the geometry
 * (on_motion/BK_EV_CONFIGURE) without drawing. Returns true when the size changed. */
static int l_ctx_configure(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  int w = (int)luaL_checkinteger(L, 2);
  int h = (int)luaL_checkinteger(L, 3);
  lua_pushboolean(L, cud->ctx ? BK_configure(cud->ctx, w, h) : 0);
  return 1;
}

/* ctx:ime_event(type, table): forward a platform composition event.
 * table: {result = "", composite = "", cursor_pos = -1, sel_start = -1, sel_end = -1} */
static int l_ctx_ime_event(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int type = (int)luaL_checkinteger(L, 2);
  luaL_checktype(L, 3, LUA_TTABLE);
  BKImeEvent e;
  memset(&e, 0, sizeof(e));
  lua_getfield(L, 3, "result");
  e.result = lua_tostring(L, -1);
  lua_pop(L, 1);
  lua_getfield(L, 3, "composite");
  e.composite = lua_tostring(L, -1);
  lua_pop(L, 1);
  lua_getfield(L, 3, "cursor_pos");
  e.cursor_pos = (int)luaL_optinteger(L, -1, -1);
  lua_pop(L, 1);
  lua_getfield(L, 3, "sel_start");
  e.sel_start = (int)luaL_optinteger(L, -1, -1);
  lua_pop(L, 1);
  lua_getfield(L, 3, "sel_end");
  e.sel_end = (int)luaL_optinteger(L, -1, -1);
  lua_pop(L, 1);
  lua_pushboolean(L, BK_ime_event(cud->ctx, type, &e));
  return 1;
}

/* ctx:ime_state(): {enabled, restart, x, y}, or nil when nothing changed since the last call. */
static int l_ctx_ime_state(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  BKImeState st;
  memset(&st, 0, sizeof(st));
  if (!BK_ime_state(cud->ctx, &st)) { lua_pushnil(L); return 1; }
  lua_createtable(L, 0, 4);
  lua_pushboolean(L, st.enabled); lua_setfield(L, -2, "enabled");
  lua_pushboolean(L, st.restart); lua_setfield(L, -2, "restart");
  lua_pushinteger(L, st.x);       lua_setfield(L, -2, "x");
  lua_pushinteger(L, st.y);       lua_setfield(L, -2, "y");
  return 1;
}

static int l_ctx_ime_composing(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushboolean(L, cud->ctx ? BK_ime_composing(cud->ctx) : 0);
  return 1;
}

static int l_ctx_popup_count(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  lua_pushinteger(L, cud->ctx ? BK_popup_count(cud->ctx) : 0);
  return 1;
}

static int l_ctx_popup(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  int i = (int)luaL_checkinteger(L, 2);
  if (i < 0) i = BK_popup_count(cud->ctx) + i;
  return luabui_push_node(L, BK_popup(cud->ctx, i));
}

static int l_ctx_open_menu(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  BKNode *owner = NULL;
  if (!lua_isnil(L, 2)) {
    luabui_Node *oud = CHECK_NODE(L, 2);
    if (oud->node) owner = oud->node;
  }
  BKMenuSpec *specs;
  int n = luabui_build_menuspec(L, 3, &specs);
  const char *title = luaL_optstring(L, 4, NULL);
  int ax = (int)luaL_optinteger(L, 5, -100000);
  int ay = (int)luaL_optinteger(L, 6, -100000);
  if (specs) BK_open_menu(cud->ctx, owner, specs, n, title, ax, ay);
  return 0;
}

static int l_ctx_open_pie(lua_State *L) {
  luabui_Context *cud = CHECK_CTX(L, 1);
  if (!cud->ctx) return 0;
  BKMenuSpec *specs;
  int n = luabui_build_menuspec(L, 2, &specs);
  const char *title = luaL_optstring(L, 3, NULL);
  int ax = (int)luaL_optinteger(L, 4, -100000);
  int ay = (int)luaL_optinteger(L, 5, -100000);
  if (specs) BK_open_pie(cud->ctx, specs, n, title, ax, ay);
  return 0;
}

/* Invalidate the Lua wrappers of the nodes BK_context_free is about to
 * free: the open popups (menus, pies, pickers) and their internal parts.
 * Every other node — the root and its whole tree — outlives the context
 * (Lua / the host owns them) and must stay usable after ctx:free().  The
 * popover panel's body is borrowed from its owner, so the panel's kids
 * are not ours to free and their wrappers stay valid. */
static void nullify_popup_subtree(lua_State *L, BKNode *n, int depth) {
  if (luabui_lookup_node(L, n)) {
    luabui_Node *ud = (luabui_Node *)lua_touserdata(L, -1);
    if (ud && luaL_testudata(L, -1, LUABUI_NODE_MT)) ud->node = NULL;
    lua_pop(L, 1);
  }
  if (depth >= 32 || n->cls == &bk_cls_popover_panel) return;
  for (int i = 0; i < n->nkids; i++) nullify_popup_subtree(L, n->kids[i], depth + 1);
}

static void nullify_ctx_nodes(lua_State *L, BKContext *ctx) {
  for (int i = 0; i < ctx->npopups; i++) nullify_popup_subtree(L, ctx->popups[i], 0);
}

/* ctx:free() and the collector: the context (bind and menu refs go through the hooks), then
 * the raster it rendered into. */
static void ctx_release(lua_State *L, luabui_Context *cud) {
  if (cud->ctx) {
    nullify_ctx_nodes(L, cud->ctx);
    luabui_unmap_ctx(L, cud->ctx);
    BK_context_free(cud->ctx);
    cud->ctx = NULL;
  }
  if (cud->raster) {
    BUI_raster_free(cud->raster);
    cud->raster = NULL;
  }
}

static int l_ctx_free(lua_State *L) {
  ctx_release(L, CHECK_CTX(L, 1));
  return 0;
}

static int l_ctx_gc(lua_State *L) {
  ctx_release(L, (luabui_Context *)luaL_checkudata(L, 1, LUABUI_CONTEXT_MT));
  return 0;
}

static int l_ctx_tostring(lua_State *L) {
  luabui_Context *cud = (luabui_Context *)luaL_checkudata(L, 1, LUABUI_CONTEXT_MT);
  lua_pushfstring(L, "bui.Context (%p)", (void *)(cud->ctx));
  return 1;
}

/* ------------------------------------------------------------------ */
/* Registration                                                       */
/* ------------------------------------------------------------------ */

static const luaL_Reg ctx_methods[] = {
  {"set_header",    l_ctx_set_header},
  {"root",          l_ctx_root},
  {"render",        l_ctx_render},
  {"gpu_attach",    l_ctx_gpu_attach},
  {"gpu_api",       l_ctx_gpu_api},
  {"gpu_release",   l_ctx_gpu_release},
  {"needs_render",  l_ctx_needs_render},
  {"press",         l_ctx_press},
  {"release",       l_ctx_release},
  {"motion",        l_ctx_motion},
  {"wheel",         l_ctx_wheel},
  {"scroll",        l_ctx_scroll},
  {"touch",         l_ctx_touch},
  {"magnify",       l_ctx_magnify},
  {"rotate",        l_ctx_rotate},
  {"key",           l_ctx_key},
  {"key_release",   l_ctx_key_release},
  {"button",        l_ctx_button},
  {"context_menu",  l_ctx_context_menu},
  {"timer",         l_ctx_timer},
  {"bind",          l_ctx_bind},
  {"close_popups",  l_ctx_close_popups},
  {"focus",         l_ctx_focus},
  {"focus_node",    l_ctx_focus_node},
  {"hover",         l_ctx_hover},
  {"hit",           l_ctx_hit},
  {"cursor",        l_ctx_cursor},
  {"set_pointer",   l_ctx_set_pointer},
  {"configure",     l_ctx_configure},
  {"ime_event",     l_ctx_ime_event},
  {"ime_state",     l_ctx_ime_state},
  {"ime_composing", l_ctx_ime_composing},
  {"modal",         l_ctx_modal},
  {"tooltip",       l_ctx_tooltip},
  {"undo",          l_ctx_undo},
  {"redo",          l_ctx_redo},
  {"undo_depth",    l_ctx_undo_depth},
  {"animating",     l_ctx_animating},
  {"clipboard_get", l_ctx_clipboard_get},
  {"clipboard_set", l_ctx_clipboard_set},
  {"popup_count",   l_ctx_popup_count},
  {"popup",         l_ctx_popup},
  {"popup_owner",   l_ctx_popup_owner},
  {"menu_rows",     l_ctx_menu_rows},
  {"picker_part",   l_ctx_picker_part},
  {"open_menu",     l_ctx_open_menu},
  {"open_pie",      l_ctx_open_pie},
  {"free",          l_ctx_free},
  {"__gc",          l_ctx_gc},
  {"__tostring",    l_ctx_tostring},
  {NULL, NULL}
};

void luabui_register_context(lua_State *L) {
  luaL_newmetatable(L, LUABUI_CONTEXT_MT);
  luaL_setfuncs(L, ctx_methods, 0);
  lua_pushvalue(L, -1);
  lua_setfield(L, -2, "__index");
  lua_pop(L, 1);
}
