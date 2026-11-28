-- Selection and actual headless GPU render/readback. An argument forbids fallback.
-- SPDX-License-Identifier: GPL-2.0-or-later
local bui = require("bui")
assert(bui.GPU_API_VULKAN == 4)
assert(not pcall(bui.set_gpu_api, -1), "invalid API accepted")
local root = bui.Node("column")
local button = bui.Node("button")
button:set("text", "GPU")
root:add(button)
local context = bui.Context(root)
assert(context:gpu_api() == bui.GPU_API_DEFAULT)
context:gpu_release() -- no headless raster has been allocated yet
assert(context:gpu_api() == bui.GPU_API_DEFAULT)
assert(not pcall(function() context:gpu_attach() end), "attach before render must report an error")
context:render(64, 48, 1)
local expected = arg[1] and tonumber(arg[1])
if expected then
  bui.set_gpu_api(expected)
  assert(bui.gpu_api() == expected)
  assert(context:gpu_attach(), "GPU attachment failed")
  assert(context:gpu_api() == expected, "unexpected GPU fallback")
end
local pixels, _, w, h = context:render(64, 48, 1)
assert(w == 64 and h == 48 and #pixels == w * h * 4)
local varied = false
for i = 5, #pixels, 4 do
  varied = varied or pixels:sub(i, i + 3) ~= pixels:sub(1, 4)
end
assert(varied, "widget render/readback must contain distinct pixels")
if expected then assert(context:gpu_api() == expected, "readback changed backend") end
context:gpu_release()
assert(context:gpu_api() == bui.GPU_API_DEFAULT)
context:free()
assert(context:gpu_api() == bui.GPU_API_DEFAULT)
context:gpu_release() -- freed context methods remain safe, as in the other context tests
assert(not pcall(function() context:gpu_attach() end), "attach after free must report an error")
root:free()
bui.set_gpu_api(bui.GPU_API_DEFAULT)
print("Lua GPU selection/render/readback passed", expected or "CPU")
