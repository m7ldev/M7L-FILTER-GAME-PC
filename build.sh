#!/usr/bin/env bash
# Build M7L FILTER with MinGW-w64 (Linux, WSL or MSYS2).  Output: build/M7L_FILTER.exe
set -e
CXX=${CXX:-x86_64-w64-mingw32-g++}
RC=${RC:-x86_64-w64-mingw32-windres}
I="-Isrc -Ithird_party/imgui -Ithird_party/imgui/backends"
F="-O2 -std=c++17 -DNDEBUG -DUNICODE -D_UNICODE -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS"
mkdir -p build/obj
objs=""
for f in src/m7l_filter.cpp src/Arabic.cpp third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_tables.cpp \
         third_party/imgui/imgui_widgets.cpp third_party/imgui/backends/imgui_impl_dx11.cpp third_party/imgui/backends/imgui_impl_win32.cpp; do
  o=build/obj/$(basename "$f").o
  echo "  CXX $f"; $CXX $F $I -c "$f" -o "$o"; objs="$objs $o"
done
(cd res && $RC m7l_filter.rc -O coff -o ../build/obj/res.o)
$CXX -municode -mwindows -o build/M7L_FILTER.exe $objs build/obj/res.o -static -static-libgcc -static-libstdc++ \
     -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lgdi32 -luser32 -limm32 -lshell32 -lole32 -luuid -s
echo "OK -> build/M7L_FILTER.exe"
