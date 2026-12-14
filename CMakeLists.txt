cmake_minimum_required(VERSION 3.16)
project(TurboKart LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Android: -DPLATFORM=Android -DOPENGL_VERSION="ES 3.0" и тулчейн NDK (см. android/build_apk.sh)
# Компьютер: можно проверить телефонные шейдеры через -DOPENGL_VERSION="ES 3.0"
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)

# raylib 5.5 скачивается автоматически (или берётся из FETCHCONTENT_SOURCE_DIR_RAYLIB).
# Небольшие правки для Android (OpenGL ES 3): контекст EGL версии 3 и glDrawBuffers, см. cmake/patch_raylib.cmake.
include(FetchContent)
FetchContent_Declare(raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
  GIT_SHALLOW TRUE
  PATCH_COMMAND ${CMAKE_COMMAND} -DTK_ANDROID=${ANDROID} -P ${CMAKE_SOURCE_DIR}/cmake/patch_raylib.cmake)
FetchContent_MakeAvailable(raylib)

file(GLOB SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)

if(ANDROID)
  # на телефоне игра — это библиотека libmain.so, её запускает NativeActivity
  add_library(turbokart SHARED ${SOURCES})
  set_target_properties(turbokart PROPERTIES OUTPUT_NAME main)
  target_compile_definitions(turbokart PRIVATE PLATFORM_ANDROID TK_GLES3)
  target_link_libraries(turbokart PRIVATE raylib GLESv3 EGL android log m)
  target_link_options(turbokart PRIVATE "-u" "ANativeActivity_onCreate" "-Wl,--no-undefined")
  target_compile_options(turbokart PRIVATE -Wall -Wno-missing-field-initializers -ffunction-sections -fdata-sections)
  target_link_options(turbokart PRIVATE "-Wl,--gc-sections" "-Wl,-z,max-page-size=16384")
else()
  add_executable(turbokart ${SOURCES})
  target_link_libraries(turbokart PRIVATE raylib)
  if(OPENGL_VERSION STREQUAL "ES 3.0")
    # проверка телефонных шейдеров на компьютере (Linux, Mesa)
    target_compile_definitions(turbokart PRIVATE TK_GLES3)
    if(UNIX AND NOT APPLE)
      target_sources(turbokart PRIVATE ${CMAKE_SOURCE_DIR}/tools/gles_desktop_stub.c)
      target_link_libraries(turbokart PRIVATE GLESv2)
    endif()
  endif()
  if(MSVC)
    target_compile_options(turbokart PRIVATE /W3 /utf-8)
    set_target_properties(turbokart PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
  else()
    target_compile_options(turbokart PRIVATE -Wall -Wno-missing-field-initializers)
  endif()
  if(APPLE)
    target_link_libraries(turbokart PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
  endif()
  # copy assets next to the executable
  add_custom_command(TARGET turbokart POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:turbokart>/assets)
endif()
