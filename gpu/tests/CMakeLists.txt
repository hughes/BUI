# bui_gpu tests
# SPDX-License-Identifier: GPL-2.0-or-later

add_executable(bui_gpu_parity test_gpu_parity.c)
target_link_libraries(bui_gpu_parity PRIVATE bui_gpu)
if(NOT MSVC)
  target_link_libraries(bui_gpu_parity PRIVATE m)
endif()

add_test(NAME gpu_parity COMMAND bui_gpu_parity)

add_executable(bui_raster_alpha test_raster_alpha.c)
target_link_libraries(bui_raster_alpha PRIVATE bui_gpu)
add_test(NAME raster_alpha COMMAND bui_raster_alpha)

add_executable(bui_gpu_effect test_gpu_effect.c)
target_link_libraries(bui_gpu_effect PRIVATE bui_gpu)
if(NOT MSVC)
  target_link_libraries(bui_gpu_effect PRIVATE m)
endif()
add_test(NAME gpu_effect COMMAND bui_gpu_effect)

add_executable(bui_gpu_choice test_gpu_choice.c)
target_link_libraries(bui_gpu_choice PRIVATE bui_gpu)
add_test(NAME gpu_choice COMMAND bui_gpu_choice)

# Windows: the same GPU tests on Direct3D 12 (Direct3D 11 is the default). test_gpu_api.h fails a
# run whose device fell back to Direct3D 11.
if(WIN32)
  foreach(t gpu_parity raster_alpha gpu_effect)
    add_test(NAME ${t}_d3d12 COMMAND bui_${t})
    set_tests_properties(${t}_d3d12 PROPERTIES ENVIRONMENT "BUI_GPU_API=d3d12")
  endforeach()
endif()

# An explicit Vulkan run requires that backend; unavailable devices and fallback are failures.
if(WIN32 AND BUI_GPU AND BUI_GPU_VULKAN)
  add_executable(bui_vulkan_header test_vulkan_header.c)
  target_link_libraries(bui_vulkan_header PRIVATE bui::gpu)
  add_test(NAME vulkan_header COMMAND bui_vulkan_header)
  set(_vulkan_tests)
  foreach(t gpu_parity raster_alpha gpu_effect)
    add_test(NAME ${t}_vulkan COMMAND bui_${t})
    list(APPEND _vulkan_tests ${t}_vulkan)
  endforeach()
  find_file(BUI_SHADERC_DLL shaderc_shared.dll HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)
  add_custom_command(TARGET bui_gpu_effect POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BUI_SHADERC_DLL}"
            "$<TARGET_FILE_DIR:bui_gpu_effect>"
    VERBATIM)

  add_executable(bui_gpu_vulkan_lifecycle test_vulkan_lifecycle.c)
  target_link_libraries(bui_gpu_vulkan_lifecycle PRIVATE bui_gpu)
  add_test(NAME gpu_vulkan_lifecycle COMMAND bui_gpu_vulkan_lifecycle)
  list(APPEND _vulkan_tests gpu_vulkan_lifecycle)
  find_package(Vulkan REQUIRED)
  add_executable(bui_gpu_vulkan_host test_vulkan_host.c)
  target_link_libraries(bui_gpu_vulkan_host PRIVATE bui_gpu Vulkan::Vulkan)
  add_test(NAME gpu_vulkan_host COMMAND bui_gpu_vulkan_host)
  list(APPEND _vulkan_tests gpu_vulkan_host)
  foreach(t bui_window_smoke bui_gpu_start_test)
    add_test(NAME ${t}_vulkan COMMAND $<TARGET_FILE:${t}>)
    list(APPEND _vulkan_tests ${t}_vulkan)
  endforeach()
  if(BUI_BUILD_EXAMPLES)
    add_test(NAME vulkan_host_example
      COMMAND $<TARGET_FILE:bui_vulkan_host> "${CMAKE_CURRENT_BINARY_DIR}/vulkan-host-example")
    list(APPEND _vulkan_tests vulkan_host_example)
  endif()
  set(_validation "${CMAKE_CURRENT_BINARY_DIR}/validation")
  file(MAKE_DIRECTORY "${_validation}")
  file(WRITE "${_validation}/vk_layer_settings.txt"
    "khronos_validation.validate_core = true\nkhronos_validation.thread_safety = true\n"
    "khronos_validation.validate_sync = true\nkhronos_validation.enable_message_limit = false\n")
  # Every language smoke uses the same strict backend and layer settings. APPEND preserves
  # binding-specific environment such as Python's module path.
  function(bui_configure_vulkan_test name)
    set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT
      "BUI_GPU=1" "BUI_GPU_API=vulkan" "BUI_GPU_DEBUG=2"
      "VK_LAYER_SETTINGS_PATH=${CMAKE_BINARY_DIR}/gpu/tests/validation")
    set_tests_properties(${name} PROPERTIES
      FAIL_REGULAR_EXPRESSION "bui gpu: Vulkan validation (warning|error):"
      RUN_SERIAL TRUE TIMEOUT 120)
  endfunction()
  foreach(name IN LISTS _vulkan_tests)
    bui_configure_vulkan_test(${name})
  endforeach()
endif()
