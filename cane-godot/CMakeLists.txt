add_library(cane_godot SHARED
  src/register_types.cpp src/asset.cpp src/track.cpp src/player.cpp src/appearance.cpp
  src/texture.cpp src/renderer.cpp src/nodes.cpp src/mount.cpp src/editor.cpp)
target_link_libraries(cane_godot PRIVATE Cane::Core godot::cpp)
target_compile_features(cane_godot PRIVATE cxx_std_17)
set_target_properties(cane_godot PROPERTIES
  PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
if(MSVC)
  target_compile_options(cane_godot PRIVATE /W4 /fp:precise)
else()
  target_compile_options(cane_godot PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
