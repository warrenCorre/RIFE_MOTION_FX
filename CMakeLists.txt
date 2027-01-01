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
