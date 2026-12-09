cmake_minimum_required(VERSION 3.20)

project(ViceCam VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enforce static MSVC runtime (/MT in Release, /MTd in Debug) across all targets
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG        v1.3.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(minhook)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.93.1
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(imgui_dx12 STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp"
)
target_include_directories(imgui_dx12 PUBLIC
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
)
# The backend would poll XInput itself (through our hook, and stalling on empty slots).
target_compile_definitions(imgui_dx12 PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)

add_library(ViceCam SHARED
    src/dllmain.cpp
    src/config.h
    src/config.cpp
    src/camera.h
    src/camera.cpp
    src/waypoints.h
    src/waypoints.cpp
    src/rage/vise_sdk.h
    src/rage/fault_guard.h
    src/rage/fault_guard.cpp
    src/rage/inline_hook.h
    src/rage/inline_hook.cpp
    src/rage/script_scheduler.h
    src/rage/rage_runtime.h
    src/rage/rage_runtime.cpp
    src/rage_cam_session.h
    src/rage_cam_session.cpp
    src/freecam.h
    src/freecam.cpp
    src/input.h
    src/input.cpp
    src/inspector.h
    src/inspector.cpp
    src/overlay.h
    src/overlay.cpp
    src/dxgi_hook.h
    src/dxgi_hook.cpp
    src/vtable_indices.h
    src/vtable_check.c
    src/version.h
    assets/vicecam_asi.rc
)

set_target_properties(ViceCam PROPERTIES
    C_STANDARD 11
    COMPILE_WARNING_AS_ERROR ON
    OUTPUT_NAME "ViceCam"
    PREFIX ""
    SUFFIX ".asi"
)

target_include_directories(ViceCam PRIVATE src third_party/vise)

set(VICECAM_DEFS WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_definitions(ViceCam PRIVATE ${VICECAM_DEFS})

if(MSVC)
    target_compile_options(ViceCam PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()

target_link_libraries(ViceCam PRIVATE
    minhook
    imgui_dx12
    d3d12.lib
    dxgi.lib
    dxguid.lib
)

# Standalone injector: dark Direct2D/DirectWrite GUI + CLI. Native Windows APIs only.
add_executable(ViceCamLauncher WIN32
    launcher/main.cpp
    launcher/inject.h
    launcher/inject.cpp
    launcher/cli.h
    launcher/targets.h
    launcher/targets.cpp
    launcher/processes.h
    launcher/processes.cpp
    launcher/ui.h
    launcher/ui.cpp
    launcher/launcher.manifest
    src/config.h
    src/config.cpp
)
target_compile_definitions(ViceCamLauncher PRIVATE ${VICECAM_DEFS})
set_target_properties(ViceCamLauncher PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ViceCamLauncher PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
target_link_libraries(ViceCamLauncher PRIVATE
    d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib ole32.lib version.lib
    comdlg32.lib shell32.lib user32.lib gdi32.lib)

# Local DX12 test host for live checks (build output only, never packaged).
add_executable(ViceCamTestHost WIN32 tests/dx12_test_host.cpp)
target_compile_definitions(ViceCamTestHost PRIVATE ${VICECAM_DEFS})
set_target_properties(ViceCamTestHost PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ViceCamTestHost PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
target_link_libraries(ViceCamTestHost PRIVATE d3d12.lib dxgi.lib)
add_dependencies(ViceCamTestHost ViceCam ViceCamLauncher)

# Self-checks: config, input curves, RAGE Z-up camera math, standalone runtime, session natives, waypoints.
enable_testing()
add_executable(vicecam_tests
    tests/vicecam_tests.cpp
    src/config.cpp
    src/camera.cpp
    src/waypoints.cpp
    src/rage/fault_guard.cpp
    src/rage/inline_hook.cpp
    src/rage/rage_runtime.cpp
    src/rage_cam_session.cpp
    launcher/targets.cpp
    launcher/processes.cpp
)
target_link_libraries(vicecam_tests PRIVATE version.lib)
target_include_directories(vicecam_tests PRIVATE src launcher third_party/vise)
set_target_properties(vicecam_tests PROPERTIES COMPILE_WARNING_AS_ERROR ON)
target_compile_definitions(vicecam_tests PRIVATE ${VICECAM_DEFS} VICECAM_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(MSVC)
    target_compile_options(vicecam_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME vicecam_tests COMMAND vicecam_tests)
