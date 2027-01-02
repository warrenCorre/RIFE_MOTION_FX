cmake_minimum_required(VERSION 3.20)
project(RIFEMotionFX VERSION 0.6.0 LANGUAGES CXX)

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
add_library(rmfx_core STATIC
  src/core/drawings.cpp src/core/frame_code.cpp src/core/frames.cpp src/core/media_rate.cpp src/core/result_cache.cpp src/core/timing.cpp)
target_include_directories(rmfx_core PUBLIC src)
target_compile_options(rmfx_core PRIVATE /W4 /WX /permissive- /EHsc)

# Both ends of the connection between the plugin and its worker process.
add_library(rmfx_client STATIC src/client/worker_client.cpp)
add_library(rmfx_serve STATIC src/worker/serve.cpp)
foreach(TARGET rmfx_client rmfx_serve)
  target_include_directories(${TARGET} PUBLIC src)
  target_compile_definitions(${TARGET} PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(${TARGET} PRIVATE /W4 /WX /permissive- /EHsc)
endforeach()

# The plugin, written straight into its bundle folder.
set(BUNDLE_DIR "${CMAKE_BINARY_DIR}/RIFEMotionFX.ofx.bundle")
add_library(RIFEMotionFX MODULE
  src/plugin/media.cpp src/plugin/paths.cpp src/plugin/probe.cpp src/plugin/rife.cpp src/plugin/rife_motion_fx.cpp)
target_link_libraries(RIFEMotionFX PRIVATE rmfx_client rmfx_core ofx_support)
target_compile_definitions(RIFEMotionFX PRIVATE
  RMFX_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} RMFX_VERSION_MINOR=${PROJECT_VERSION_MINOR})
target_compile_options(RIFEMotionFX PRIVATE /W4 /WX /permissive- /EHsc /external:W0)
set_target_properties(RIFEMotionFX PROPERTIES
  PREFIX "" SUFFIX ".ofx"
  LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_DIR}/Contents/Win64")
# The tests use a second copy, which finds a fake worker beside it.
set(TEST_BUNDLE "${CMAKE_BINARY_DIR}/test-bundle")
add_custom_command(TARGET RIFEMotionFX POST_BUILD VERBATIM
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${TEST_BUNDLE}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:RIFEMotionFX>" "${TEST_BUNDLE}/RIFEMotionFX.ofx")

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
  # We compile copies of two upstream files with a few lines changed. The downloaded sources stay as they are.
  function(patch_upstream NAME)  # followed by pairs: old text, new text
    file(READ "${RIFE_SRC}/${NAME}" CODE)
    while(ARGN)
      list(POP_FRONT ARGN OLD NEW)
      string(FIND "${CODE}" "${OLD}" FOUND)
      if(FOUND EQUAL -1)
        message(FATAL_ERROR "${NAME} is not the expected version.")
      endif()
      string(REPLACE "${OLD}" "${NEW}" CODE "${CODE}")
    endwhile()
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/upstream/${NAME}" CONTENT "${CODE}" @ONLY)
  endfunction()
  # Current ncnn no longer has 8-wide GPU data or the option for it.
  patch_upstream(warp.cpp "if (opt.use_shader_pack8)" "if (false)")
  # Upstream ignores damaged model files and GPU errors, and then returns a picture that was never computed.
  patch_upstream(rife.cpp
    "net.load_param(fp)" "if (net.load_param(fp) != 0) throw std::runtime_error(\"param\")"
    "net.load_model(fp)" "if (net.load_model(fp) != 0) throw std::runtime_error(\"bin\")"
    "ex.extract(\"out0\", out_gpu_padded, cmd)" "if (ex.extract(\"out0\", out_gpu_padded, cmd) != 0) return -1"
    " cmd.submit_and_wait()" " if (cmd.submit_and_wait() != 0) return -1"
    "#include <algorithm>" "#include <algorithm>\n#include <stdexcept>")
  # Its warnings are not ours to fix.
  add_library(rife_upstream STATIC "${CMAKE_BINARY_DIR}/upstream/rife.cpp" "${CMAKE_BINARY_DIR}/upstream/warp.cpp" ${SHADER_HEADERS})
  target_include_directories(rife_upstream SYSTEM PUBLIC "${RIFE_SRC}" PRIVATE "${SHADER_DIR}")
  target_link_libraries(rife_upstream PUBLIC ncnn)
  target_compile_definitions(rife_upstream PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
  target_compile_options(rife_upstream PRIVATE /W0 /EHsc)
  add_library(rmfx_engine STATIC src/worker/engine.cpp)
  target_include_directories(rmfx_engine PUBLIC src)
  target_link_libraries(rmfx_engine PRIVATE rife_upstream)
  target_compile_options(rmfx_engine PRIVATE /W4 /WX /permissive- /EHsc /external:W0)
  add_executable(rife_worker src/worker/main.cpp)
  target_link_libraries(rife_worker PRIVATE rmfx_engine rmfx_serve)
  target_compile_options(rife_worker PRIVATE /W4 /WX /permissive- /EHsc)
  set_target_properties(rife_worker PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${BUNDLE_DIR}/Contents/Win64")
  add_executable(rife_frames tools/rife_frames.cpp)
  target_link_libraries(rife_frames PRIVATE rmfx_engine)
  target_compile_options(rife_frames PRIVATE /W4 /WX /permissive- /EHsc)
else()
  message(STATUS "RIFE engine not built: it needs the Release configuration and scripts/get_deps.ps1.")
endif()

enable_testing()
foreach(TEST drawings frames frame_code media_rate result_cache timing)
  add_executable(test_${TEST} tests/test_${TEST}.cpp)
  target_link_libraries(test_${TEST} PRIVATE rmfx_core)
  target_compile_options(test_${TEST} PRIVATE /W4 /WX /permissive- /EHsc)
  add_test(NAME ${TEST} COMMAND test_${TEST})
endforeach()

# The worker without RIFE. Named like the real one, so that the plugin under test finds it.
add_executable(fake_worker tests/fake_worker.cpp)
target_link_libraries(fake_worker PRIVATE rmfx_serve)
target_compile_options(fake_worker PRIVATE /W4 /WX /permissive- /EHsc)
set_target_properties(fake_worker PROPERTIES OUTPUT_NAME rife_worker RUNTIME_OUTPUT_DIRECTORY "${TEST_BUNDLE}")
add_executable(test_worker_client tests/test_worker_client.cpp)
target_link_libraries(test_worker_client PRIVATE rmfx_client)
target_compile_options(test_worker_client PRIVATE /W4 /WX /permissive- /EHsc)
add_dependencies(test_worker_client fake_worker)
add_test(NAME worker_client COMMAND test_worker_client "$<TARGET_FILE:fake_worker>")

# Loads the built plugin the way a host does. It shares only the image layout headers with the plugin.
add_executable(mini_host tests/mini_host.cpp)
target_include_directories(mini_host PRIVATE src)
target_include_directories(mini_host SYSTEM PRIVATE "${OFX_KIT_DIR}/OpenFX-1.4/include")
target_compile_definitions(mini_host PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(mini_host PRIVATE /W4 /WX /permissive- /EHsc /external:W0)
add_dependencies(mini_host RIFEMotionFX fake_worker)
add_test(NAME plugin_in_mini_host COMMAND mini_host "${TEST_BUNDLE}/RIFEMotionFX.ofx")
set_tests_properties(drawings frames frame_code media_rate result_cache timing worker_client plugin_in_mini_host PROPERTIES TIMEOUT 60)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-data")
set_tests_properties(plugin_in_mini_host PROPERTIES ENVIRONMENT "RMFX_DATA_DIR=${CMAKE_BINARY_DIR}/test-data")
