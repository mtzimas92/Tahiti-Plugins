cmake_minimum_required(VERSION 3.20)
project(tbue_plugin VERSION 1.0.0 LANGUAGES C CXX RC)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD 11)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # static CRT: no runtime DLLs next to the game

add_library(tbue_plugin SHARED
  src/Plugin.cpp
  src/Feature.cpp
  src/CrashReport.cpp
  src/DifficultyTiers.cpp
  src/DllGuard.cpp
  src/Hitching.cpp
  src/LiveTuningTooltip.cpp
  src/PowerDesync.cpp
  src/ShaderCache.cpp
  src/MasterUI.cpp
  src/MasterUI/ui.c
  src/MasterUI/hide.c
  data/master.rc
)

set_target_properties(tbue_plugin PROPERTIES OUTPUT_NAME TbuePlugin PREFIX "")
target_include_directories(tbue_plugin PRIVATE src)
target_compile_definitions(tbue_plugin PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(tbue_plugin PRIVATE user32 gdi32 dbghelp advapi32 bcrypt psapi wintrust)

# The compiled resource holds these files, so a change to one of them rebuilds it.
file(GLOB PLUGIN_DATA CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/*.bin)
set_source_files_properties(data/master.rc PROPERTIES OBJECT_DEPENDS "${PLUGIN_DATA}")
