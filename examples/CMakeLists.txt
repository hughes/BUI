# BUI examples.
# SPDX-License-Identifier: GPL-2.0-or-later

# Renders a showcase scene through the GPU sink into an SVG file. Works with
# the null backend, no window system needed.
add_executable(bui_svg_demo svg_demo.c)
target_link_libraries(bui_svg_demo PRIVATE bui_api bui_gpu)

# The C kit from C: nodes, geometry, events, native window (docs/c-api.md).
add_executable(bui_kit_hello kit_hello.c)
target_link_libraries(bui_kit_hello PRIVATE bui::kit)

# Native kit embedded in a host-owned Vulkan frame. Offscreen, no engine/window dependency.
if(WIN32 AND BUI_GPU AND BUI_GPU_VULKAN)
  find_package(Vulkan REQUIRED)
  find_program(BUI_GLSLC glslc HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)
  set(_present_shaders)
  foreach(stage vert frag)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/vulkan_present.${stage}.inc")
    add_custom_command(OUTPUT "${output}"
      COMMAND "${BUI_GLSLC}" --target-env=vulkan1.1 -O -mfmt=c
              "${CMAKE_CURRENT_SOURCE_DIR}/vulkan_present.${stage}" -o "${output}"
      DEPENDS "vulkan_present.${stage}" VERBATIM)
    list(APPEND _present_shaders "${output}")
  endforeach()
  add_executable(bui_vulkan_host vulkan_host.c ${_present_shaders})
  target_include_directories(bui_vulkan_host PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(bui_vulkan_host PRIVATE bui::kit Vulkan::Vulkan)
endif()

# The website's screenshot apps (examples/site/; tools/gen_doc_images.py --site):
# a modifier stack from C, and a scene inspector in Dear ImGui (C++). Both take
# --screenshot out.png (off-screen, BUI_THEME and BUI_UI_SCALE apply).
add_executable(bui_site_kit_app site/kit_modifiers.c)
target_link_libraries(bui_site_kit_app PRIVATE bui::kit)
if(TARGET bui_imgui)
  add_executable(bui_site_imgui site/imgui_inspector.cpp)
  target_link_libraries(bui_site_imgui PRIVATE bui::imgui)
endif()
