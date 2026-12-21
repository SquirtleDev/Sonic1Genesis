cmake_minimum_required(VERSION 3.20)
project(Sonic1Genesis C)
set(CMAKE_C_STANDARD 11)
add_library(sonic_shell STATIC src/sonic_shell.c)
target_include_directories(sonic_shell PUBLIC src)
if(APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
  enable_language(OBJC)
  add_executable(Sonic1Genesis MACOSX_BUNDLE ios/main.m)
  target_link_libraries(Sonic1Genesis sonic_shell "-framework UIKit" "-framework Foundation" "-framework UniformTypeIdentifiers" m)
  set_target_properties(Sonic1Genesis PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/ios/Info.plist
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER com.sonic1.genesis
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
else()
  enable_testing()
  add_executable(test_shell tests/test_shell.c)
  target_link_libraries(test_shell sonic_shell m)
  add_test(NAME shell COMMAND test_shell /tmp/sonic-docs)
endif()
