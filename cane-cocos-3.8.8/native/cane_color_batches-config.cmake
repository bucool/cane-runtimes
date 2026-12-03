add_library(cane_color_batches STATIC "${CMAKE_CURRENT_LIST_DIR}/batches.cpp")
target_link_libraries(cane_color_batches PRIVATE ${ENGINE_NAME})
target_compile_features(cane_color_batches PRIVATE cxx_std_17)
target_compile_definitions(cane_color_batches PRIVATE CC_PLUGIN_STATIC=1)
