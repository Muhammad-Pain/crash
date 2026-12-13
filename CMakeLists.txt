cmake_minimum_required(VERSION 3.16)
project(TurboKart LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# raylib 5.5 is downloaded automatically (or taken from FETCHCONTENT_SOURCE_DIR_RAYLIB)
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(raylib)

file(GLOB SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
add_executable(turbokart ${SOURCES})
target_link_libraries(turbokart PRIVATE raylib)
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
