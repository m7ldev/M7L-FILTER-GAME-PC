cmake_minimum_required(VERSION 3.16)
project(M7L_FILTER CXX RC)
set(CMAKE_CXX_STANDARD 17)
set(IMGUI third_party/imgui)
add_executable(M7L_FILTER WIN32
    src/m7l_filter.cpp src/Arabic.cpp
    ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp
    ${IMGUI}/backends/imgui_impl_dx11.cpp ${IMGUI}/backends/imgui_impl_win32.cpp
    res/m7l_filter.rc)
target_include_directories(M7L_FILTER PRIVATE src ${IMGUI} ${IMGUI}/backends)
target_compile_definitions(M7L_FILTER PRIVATE UNICODE _UNICODE NDEBUG IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(M7L_FILTER PRIVATE d3d11 dxgi d3dcompiler dwmapi gdi32 user32 imm32 shell32 ole32 uuid)
if(MSVC)
    target_link_options(M7L_FILTER PRIVATE /ENTRY:wWinMainCRTStartup)
    set_property(TARGET M7L_FILTER PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
else()
    target_link_options(M7L_FILTER PRIVATE -municode -static -static-libgcc -static-libstdc++ -s)
endif()
