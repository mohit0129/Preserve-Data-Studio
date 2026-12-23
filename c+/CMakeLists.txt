cmake_minimum_required(VERSION 3.20)
project(PreserveDataStudioCPlus CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -DUNICODE -D_UNICODE -DNOMINMAX)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

include_directories(
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${REPO_ROOT}/third_party/imgui"
    "${REPO_ROOT}/third_party/imgui/backends"
    "${REPO_ROOT}/third_party/json"
    "${REPO_ROOT}/third_party/miniz"
    "${REPO_ROOT}/src"
)

set(ENGINE_SOURCES
    "${REPO_ROOT}/src/engine/CryptoHash.cpp"
    "${REPO_ROOT}/src/engine/Compressor.cpp"
    "${REPO_ROOT}/src/engine/Catalog.cpp"
    "${REPO_ROOT}/src/engine/BackupEngine.cpp"
    "${REPO_ROOT}/src/engine/RestoreEngine.cpp"
    "${REPO_ROOT}/src/engine/HealthChecker.cpp"
    "${REPO_ROOT}/src/engine/ActivityLog.cpp"
    "${REPO_ROOT}/src/engine/TaskScheduler.cpp"
    "${REPO_ROOT}/src/engine/ShellAssociation.cpp"
    "${REPO_ROOT}/src/engine/SystemTools.cpp"
    "${REPO_ROOT}/src/engine/SystemImageEngine.cpp"
    "${REPO_ROOT}/src/engine/RangeCoder.cpp"
    "${REPO_ROOT}/src/engine/LzmaEngine.cpp"
    "${REPO_ROOT}/src/engine/FastCDC.cpp"
    "${REPO_ROOT}/src/engine/DeltaEngine.cpp"
    "${REPO_ROOT}/src/engine/FormatFilter.cpp"
)

set(MINIZ_SOURCES
    "${REPO_ROOT}/third_party/miniz/miniz.c"
    "${REPO_ROOT}/third_party/miniz/miniz_tdef.c"
    "${REPO_ROOT}/third_party/miniz/miniz_tinfl.c"
    "${REPO_ROOT}/third_party/miniz/miniz_zip.c"
)

set(IMGUI_SOURCES
    "${REPO_ROOT}/third_party/imgui/imgui.cpp"
    "${REPO_ROOT}/third_party/imgui/imgui_draw.cpp"
    "${REPO_ROOT}/third_party/imgui/imgui_tables.cpp"
    "${REPO_ROOT}/third_party/imgui/imgui_widgets.cpp"
    "${REPO_ROOT}/third_party/imgui/backends/imgui_impl_win32.cpp"
    "${REPO_ROOT}/third_party/imgui/backends/imgui_impl_dx11.cpp"
)

add_executable(PreserveDataStudioCPlus WIN32
    src/main.cpp
    src/AppCPlus.cpp
    ${ENGINE_SOURCES}
    ${MINIZ_SOURCES}
    ${IMGUI_SOURCES}
    "${REPO_ROOT}/resources/app.rc"
)

target_link_libraries(PreserveDataStudioCPlus
    d3d11
    dxgi
    d3dcompiler
    bcrypt
    cabinet
    shell32
    ole32
    user32
    gdi32
    comctl32
    advapi32
    ws2_32
    iphlpapi
)

if(MSVC)
    target_compile_options(PreserveDataStudioCPlus PRIVATE /EHsc /O2 /W3 /MP)
    target_link_options(PreserveDataStudioCPlus PRIVATE "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'")
endif()

add_custom_command(TARGET PreserveDataStudioCPlus POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${REPO_ROOT}/app_info"
        "$<TARGET_FILE_DIR:PreserveDataStudioCPlus>/app_info"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${REPO_ROOT}/app_info/ExtData.json"
        "$<TARGET_FILE_DIR:PreserveDataStudioCPlus>/ExtData.json"
    COMMENT "Copying app_info next to PreserveDataStudioCPlus.exe"
)
