cmake_minimum_required(VERSION 3.25)
project(LoopDesk LANGUAGES CXX)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Use MSVC x64")
endif()
# This MSVC install emits localized UTF-8 /showIncludes lines.
set(CMAKE_CL_SHOWINCLUDES_PREFIX "注意: 包含文件: ")
enable_testing()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.12.1 EXACT REQUIRED COMPONENTS Widgets Test)
find_package(OpenSSL 3.6.5 EXACT REQUIRED)
file(TO_CMAKE_PATH "$ENV{CPP_AV_ROOT}/Library" deps)
file(TO_CMAKE_PATH "$ENV{FFMPEG_ROOT}" ff)
add_compile_options(/utf-8 /EHsc /bigobj /permissive-)
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN ASIO_STANDALONE _WIN32_WINNT=0x0A00 UNICODE _UNICODE)
add_library(core STATIC src/scene.cpp src/capture/desktop.cpp src/codec/h264.cpp src/transport/wire.cpp src/session/desk.cpp)
target_include_directories(core PUBLIC src "${ff}/include" "${deps}/include")
target_link_libraries(core PUBLIC Qt6::Widgets OpenSSL::SSL OpenSSL::Crypto
 "${ff}/lib/avcodec.lib" "${ff}/lib/avutil.lib" "${ff}/lib/swscale.lib"
 d3d11 dxgi ws2_32 dwmapi psapi wtsapi32)
foreach(app host viewer test_scene)
  add_executable(${app} apps/${app}/main.cpp)
  target_link_libraries(${app} PRIVATE core)
  if(WIN32)
    set_target_properties(${app} PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_options(${app} PRIVATE /ENTRY:mainCRTStartup)
  endif()
  add_test(NAME probe_${app} COMMAND ${app} --probe)
endforeach()
add_executable(wire_test tests/wire.cpp)
target_link_libraries(wire_test PRIVATE core)
add_test(NAME wire COMMAND wire_test)
add_executable(loop_test tests/loop.cpp)
target_link_libraries(loop_test PRIVATE core)
foreach(mode cert deny timeout watch reconnect control reset)
  set(case ${mode})
  if(mode STREQUAL "reconnect")
    set(case watch)
  endif()
  add_test(NAME ${mode} COMMAND loop_test ${case})
  set_tests_properties(${mode} PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUN_SERIAL TRUE TIMEOUT 25 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()
add_executable(pool_test bench/pool.cpp)
target_link_libraries(pool_test PRIVATE core)
add_executable(measure bench/run.cpp)
target_link_libraries(measure PRIVATE core pdh)
add_executable(local_test tests/local.cpp)
target_link_libraries(local_test PRIVATE core)
add_executable(checks tests/checks.cpp)
target_link_libraries(checks PRIVATE core Qt6::Test)
add_test(NAME checks COMMAND checks)
set_tests_properties(checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")













