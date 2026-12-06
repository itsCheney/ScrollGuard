cmake_minimum_required(VERSION 3.20)
project(ScrollGuard VERSION 1.0.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32)
  message(FATAL_ERROR "ScrollGuard targets Windows. Use MSVC, or cmake/mingw-w64.cmake to cross-compile.")
endif()

add_executable(ScrollGuard WIN32
  src/main.cpp
  src/filter.cpp
  src/config.cpp
  src/settings.cpp
  src/icons.cpp
  src/rawtest.cpp
  src/res/app.rc
)

target_include_directories(ScrollGuard PRIVATE src src/res)
target_compile_definitions(ScrollGuard PRIVATE
  UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_link_libraries(ScrollGuard PRIVATE comctl32 shell32 user32 gdi32 advapi32)

if(MSVC)
  set_property(TARGET ScrollGuard PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  target_compile_options(ScrollGuard PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8 /W4 /permissive->)
  target_link_options(ScrollGuard PRIVATE /MANIFEST:NO)  # manifest is embedded via app.rc
else()
  target_compile_options(ScrollGuard PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
  target_link_options(ScrollGuard PRIVATE -municode -static -s)
endif()
