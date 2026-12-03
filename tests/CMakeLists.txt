cmake_minimum_required(VERSION 3.20)
project(secure_ble_presence_tests LANGUAGES CXX)

enable_testing()

set(component_dir "${CMAKE_CURRENT_SOURCE_DIR}/../components")
find_path(mbedtls_include_dir mbedtls/md.h HINTS /opt/homebrew/include REQUIRED)
find_library(mbedcrypto_library mbedcrypto HINTS /opt/homebrew/lib REQUIRED)

if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
  if(NOT CMAKE_OSX_SYSROOT)
    execute_process(
      COMMAND xcrun --show-sdk-path
      OUTPUT_VARIABLE macos_sdk
      OUTPUT_STRIP_TRAILING_WHITESPACE
      COMMAND_ERROR_IS_FATAL ANY
    )
    add_compile_options("-isysroot" "${macos_sdk}")
  else()
    set(macos_sdk "${CMAKE_OSX_SYSROOT}")
  endif()
  include(CheckIncludeFileCXX)
  check_include_file_cxx(array compiler_has_libcxx)
  if(NOT compiler_has_libcxx)
    # Some Command Line Tools installs expose libc++ only inside the macOS SDK.
    if(EXISTS "${macos_sdk}/usr/include/c++/v1/array")
      include_directories(SYSTEM "${macos_sdk}/usr/include/c++/v1")
    endif()
  endif()
endif()

add_executable(protocol_test protocol_test.cpp "${component_dir}/secure_ble_presence/protocol.cpp")
target_include_directories(protocol_test PRIVATE "${component_dir}/secure_ble_presence" "${mbedtls_include_dir}")
target_link_libraries(protocol_test PRIVATE "${mbedcrypto_library}")

add_executable(measurement_test measurement_test.cpp "${component_dir}/secure_ble_receiver/rssi_sensor.cpp")
target_compile_definitions(measurement_test PRIVATE USE_SECURE_BLE_RSSI)
target_include_directories(measurement_test PRIVATE support "${component_dir}/secure_ble_receiver")

foreach(test_target IN ITEMS protocol_test measurement_test)
  target_compile_features(${test_target} PRIVATE cxx_std_17)
  set_target_properties(${test_target} PROPERTIES CXX_EXTENSIONS OFF)
  target_compile_options(${test_target} PRIVATE -Wall -Wextra -Werror -pedantic -UNDEBUG)
  add_test(NAME ${test_target} COMMAND ${test_target})
endforeach()
