add_library(cane_core STATIC
  src/math.cpp src/animation.cpp src/geometry.cpp src/clipping.cpp
  src/attachments.cpp src/deform.cpp src/sequence.cpp
  src/json.cpp src/binary.cpp src/document.cpp src/puff/puff.c src/metadata.cpp src/data.cpp src/constraints.cpp src/load.cpp
  src/skeleton.cpp src/ik.cpp src/transform.cpp src/path.cpp src/physics.cpp src/slider.cpp src/state.cpp)
add_library(Cane::Core ALIAS cane_core)
target_include_directories(cane_core PUBLIC include)
target_compile_features(cane_core PUBLIC cxx_std_17)
set_target_properties(cane_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Curve reconstruction and weighted geometry preserve the existing f64 operation order.
if(MSVC)
  target_compile_options(cane_core PRIVATE /W4 /fp:precise)
else()
  target_compile_options(cane_core PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
