# Builds the render-diff harness for two Tessera trees (driven by render_diff.py).
cmake_minimum_required(VERSION 3.20)
project(tessera_render_diff CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Dear ImGui from the tree being tested (both trees vendor the same copy)
set(IM ${ROOT_HEAD}/third_party/imgui)
add_library(rd_imgui STATIC ${IM}/imgui.cpp ${IM}/imgui_draw.cpp ${IM}/imgui_tables.cpp ${IM}/imgui_widgets.cpp)
target_include_directories(rd_imgui PUBLIC ${IM})

foreach(side base head)
    string(TOUPPER ${side} SIDE)
    set(R ${ROOT_${SIDE}})
    add_executable(render_${side} ${CMAKE_CURRENT_SOURCE_DIR}/harness.cpp ${R}/examples/demo.cpp)
    target_include_directories(render_${side} PRIVATE ${R}/single_include ${R}/include ${R}/examples)
    target_compile_definitions(render_${side} PRIVATE TESSERA_EXAMPLES_DIR="${R}/examples")
    target_link_libraries(render_${side} PRIVATE rd_imgui)
endforeach()
