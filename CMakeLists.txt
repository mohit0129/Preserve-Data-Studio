cmake_minimum_required(VERSION 3.20)
project(PreserveDataStudio CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -DUNICODE -D_UNICODE)

include_directories(
    third_party/imgui
    third_party/imgui/backends
    third_party/json
    third_party/miniz
    src
)

set(SOURCES
    src/main.cpp
    src/ui/AppUI.cpp
    src/ui/Localization.cpp
    src/engine/CryptoHash.cpp
    src/engine/Compressor.cpp
    src/engine/Catalog.cpp
    src/engine/BackupEngine.cpp
    src/engine/RestoreEngine.cpp
    src/engine/HealthChecker.cpp
    src/engine/ActivityLog.cpp
    src/engine/TaskScheduler.cpp
    src/engine/ShellAssociation.cpp
    src/engine/RangeCoder.cpp
    src/engine/LzmaEngine.cpp
    src/engine/FastCDC.cpp
    src/engine/DeltaEngine.cpp
    src/engine/FormatFilter.cpp
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/imgui_demo.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp
    third_party/imgui/backends/imgui_impl_dx11.cpp
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
)

add_executable(PreserveDataStudio WIN32 ${SOURCES})

target_link_libraries(PreserveDataStudio
    d3d11
    dxgi
    d3dcompiler
    bcrypt
    shell32
    ole32
    user32
    gdi32
    gdiplus
    comctl32
    advapi32
)
