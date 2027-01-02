cmake_minimum_required(VERSION 3.20)
project(RIFEMotionFX VERSION 0.2.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Only 64-bit Windows is supported.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static runtime: the plugin must not depend on, or clash with, runtime DLLs loaded by the host.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The kit is used in place and never copied here: two of its headers carry no licence notice.
set(OFX_KIT_DIR "$ENV{ProgramData}/Blackmagic Design/DaVinci Resolve/Support/Developer/OpenFX"
    CACHE PATH "Blackmagic OpenFX developer kit, installed with DaVinci Resolve")
file(TO_CMAKE_PATH "${OFX_KIT_DIR}" OFX_KIT_DIR)
if(NOT EXISTS "${OFX_KIT_DIR}/Support/Library/ofxsImageEffect.cpp")
  message(FATAL_ERROR "OpenFX kit not found in '${OFX_KIT_DIR}'. Install DaVinci Resolve or set OFX_KIT_DIR.")
endif()
set(OFX_KIT_TESTED "12 May 2026")
file(STRINGS "${OFX_KIT_DIR}/README.txt" OFX_KIT_STAMP LIMIT_COUNT 1)
if(NOT OFX_KIT_STAMP MATCHES "${OFX_KIT_TESTED}")
  message(WARNING "This OpenFX kit says '${OFX_KIT_STAMP}'; the build was tested with '${OFX_KIT_TESTED}'.")
endif()

# Third-party C++ wrapper. Its warnings are not ours to fix.
add_library(ofx_support STATIC
  "${OFX_KIT_DIR}/Support/Library/ofxsCore.cpp"
  "${OFX_KIT_DIR}/Support/Library/ofxsImageEffect.cpp"
  "${OFX_KIT_DIR}/Support/Library/ofxsInteract.cpp"
  "${OFX_KIT_DIR}/Support/Library/ofxsLog.cpp"
  "${OFX_KIT_DIR}/Support/Library/ofxsMultiThread.cpp"
  "${OFX_KIT_DIR}/Support/Library/ofxsParams.cpp"
  "${OFX_KIT_DIR}/Support/Library/ofxsProperty.cpp"
  "${OFX_KIT_DIR}/Support/Library/ofxsPropertyValidation.cpp")
target_include_directories(ofx_support SYSTEM PUBLIC
  "${OFX_KIT_DIR}/OpenFX-1.4/include"
  "${OFX_KIT_DIR}/Support/include")
target_compile_definitions(ofx_support PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(ofx_support PRIVATE /W0 /EHsc)

# Logic without OFX types, so it can be unit tested.
add_library(rmfx_core STATIC src/core/frame_code.cpp src/core/gain.cpp)
target_include_directories(rmfx_core PUBLIC src)
target_compile_options(rmfx_core PRIVATE /W4 /WX /permissive- /EHsc)

# The plugin, written straight into its bundle folder.
set(BUNDLE_DIR "${CMAKE_BINARY_DIR}/RIFEMotionFX.ofx.bundle")
add_library(RIFEMotionFX MODULE src/plugin/probe.cpp src/plugin/rife_motion_fx.cpp)
target_link_libraries(RIFEMotionFX PRIVATE rmfx_core ofx_support)
target_compile_definitions(RIFEMotionFX PRIVATE
  RMFX_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} RMFX_VERSION_MINOR=${PROJECT_VERSION_MINOR})
target_compile_options(RIFEMotionFX PRIVATE /W4 /WX /permissive- /EHsc /external:W0)
set_target_properties(RIFEMotionFX PROPERTIES
  PREFIX "" SUFFIX ".ofx"
  LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_DIR}/Contents/Win64")

# Helper process for the probe, placed beside the plugin.
add_executable(rmfx_probe_worker src/worker_probe/main.cpp)
target_compile_definitions(rmfx_probe_worker PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(rmfx_probe_worker PRIVATE /W4 /WX /permissive- /EHsc)
set_target_properties(rmfx_probe_worker PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${BUNDLE_DIR}/Contents/Win64")

add_executable(read_codes tools/read_codes.cpp)
target_link_libraries(read_codes PRIVATE rmfx_core)
target_compile_options(read_codes PRIVATE /W4 /WX /permissive- /EHsc)

# RIFE engine for the worker process. scripts/get_deps.ps1 fetches the sources and builds ncnn, in Release only.
set(DEPS_DIR "${CMAKE_SOURCE_DIR}/build/deps")
if(CMAKE_BUILD_TYPE STREQUAL "Release" AND EXISTS "${DEPS_DIR}/ncnn/lib/cmake/ncnn/ncnnConfig.cmake")
  find_package(ncnn CONFIG REQUIRED PATHS "${DEPS_DIR}/ncnn" NO_DEFAULT_PATH)
  set(RIFE_SRC "${DEPS_DIR}/rife-src/src")
  file(GLOB RIFE_SHADERS "${RIFE_SRC}/*.comp")
  set(SHADER_DIR "${CMAKE_BINARY_DIR}/shaders")
  file(MAKE_DIRECTORY "${SHADER_DIR}")
  foreach(SHADER IN LISTS RIFE_SHADERS)
    cmake_path(GET SHADER FILENAME SHADER_NAME)
    set(HEADER "${SHADER_DIR}/${SHADER_NAME}.hex.h")
    add_custom_command(OUTPUT "${HEADER}"
      COMMAND "${CMAKE_COMMAND}" "-DSHADER_SRC=${SHADER}" "-DSHADER_COMP_HEADER=${HEADER}"
              -P "${RIFE_SRC}/generate_shader_comp_header.cmake"
      DEPENDS "${SHADER}" WORKING_DIRECTORY "${SHADER_DIR}" VERBATIM)
    list(APPEND SHADER_HEADERS "${HEADER}")
  endforeach()
  # Current ncnn no longer has 8-wide GPU data or the option for it. One line of upstream's warp.cpp still asks for it, so
  # we compile a copy with that line switched off. The rest of the upstream code is used unchanged.
  file(READ "${RIFE_SRC}/warp.cpp" WARP_CODE)
  string(REPLACE "if (opt.use_shader_pack8)" "if (false)" WARP_FIXED "${WARP_CODE}")
  if(WARP_FIXED STREQUAL WARP_CODE)
    message(FATAL_ERROR "warp.cpp is not the expected version.")
  endif()
  file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/upstream/warp.cpp" CONTENT "${WARP_FIXED}" @ONLY)
  # Its warnings are not ours to fix.
  add_library(rife_upstream STATIC "${RIFE_SRC}/rife.cpp" "${CMAKE_BINARY_DIR}/upstream/warp.cpp" ${SHADER_HEADERS})
  target_include_directories(rife_upstream SYSTEM PUBLIC "${RIFE_SRC}" PRIVATE "${SHADER_DIR}")
  target_link_libraries(rife_upstream PUBLIC ncnn)
  target_compile_definitions(rife_upstream PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
  target_compile_options(rife_upstream PRIVATE /W0 /EHsc)
  add_library(rmfx_engine STATIC src/worker/engine.cpp)
  target_include_directories(rmfx_engine PUBLIC src)
  target_link_libraries(rmfx_engine PRIVATE rife_upstream)
  target_compile_options(rmfx_engine PRIVATE /W4 /WX /permissive- /EHsc /external:W0)
  add_executable(rife_frames tools/rife_frames.cpp)
  target_link_libraries(rife_frames PRIVATE rmfx_engine)
  target_compile_options(rife_frames PRIVATE /W4 /WX /permissive- /EHsc)
else()
  message(STATUS "RIFE engine not built: it needs the Release configuration and scripts/get_deps.ps1.")
endif()

enable_testing()
add_executable(test_gain tests/test_gain.cpp)
target_link_libraries(test_gain PRIVATE rmfx_core)
target_compile_options(test_gain PRIVATE /W4 /WX /permissive- /EHsc)
add_test(NAME gain COMMAND test_gain)
add_executable(test_frame_code tests/test_frame_code.cpp)
target_link_libraries(test_frame_code PRIVATE rmfx_core)
target_compile_options(test_frame_code PRIVATE /W4 /WX /permissive- /EHsc)
add_test(NAME frame_code COMMAND test_frame_code)

# Loads the built plugin the way a host does. It shares only the image layout headers with the plugin.
add_executable(mini_host tests/mini_host.cpp)
target_include_directories(mini_host PRIVATE src)
target_include_directories(mini_host SYSTEM PRIVATE "${OFX_KIT_DIR}/OpenFX-1.4/include")
target_compile_definitions(mini_host PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(mini_host PRIVATE /W4 /WX /permissive- /EHsc /external:W0)
add_dependencies(mini_host RIFEMotionFX rmfx_probe_worker)
add_test(NAME plugin_in_mini_host COMMAND mini_host "$<TARGET_FILE:RIFEMotionFX>")
set_tests_properties(gain frame_code plugin_in_mini_host PROPERTIES TIMEOUT 30)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/probe-test")
set_tests_properties(plugin_in_mini_host PROPERTIES ENVIRONMENT "RMFX_PROBE_DIR=${CMAKE_BINARY_DIR}/probe-test")
