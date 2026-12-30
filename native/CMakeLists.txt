cmake_minimum_required(VERSION 3.20)
project(TGBotClient LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if(MSVC)
  # Fully static C runtime: the portable exe has no VC++ redistributable dependency.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_executable(TG-Bot-Client WIN32
  src/main.cpp
  src/common.cpp
  src/json.cpp
  src/log.cpp
  src/models.cpp
  src/store.cpp
  src/theme.cpp
  src/td.cpp
  src/app.cpp
  src/gfx.cpp
  src/ui_login.cpp
  src/ui_main.cpp
  src/ui_main_panels.cpp
  third_party/sqlite3/sqlite3.c
  res/app.rc
)

target_include_directories(TG-Bot-Client PRIVATE src third_party/sqlite3)
if(MSVC)
  set_source_files_properties(res/app.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/app.ico")
  set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} /I \"${CMAKE_CURRENT_SOURCE_DIR}/res\"")
endif()
target_compile_definitions(TG-Bot-Client PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  _WIN32_WINNT=0x0A00 WINVER=0x0A00
  SQLITE_OMIT_LOAD_EXTENSION SQLITE_THREADSAFE=1 SQLITE_DQS=0 SQLITE_OMIT_DEPRECATED
  _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
  target_compile_options(TG-Bot-Client PRIVATE /W3 /MP /utf-8 /EHsc /permissive-)
  target_link_options(TG-Bot-Client PRIVATE /SUBSYSTEM:WINDOWS)
endif()

target_link_libraries(TG-Bot-Client PRIVATE
  d2d1 dwrite ole32 windowscodecs gdi32 user32 shell32 comdlg32 comctl32 shlwapi dwmapi advapi32
)
