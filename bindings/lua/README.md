# bui-lua — Lua 5.4 Host for the BUI Toolkit

Standalone executable that embeds Lua 5.4 and exposes BUI's full retained-mode UI
toolkit as a native Lua module.

## Build

```sh
cmake -S . -B build -DBUI_BUILD_LUA_BINDINGS=ON
cmake --build build --target bui-lua
```

The binary is `build/bindings/lua/bui-lua`.

### Windows Vulkan source build

Vulkan is experimental and opt-in. With the Vulkan SDK installed and `VULKAN_SDK`
set, run from the repository root:

```powershell
cmake -S . -B build-vulkan -DBUI_GPU=ON -DBUI_GPU_VULKAN=ON -DBUI_BUILD_LUA_BINDINGS=ON
cmake --build build-vulkan --config Release --target bui-lua
$env:BUI_GPU_API = "vulkan"
ctest --test-dir build-vulkan -C Release -R '^bui_lua_gpu_vulkan$' --output-on-failure
```

The test requires actual Vulkan attachment and a widget render/readback; fallback
fails. `bui_lua_gpu` is the corresponding CPU test. For a direct run, pass
`bindings/lua/tests/test_gpu.lua 4` to the built `bui-lua` executable.

`bui.set_gpu_api(bui.GPU_API_VULKAN)` selects new devices; `bui.gpu_api()` reports
the effective choice, with `BUI_GPU_API` taking precedence. Native windows still
enable acceleration with `win:set_gpu(true)` or `bui.set_gpu_default(true)`.
For headless rendering, call `ctx:render(w, h, 1)` once to allocate its raster,
then `ctx:gpu_attach()` and require `ctx:gpu_api() == bui.GPU_API_VULKAN` before
rendering again. `ctx:gpu_release()` returns it to CPU rendering. A successful
attachment alone does not prove the selected backend survived fallback.

An environment selector cannot add Vulkan to an existing binary. Normal widgets,
text and images use build-time shaders; custom GPU effects additionally require
`shaderc_shared.dll` to be available to the Windows DLL loader.

## Install with LuaRocks

```sh
luarocks install blenderui     # Lua 5.4; needs CMake and a C and C++20 compiler
lua -e 'local bui = require("bui"); print(bui.KIT_VERSION)'
```

On Linux it also needs the X11 development headers (`libx11-dev` on Debian and Ubuntu, `libX11-devel` on Fedora):
without them the kit has no native windows and `bui.Window` returns `nil`.
The rock builds the C kit and the loadable module (`_bui`) from the release tag and installs it with the
`bui.lua` wrapper. From a checkout: `luarocks make bindings/lua/blenderui-<version>-1.rockspec`.
(The CMake option `BUI_LUA_ROCK=ON` is what the rockspec sets: the module only, against the Lua that runs it.)

## Usage

### Script mode
```sh
./bui-lua app.lua          # run a Lua script
./bui-lua --headless test.lua  # run without a display
./bui-lua -e "print('hi')" # inline evaluation
```

### REPL mode
```sh
./bui-lua                  # interactive prompt
```
Type Lua expressions at the `bui>` prompt. Multi-line input is supported.
Call `bui.run()` to enter the BUI event loop (blocks until all windows close).

## API Overview

```lua
local bui = require("bui")

-- Node tree
local root = bui.Node("frame")       -- or: column, row, grid, box, panel, scroll
root:set("padding", 8)

local btn = bui.Node("button")       -- also: label, slider, toggle, checkbox, text,
btn:set("text", "Click me")          --   number, dropdown, progress, separator, image
btn:on(bui.EV_CLICK, function(self)  -- events: EV_CHANGE, EV_CLICK, EV_PRESS, EV_KEY...
    print("clicked!")
end)
root:add(btn)
btn:geom(bui.GEOM_PACK, {fill = 1})  -- geometry: pack, grid, place

-- Context + Window
local ctx = bui.Context(root)
local win = bui.Window(ctx, "Title", 320, 240)
win:show()
bui.run()  -- enter event loop (blocks)

-- Input forwarding (headless mode)
ctx:press(100, 50, 0)
ctx:release(100, 50, 0)
ctx:key("a", "a", 0)
```

## Constants

| Group | Prefix | Examples |
|-------|--------|---------|
| Events | `EV_` | `EV_CLICK`, `EV_CHANGE`, `EV_CALL`, `EV_KEY`, `EV_WHEEL`, `EV_AREA`, `EV_MOVE`, `EV_RESIZE` |
| Screen areas | `AREA_` | `AREA_NEW`, `AREA_CLOSE`, `AREA_WINDOW` |
| Custom nodes | `CUSTOM_` | `CUSTOM_PRESS`, `CUSTOM_MOTION`, `CUSTOM_KEY`, `CUSTOM_FOCUS` |
| Cursors | `CURSOR_` | `CURSOR_DEFAULT`, `CURSOR_HAND`, `CURSOR_TEXT`, `CURSOR_EW` |
| Geometry | `GEOM_`, `ANCHOR_` | `GEOM_PACK`, `GEOM_GRID`, `GEOM_PLACE`, `ANCHOR_N`, `ANCHOR_E` |
| Modifiers | `MOD_` | `MOD_SHIFT`, `MOD_CTRL`, `MOD_ALT` |
| Image formats | `IMAGE_` | `IMAGE_PNG`, `IMAGE_JPEG`, `IMAGE_WEBP`, `IMAGE_SVG`, `IMAGE_QOI` |
| Object-fit | `FIT_` | `FIT_FILL`, `FIT_CONTAIN`, `FIT_COVER` |
| Widget types | `WIDGET_` | `WIDGET_BUTTON`, `WIDGET_SLIDER`, `WIDGET_LABEL`, `WIDGET_TAB` |
| Widget states | `WS_` | `WS_HOVER`, `WS_PRESSED`, `WS_SELECTED`, `WS_OPEN`, `WS_MIXED` |
| Video states | `VIDEO_` | `VIDEO_PLAYING`, `VIDEO_PAUSED`, `VIDEO_ENDED` |
| Canvas items | `ITEM_` | `ITEM_RECT`, `ITEM_OVAL`, `ITEM_LINE`, `ITEM_TEXT`, `ITEM_EFFECT` |
| Text flags | `FONT_` | `FONT_BOLD`, `FONT_ITALIC`, `FONT_UNDERLINE` |
| IME | `IME_` | `IME_COMPOSITION_START`, `IME_COMPOSITION`, `IME_COMPOSITION_END` |

## Node types

`frame`, `column`, `row`, `grid`, `box`, `panel`, `tabs`, `sidetabs`, `scroll`,
`label`, `separator`, `progress`, `button`, `toggle`, `checkbox`, `decorator`,
`text`, `search`, `hotkey`, `number`, `slider`, `dropdown`, `enum`, `swatch`,
`popover`, `menubutton`, `menubar`, `image`, `video`, `textarea`, `custom`,
`canvas`, `list`, `tree`, `gridview`, `ramp`, `curve`, `normal`, `histogram`,
`radio`, `meter`, `filebrowser`, `screen`, `area`, `areaheader`, `sidebar`

`node:set` returns false for a key or value the node refuses.

## Screens, areas and regions

Blender's editor layout: a `screen` of `area`s the user resizes by dragging the edges between
them, splits, joins and docks by dragging a corner, maximizes with Ctrl+Space. An area's children
are its regions (`areaheader`, `sidebar`, or any node with a `region` property: `toolbar`,
`footer`, `hud` ...) and one main view.

```lua
local screen = bui.Node("screen")
local view = bui.Node("area")
view:set("editor", "3D Viewport")
screen:add(view)                          -- the first area fills the screen
local props = view:split("v", 0.75)       -- the right quarter (nil when too small)
props:dock(view, "left", 0.3)             -- "left", "right", "top", "bottom", "center"
-- also: area:join(other), area:swap(other), area:close(); area:set("full", "maximized")
screen:on(bui.EV_AREA, function(self, index, what)
  if what == bui.AREA_NEW then fill(self:child(index)) end   -- areas the user makes
end)
local side = bui.Node("sidebar")
side:set("size", 280)                     -- also: hidden, side, overlap, resizable, maxsize
side:set("hotkey", "n")
side:on(bui.EV_RESIZE, function(self, size, hidden) end)
local saved = screen:get("layout")        -- JSON; screen:set("layout", saved) restores
```

A closed area's wrapper becomes stale (`node:type()` returns `"(freed)"`).

## Menus

Menu items are plain tables, matching the Python binding's `MenuItem`:

```lua
mb = bui.Node("menubutton")
mb:set("text", "File")
mb:set_menus({
  {text = "New", icon = "FILE_NEW", fn = new_file},           -- icon: name or id
  {text = "Bold", checked = true, fn = toggle_bold},           -- checked/enabled: bool or number
  {text = "Save", shortcut = "Ctrl S", enabled = false},
  {text = "-"},                                                 -- separator
  {text = "Recent", sub = {                                    -- submenu
    {text = "doc1.blend", fn = open_recent},
  }},
})

-- A menubar builds one menubutton child per top-level item (like Python's MenuBar)
bar = bui.Node("menubar")
bar:set_menus({
  {text = "File", sub = {{text = "New", fn = new_file}, {text = "Quit", fn = quit}}},
  {text = "Edit", sub = {{text = "Undo", fn = undo}}},
})

-- Popup menus from code
ctx:open_menu(owner, {{text = "Cut", fn = cut}}, "Edit", 120, 90)
ctx:open_pie({{text = "W", fn = w}, {text = "E", fn = e}}, "Direction")
```

`fn` callbacks live in the Lua registry for exactly as long as the kit holds a
copy of the item (menu button, open popup, search filter) — they are released
automatically when the items are replaced or the node/context is freed.

## Canvas

A `canvas` node holds items drawn in paint order (Tk's Canvas, QPainter). Items
are plain tables; `canvas_set` inserts or replaces by `id`, `canvas_add` appends,
`canvas_put(i, item)` overwrites for a host that rebuilds the list every frame,
`canvas_truncate(n)` drops the rest, `canvas_delete(id)` (id < 0: all) and
`canvas_raise(id, to_top)` reorder, `canvas_count()` counts:

```lua
local cnv = bui.Node("canvas")
cnv:canvas_set{id = 1, type = bui.ITEM_RECT, coords = {4, 4, 120, 60},
               fill = {0.2, 0.4, 0.8, 1}, outline = {0, 0, 0, 1}, width = 2}
cnv:canvas_add{type = bui.ITEM_TEXT, coords = {10, 30}, text = "hello",
               size = 14, text_flags = bui.FONT_BOLD, anchor = bui.ANCHOR_W}
cnv:canvas_add{type = bui.ITEM_IMAGE, coords = {0, 0, 40, 40},
               src = "icon.png", fit = bui.FIT_CONTAIN}  -- or rgba/imbuf/video (borrowed)
```

`bui.effect_create(name, source, n_inputs, n_floats)` compiles an application
pixel shader (one portable `vec4 effect(vec2 p)` dialect) that an `ITEM_EFFECT`
canvas item runs on the GPU renderers, sampling its BUI-texture inputs and
reading `effect_floats` (the fallback `src`/`rgba`/`imbuf`/`video` draws where
the GPU cannot run it):

```lua
local id = bui.effect_create("wave", [[
  vec4 effect(vec2 p) {
    float k = sin((p.y + U[0]) * 0.1) * 0.5 + 0.5;
    return vec4(k, k * 0.5, 1.0 - k, 1.0);
  }
]], 0, 1)
cnv:canvas_set{id = 9, type = bui.ITEM_EFFECT, coords = {0, 0, 200, 80},
               effect = id, effect_floats = {time}, src = "wave_fallback.png"}
-- bui.effect_error(id) is the compile log; bui.effect_free(id) when done.
```

## Custom nodes

A `custom` node hands drawing and input to the script: `custom_set` takes
`{natural_w, natural_h}` and the callbacks `on_event(self, e)`, `on_frame(self)`,
`on_draw(self, raster, x, y, w, h)` and `on_free(self)`. The event table carries
`type` (`bui.CUSTOM_PRESS`, `..._RELEASE`, `..._MOTION`, `..._LEAVE`,
`..._WHEEL`, `..._KEY`, `..._KEYUP`, `..._FOCUS`, `..._BLUR`, `..._TOUCH`,
`..._MAGNIFY`, `..._ROTATE`), `x`, `y`, `button`, `mods`, `clicks`, `wheel_x`,
`wheel_y`, `text`, `keysym`, `touch_id`, `touch_phase`, `magnify` and `rotate`.
`node:custom_set_touch(bui.TOUCH_MODE_SCROLL / _POINTER / _RAW)` says what a
finger on the node does (RAW: every contact as `CUSTOM_TOUCH`).
`on_event` returns true when it used the event (keys it ignores reach the kit's
shortcuts). Draw with `bui.draw_widget(raster, spec)` — one of Blender's widgets,
the same drawing the kit's own nodes use (`bui.WIDGET_BUTTON`, `bui.WS_HOVER`,
`bui.CORNERS_ALL`, ...); `win:raster()` is the same handle.

```lua
local cn = bui.Node("custom")
cn:custom_set{
  natural_w = 120, natural_h = 40,
  on_event = function(self, e)
    if e.type == bui.CUSTOM_PRESS then print("pressed at", e.x, e.y); return true end
  end,
  on_draw = function(self, raster, x, y, w, h)
    bui.draw_widget(raster, {kind = bui.WIDGET_BUTTON, rect = {x, y, w, h},
                             state = bui.WS_HOVER, text = "mine"})
  end,
}
```

## Images, video and animation

`bui.image_decode(data)`, `bui.image_load(path)`, `bui.image_from_rgba(bytes, w, h)`
and `bui.image_from_argb(argb_string, w, h)` (what `imbuf:pixels()` returns) make
ImBufs. `imbuf:texture([frame])` puts a frame in a `BUI_texture` (for GPU effect
inputs; free with `bui.texture_free`), and `imbuf:texture_update(frame, tex)`
replaces one in place. `bui.Video(src)` plays; `video:set_listener(fn)` is called
on every state change with `(video, state)` and `video:texture(tex, max_w, max_h)`
is the current frame as a texture (calling it each frame keeps it playing).
`bui.Anim(bytes, max_w, max_h)` steps a GIF or animated WebP one frame at a time:

```lua
local anim = bui.Anim(gif_bytes, 128, 128)
local w, h, loops, frames = anim:info()
local ib, delay_ms = anim:next()   -- nil at the end
```

## Beyond the widgets

- `bui.set_font_size(points)` / `bui.font_size()`, `bui.set_text_shadow(on)` /
  `bui.text_shadow()`, `bui.text_width("Hello")` in pixels.
- `bui.theme_mode()`, `bui.theme_generation()` (rises with every theme change),
  `bui.theme_ignored()`, and a theme's **own keys** (colors and numbers BUI has
  no field for) read back with `bui.theme_color(key)` / `bui.theme_value(key)`.
- `bui.file_dialog{title, mode, dir, file, filters, multiple}` runs Blender's
  File Browser in its own native window until answered and returns the chosen
  paths (empty when cancelled).
- `bui.recent_searches_enable/clear/load/save` rank menu search with Blender's
  recent searches.
- IME: `ctx:ime_event(kind, {result, composite, cursor_pos, sel_start, sel_end})`,
  `ctx:ime_state()` and `ctx:ime_composing()` — Blender's composition model for
  a CJK keyboard.
- `ctx:configure(w, h)` lays out and reports the geometry before the first draw
  at a new size; `node:ctx()` finds the context a node is shown in.
- Waking the loop from other threads: `bui.wake_init(fn)` (fn runs on the loop's
  thread), `bui.wake()`, `bui.set_keep_alive(on)`, and `bui.set_stop_check(fn)`
  which `bui.run()` polls after every message.
- Windows: `win:on_focus(fn)` (fn(win, active)) and `win:on_timer(fn)`
  (fn(win, id)) complete `on_close` / `on_frame`.

## Animation (`bui.gsap`, `bui.motion`)

GSAP's and Motion's APIs on the kit's animation engine (`kit/include/BUI_anim.h`), the
same engine every BUI language uses. A call's tables are read once, into the engine; a
frame runs no Lua unless a callback such as `onUpdate` was given.

```lua
local gsap, motion = bui.gsap, bui.motion

-- GSAP: to / from / fromTo / set; targets are a node or a list of nodes
local t = gsap.to(slider, {value = 80, duration = 0.6, ease = "power2.out",
                           repeat_ = 1, yoyo = true, onComplete = function() print("done") end})
gsap.from(progress, {factor = 0, duration = 1})
gsap.fromTo(frame, {backgroundColor = "#202020"}, {backgroundColor = "#4772b3"})
gsap.set(swatch, {color = {1, 0.5, 0, 1}})
gsap.to({a, b, c}, {value = 100, stagger = {each = 0.1, from = "center"}})
t:pause(); t:resume(); t:reverse(); t:restart(); t:seek(0.3); t:progress(0.5)
t:timeScale(2); t:kill(); t:isActive(); t:paused(true); t:reversed()

-- timelines: GSAP's position parameter, labels, calls, defaults
local tl = gsap.timeline({defaults = {duration = 0.5, ease = "none"}, repeat_ = 1})
tl:to(a, {value = 100}):to(b, {value = 100}, "<0.2"):addLabel("mid")
  :to(c, {value = 50}, "mid+=0.25"):call(print, {"halfway"}, "mid")

-- Motion: keyframes, times, per-segment eases, springs, stagger
motion.animate(slider, {value = {0, 100, 40}}, {duration = 1, times = {0, 0.3, 1}})
motion.animate(slider, {value = 75}, {type = "spring", stiffness = 300, damping = 20})
motion.animate(items, {value = 1}, {delay = motion.stagger(0.05, {from = "last"})})

gsap.delayedCall(1, fn); gsap.killTweensOf(slider, "value")
gsap.registerEase("myEase", {0.2, 0.8, 0.4, 1}); gsap.parseEase("back.out(2)")(0.5)
```

- **Properties**: `value`, `color`, `backgroundColor` (a frame's `bg`) and the numbers
  `node:get` reads (`factor`, `min`, `max`, `height`, `padding`, `scroll`, ...). Kit widgets
  have no draw transforms or opacity, so `x`, `y`, `scale`, `rotate`, `opacity` are errors.
- **Values**: numbers, strings (`"+=30"`, `"50%"`, `"#ff8800"`, `"rgb(255 128 0)"`),
  colors as `{r, g, b[, a]}`, and arrays for keyframes.
- **Options** (GSAP's camelCase or snake_case; `repeat_` or `["repeat"]` for Lua's keyword):
  `duration`, `delay`, `repeat`, `repeatDelay`, `repeatType`, `yoyo`, `timeScale`, `paused`,
  `reversed`, `ease` (every GSAP, Motion, CSS and Blender name, or `{x1, y1, x2, y2}`),
  `overwrite`, `immediateRender`, `stagger`, `times`, `type` (`tween`, `spring`, `inertia`),
  the spring's `stiffness`, `damping`, `mass`, `velocity`, `bounce`, `visualDuration`,
  `restDelta`, `restSpeed`, inertia's `power`, `timeConstant`, `min`, `max`, and the
  callbacks `onStart`, `onUpdate`, `onComplete`, `onRepeat`, `onReverseComplete`,
  `onInterrupt`.
- **Errors at the call**: an unknown ease, property or option, a value of the wrong kind,
  a freed node: each is a Lua error naming it.
- **Callbacks** live in the registry for exactly as long as their motion: a tween whose
  handle is collected plays on, and lets go of its callbacks when it is done.
- **Clock**: the kit ticks animations in its frames. A host with its own clock (or a
  headless test) calls `gsap.ticker.useHostClock(true)` and `gsap.ticker.tick(seconds)`.

## Examples

```sh
./bui-lua bindings/lua/examples/hello.lua         # minimal button (entry point)
./bui-lua bindings/lua/examples/split.lua         # Blender's screen: areas to resize, split,
                                                   #   join and dock; sidebars (N)
./bui-lua bindings/lua/examples/counter.lua       # counter with increment/decrement/reset
./bui-lua bindings/lua/examples/todos.lua         # todo list manager
./bui-lua bindings/lua/examples/gallery.lua       # widget gallery (button, toggle, checkbox,
                                                   #   text, search, number, slider, dropdown,
                                                   #   progress, label)
./bui-lua bindings/lua/examples/forms.lua          # full form controls (ALL widget types:
                                                   #   button, toggle, checkbox, text, search,
                                                   #   hotkey, number, slider, dropdown, enum,
                                                   #   radio, swatch, progress, meter, color,
                                                   #   decorator)
./bui-lua bindings/lua/examples/dashboard.lua     # render-farm dashboard with tabs, panels,
                                                   #   progress bars, node status, settings
./bui-lua bindings/lua/examples/anim.lua           # pump-driven animation loop (progress,
                                                   #   color cycling, wave slider, frame
                                                   #   counter)
./bui-lua bindings/lua/examples/lua_table_editor.lua  # full-featured interactive Lua table
                                                       # editor (tree view, type-aware editing,
                                                       # collapsible panel, undo/redo,
                                                       # search/filter, export, metatable
                                                       # display, Ctrl+Z / Ctrl+Shift+Z)
 ./bui-lua bindings/lua/examples/ph_nutrients.lua      # soil pH / nutrient availability chart
                                                        # (canvas-drawn pH scale, nutrient
                                                        # availability bands, two overlapping
                                                        # curves, redraws on window resize via
                                                        # EV_CONFIGURE, editable via number
                                                        # fields and sliders; a Table tab edits
                                                        # the same data as a Lua table — tree
                                                        # view, Apply, add/delete, undo/redo)
```
