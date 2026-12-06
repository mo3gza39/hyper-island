cmake_minimum_required(VERSION 3.21)
project(FluxIsland VERSION 3.0.0 LANGUAGES CXX RC)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "MSVC x64 only (use the x64 Native Tools prompt / -A x64)")
endif()

option(FLUX_VERIFY_OFFLINE "Fail the build if the exe imports any networking DLL" ON)
option(FLUX_SPARSE_IDENTITY "Embed the sparse-package identity manifest (see CHANGES.md)" OFF)

set(ICO "${CMAKE_BINARY_DIR}/res/FluxIsland.ico")
add_custom_command(OUTPUT "${ICO}"
  COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/res/make-icon.ps1"
          -Out "${ICO}" -LogoPng "${CMAKE_BINARY_DIR}/res/logo.png"
  DEPENDS "${CMAKE_SOURCE_DIR}/res/make-icon.ps1" VERBATIM)

add_executable(FluxIsland WIN32 src/flux_island.cpp src/main.cpp res/FluxIsland.rc "${ICO}")
target_include_directories(FluxIsland PRIVATE src "${CMAKE_BINARY_DIR}/res" res)
target_compile_definitions(FluxIsland PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
if(FLUX_SPARSE_IDENTITY)
  target_compile_definitions(FluxIsland PRIVATE FLUX_SPARSE)
endif()
target_compile_features(FluxIsland PRIVATE cxx_std_20)
target_compile_options(FluxIsland PRIVATE /utf-8 /EHsc /permissive- /Zc:__cplusplus /MP /bigobj /W3 /wd4505
  $<$<CONFIG:Release>:/O2 /GL /Gy>)
set_property(TARGET FluxIsland PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_options(FluxIsland PRIVATE /MANIFEST:NO /ENTRY:wWinMainCRTStartup /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA
  $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>)
# No networking libraries. dxguid is needed for CLSID_D2D1GaussianBlur / CLSID_D2D1ColorMatrix.
target_link_libraries(FluxIsland PRIVATE user32 gdi32 shell32 ole32 oleaut32 advapi32 shcore d2d1 dwrite dwmapi
  windowscodecs runtimeobject windowsapp setupapi dxva2 iphlpapi winmm coremessaging uuid dxguid comctl32 crypt32)

if(EXISTS "${CMAKE_SOURCE_DIR}/LICENSE")
  add_custom_command(TARGET FluxIsland POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:FluxIsland>/LICENSE")
endif()
if(FLUX_VERIFY_OFFLINE)
  add_custom_command(TARGET FluxIsland POST_BUILD
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/tools/verify-offline.ps1" -Exe "$<TARGET_FILE:FluxIsland>"
    COMMENT "Checking the exe has no networking imports" VERBATIM)
endif()
