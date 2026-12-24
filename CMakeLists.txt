cmake_minimum_required(VERSION 3.20)
project(PreserveDataStudio CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    add_definitions(-DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -DUNICODE -D_UNICODE)
endif()

include_directories(
    third_party/imgui
    third_party/imgui/backends
    third_party/json
    third_party/miniz
    src
)

set(ENGINE_SOURCES
    src/engine/CryptoHash.cpp
    src/engine/Compressor.cpp
    src/engine/Catalog.cpp
    src/engine/BackupEngine.cpp
    src/engine/RestoreEngine.cpp
    src/engine/HealthChecker.cpp
    src/engine/ActivityLog.cpp
    src/engine/TaskScheduler.cpp
    src/engine/ShellAssociation.cpp
    src/engine/SystemTools.cpp
    src/engine/SystemImageEngine.cpp
    src/engine/RangeCoder.cpp
    src/engine/LzmaEngine.cpp
    src/engine/FastCDC.cpp
    src/engine/DeltaEngine.cpp
    src/engine/FormatFilter.cpp
)

set(MINIZ_SOURCES
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
)

set(ENGINE_LINK_LIBS "")
if(WIN32)
    list(APPEND ENGINE_LINK_LIBS
        bcrypt
        crypt32
        cabinet
        shell32
        user32
        ole32
        comctl32
        advapi32
        ws2_32
        iphlpapi
    )
else()
    find_package(Threads REQUIRED)
    find_package(OpenSSL REQUIRED)
    find_package(CURL QUIET)
    list(APPEND ENGINE_LINK_LIBS Threads::Threads OpenSSL::Crypto)
    if(CURL_FOUND)
        list(APPEND ENGINE_LINK_LIBS CURL::libcurl)
        add_compile_definitions(PDS_HAS_CURL=1)
    endif()
    if(NOT APPLE)
        list(APPEND ENGINE_LINK_LIBS dl)
    endif()
endif()

if(WIN32)
    set(UI_SOURCES
        src/main.cpp
        src/ui/AppUI.cpp
        src/ui/Localization.cpp
        third_party/imgui/imgui.cpp
        third_party/imgui/imgui_draw.cpp
        third_party/imgui/imgui_tables.cpp
        third_party/imgui/imgui_widgets.cpp
        third_party/imgui/imgui_demo.cpp
        third_party/imgui/backends/imgui_impl_win32.cpp
        third_party/imgui/backends/imgui_impl_dx11.cpp
    )

    option(BUILD_IMGUI_APP "Build legacy Dear ImGui executable" ON)

    if(BUILD_IMGUI_APP)
        add_executable(PreserveDataStudio WIN32
            ${UI_SOURCES}
            ${ENGINE_SOURCES}
            ${MINIZ_SOURCES}
            resources/app.rc
        )

        target_link_libraries(PreserveDataStudio
            d3d11
            dxgi
            d3dcompiler
            ${ENGINE_LINK_LIBS}
            gdi32
            gdiplus
        )
    endif()
else()
    option(BUILD_IMGUI_APP "Build legacy Dear ImGui executable (Windows-only)" OFF)
endif()

add_library(preserve_engine SHARED
    src/bridge/EngineBridge.cpp
    ${ENGINE_SOURCES}
    ${MINIZ_SOURCES}
)

target_compile_definitions(preserve_engine PRIVATE PDS_BUILD_DLL)
set_target_properties(preserve_engine PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET default
    CXX_VISIBILITY_PRESET default
)
if(MSVC)
    target_compile_options(preserve_engine PRIVATE /EHsc)
endif()

target_link_libraries(preserve_engine ${ENGINE_LINK_LIBS})

if(WIN32)
    add_executable(PreserveDataGuard WIN32
        src/guard/PreserveDataGuard.cpp
        src/engine/ShellAssociation.cpp
        resources/app.rc
    )

    target_link_libraries(PreserveDataGuard
        shell32
        user32
        comctl32
        advapi32
        winhttp
    )

    add_executable(PreserveDataEngine WIN32
        src/service/EngineDaemonMain.cpp
        ${ENGINE_SOURCES}
        ${MINIZ_SOURCES}
    )

    if(MSVC)
        target_compile_options(PreserveDataEngine PRIVATE /EHsc /O2 /MP)
    endif()

    target_link_libraries(PreserveDataEngine
        ${ENGINE_LINK_LIBS}
        psapi
        winhttp
    )
else()
    add_executable(PreserveDataEngine
        src/service/EngineDaemonMain.cpp
        ${ENGINE_SOURCES}
        ${MINIZ_SOURCES}
    )
    target_compile_options(PreserveDataEngine PRIVATE -O2)
    target_link_libraries(PreserveDataEngine ${ENGINE_LINK_LIBS})
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(test_engine
        tests/test_engine.cpp
        ${ENGINE_SOURCES}
        ${MINIZ_SOURCES}
    )

    target_link_libraries(test_engine ${ENGINE_LINK_LIBS})

    add_test(NAME EngineUnitTests COMMAND test_engine)
endif()

option(BUILD_INSTALLER "Build standalone Windows Setup installer stub" OFF)
if(BUILD_INSTALLER AND WIN32)
    add_executable(PreserveDataSetupStub WIN32
        src/installer/InstallerMain.cpp
        src/installer/installer.rc
        ${MINIZ_SOURCES}
    )
    if(MSVC)
        target_compile_options(PreserveDataSetupStub PRIVATE /EHsc /O2 /utf-8)
        # Manifest is embedded via installer.rc; prevent duplicate linker-generated manifest.
        target_link_options(PreserveDataSetupStub PRIVATE /MANIFEST:NO)
    endif()
    target_link_libraries(PreserveDataSetupStub
        advapi32
        comctl32
        dwmapi
        gdi32
        ole32
        shell32
        user32
        uuid
        uxtheme
    )
endif()
