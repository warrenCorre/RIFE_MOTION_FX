cmake_minimum_required(VERSION 3.20)
project(RIFEMotionFX LANGUAGES CXX RC)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Only 64-bit Windows is supported.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static runtime: the plugin must not depend on, or clash with, runtime DLLs loaded by the host.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Logic without any types of the host, so it can be unit tested.
add_library(rmfx_core STATIC
  src/core/argb.cpp src/core/drawings.cpp src/core/frame_code.cpp src/core/frames.cpp src/core/result_cache.cpp
  src/core/retime.cpp)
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

# The part of the plugin that does not depend on the host. It starts the rife_worker.exe that lies beside the program using it.
add_library(rmfx_rife STATIC src/plugin/paths.cpp src/plugin/rife.cpp)
target_link_libraries(rmfx_rife PUBLIC rmfx_client rmfx_core)
target_compile_options(rmfx_rife PRIVATE /W4 /WX /permissive- /EHsc)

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
  add_executable(rife_frames tools/rife_frames.cpp)
  target_link_libraries(rife_frames PRIVATE rmfx_engine)
  target_compile_options(rife_frames PRIVATE /W4 /WX /permissive- /EHsc)
  add_executable(slow_frames tools/slow_frames.cpp)
  target_link_libraries(slow_frames PRIVATE rmfx_rife)
  target_compile_options(slow_frames PRIVATE /W4 /WX /permissive- /EHsc)
  add_dependencies(slow_frames rife_worker)
else()
  message(STATUS "RIFE engine not built: it needs the Release configuration and scripts/get_deps.ps1.")
endif()

enable_testing()
foreach(TEST argb drawings frames frame_code result_cache retime)
  add_executable(test_${TEST} tests/test_${TEST}.cpp)
  target_link_libraries(test_${TEST} PRIVATE rmfx_core)
  target_compile_options(test_${TEST} PRIVATE /W4 /WX /permissive- /EHsc)
  add_test(NAME ${TEST} COMMAND test_${TEST})
endforeach()

# The worker without RIFE, in its own folder. Named like the real one, so that test_rife finds it beside itself.
set(FAKE_DIR "${CMAKE_BINARY_DIR}/fake")
add_executable(fake_worker tests/fake_worker.cpp)
target_link_libraries(fake_worker PRIVATE rmfx_serve)
target_compile_options(fake_worker PRIVATE /W4 /WX /permissive- /EHsc)
set_target_properties(fake_worker PROPERTIES OUTPUT_NAME rife_worker RUNTIME_OUTPUT_DIRECTORY "${FAKE_DIR}")
add_executable(test_worker_client tests/test_worker_client.cpp)
target_link_libraries(test_worker_client PRIVATE rmfx_client)
target_compile_options(test_worker_client PRIVATE /W4 /WX /permissive- /EHsc)
add_dependencies(test_worker_client fake_worker)
add_test(NAME worker_client COMMAND test_worker_client "$<TARGET_FILE:fake_worker>")

add_executable(test_rife tests/test_rife.cpp)
target_link_libraries(test_rife PRIVATE rmfx_rife)
target_compile_definitions(test_rife PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(test_rife PRIVATE /W4 /WX /permissive- /EHsc)
set_target_properties(test_rife PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${FAKE_DIR}")
add_dependencies(test_rife fake_worker)
add_test(NAME rife COMMAND test_rife)
set_tests_properties(argb drawings frames frame_code result_cache retime worker_client rife PROPERTIES TIMEOUT 60)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-data")
set_tests_properties(rife PROPERTIES ENVIRONMENT "RMFX_DATA_DIR=${CMAKE_BINARY_DIR}/test-data")

# The After Effects plug-in. Adobe's SDK must be unpacked below build/deps/AfterEffectsSDK; its files never go into this repository.
file(GLOB AE_SDK "${DEPS_DIR}/AfterEffectsSDK/*/Examples")
if(AE_SDK)
  # Adobe's three steps turn the description of the plug-in into a Windows resource. Its tool cannot open paths with spaces, hence the
  # bare file names.
  set(PIPL "${CMAKE_BINARY_DIR}/ae_probe")
  add_custom_command(OUTPUT "${PIPL}.rc"
    COMMAND "${CMAKE_CXX_COMPILER}" /nologo /EP /P "/Fi${PIPL}.rr" "/I${AE_SDK}/Headers" "/I${CMAKE_SOURCE_DIR}/src"
            "/Tc${CMAKE_SOURCE_DIR}/src/plugin/ae_probe.r"
    COMMAND "${AE_SDK}/Resources/PiPLtool.exe" ae_probe.rr ae_probe.rrc
    COMMAND "${CMAKE_CXX_COMPILER}" /nologo /DMSWindows /EP /P "/Fi${PIPL}.rc" "/Tc${PIPL}.rrc"
    DEPENDS src/plugin/ae_probe.r src/plugin/ae_probe_ids.h WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" VERBATIM)
  add_library(ae_probe MODULE src/plugin/ae_probe.cpp src/plugin/log.cpp src/plugin/paths.cpp "${PIPL}.rc")
  target_include_directories(ae_probe SYSTEM PRIVATE "${AE_SDK}/Headers" "${AE_SDK}/Headers/SP" "${AE_SDK}/Util")
  target_link_libraries(ae_probe PRIVATE rmfx_core)
  target_compile_definitions(ae_probe PRIVATE MSWindows NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
  target_compile_options(ae_probe PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /WX /permissive- /EHsc /external:W0>)
  set_target_properties(ae_probe PROPERTIES OUTPUT_NAME RIFEMotionFXProbe PREFIX "" SUFFIX .aex
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/RIFEMotionFX")

  # Loads the finished plug-in the way After Effects does.
  add_executable(test_ae_probe tests/test_ae_probe.cpp)
  target_include_directories(test_ae_probe SYSTEM PRIVATE "${AE_SDK}/Headers" "${AE_SDK}/Headers/SP" "${AE_SDK}/Util")
  target_link_libraries(test_ae_probe PRIVATE rmfx_core)
  target_compile_definitions(test_ae_probe PRIVATE MSWindows NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
  target_compile_options(test_ae_probe PRIVATE /W4 /WX /permissive- /EHsc /external:W0)
  add_dependencies(test_ae_probe ae_probe)
  add_test(NAME ae_probe COMMAND test_ae_probe "$<TARGET_FILE:ae_probe>")
  set_tests_properties(ae_probe PROPERTIES TIMEOUT 60 ENVIRONMENT "RMFX_DATA_DIR=${CMAKE_BINARY_DIR}/test-data")
else()
  message(STATUS "After Effects plug-in not built: Adobe's SDK is not in build/deps/AfterEffectsSDK.")
endif()
