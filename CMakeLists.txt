cmake_minimum_required(VERSION 3.21)
project(HyperIslandApp VERSION 2.6.0 LANGUAGES CXX RC)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "MSVC x64 only (use the x64 Native Tools prompt / -A x64)")
endif()

set(HYPER_ORIGINAL "${CMAKE_SOURCE_DIR}/upstream/HyperLand-v2.cpp" CACHE FILEPATH "Untouched upstream source")
option(HYPER_VERIFY_OFFLINE "Fail the build if the exe imports any networking DLL" ON)
option(HYPER_SPARSE_IDENTITY "Embed the sparse-package identity manifest (see CHANGES.md)" OFF)

set(GEN_CPP "${CMAKE_BINARY_DIR}/gen/HyperIslandApp.cpp")
add_custom_command(OUTPUT "${GEN_CPP}"
  COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/tools/apply-conversion.ps1"
          -Src "${HYPER_ORIGINAL}" -Out "${GEN_CPP}"
  DEPENDS "${HYPER_ORIGINAL}" "${CMAKE_SOURCE_DIR}/tools/apply-conversion.ps1"
  COMMENT "Converting upstream HyperLand-v2.cpp -> HyperIslandApp.cpp" VERBATIM)

set(ICO "${CMAKE_BINARY_DIR}/res/HyperIslandApp.ico")
add_custom_command(OUTPUT "${ICO}"
  COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/res/make-icon.ps1"
          -Out "${ICO}" -LogoPng "${CMAKE_BINARY_DIR}/res/logo.png"
  DEPENDS "${CMAKE_SOURCE_DIR}/res/make-icon.ps1" VERBATIM)

add_executable(HyperIslandApp WIN32 "${GEN_CPP}" src/main.cpp res/HyperIslandApp.rc "${ICO}")
target_include_directories(HyperIslandApp PRIVATE src "${CMAKE_BINARY_DIR}/res" res)
target_compile_definitions(HyperIslandApp PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
if(HYPER_SPARSE_IDENTITY)
  target_compile_definitions(HyperIslandApp PRIVATE HYPER_SPARSE)
endif()
target_compile_features(HyperIslandApp PRIVATE cxx_std_20)
target_compile_options(HyperIslandApp PRIVATE /utf-8 /EHsc /permissive- /Zc:__cplusplus /MP /bigobj /W3 /wd4505
  $<$<CONFIG:Release>:/O2 /GL /Gy>)
set_property(TARGET HyperIslandApp PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_options(HyperIslandApp PRIVATE /MANIFEST:NO /ENTRY:wWinMainCRTStartup /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA
  $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>)
# winhttp, avrt, pdh dropped. dxguid is needed on MSVC for CLSID_D2D1GaussianBlur / CLSID_D2D1ColorMatrix.
target_link_libraries(HyperIslandApp PRIVATE user32 gdi32 shell32 ole32 oleaut32 advapi32 shcore d2d1 dwrite dwmapi
  windowscodecs runtimeobject windowsapp setupapi dxva2 iphlpapi winmm coremessaging uuid dxguid comctl32 crypt32)

if(EXISTS "${CMAKE_SOURCE_DIR}/LICENSE")
  add_custom_command(TARGET HyperIslandApp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:HyperIslandApp>/LICENSE")
endif()
if(HYPER_VERIFY_OFFLINE)
  add_custom_command(TARGET HyperIslandApp POST_BUILD
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/tools/verify-offline.ps1" -Exe "$<TARGET_FILE:HyperIslandApp>"
    COMMENT "Checking the exe has no networking imports" VERBATIM)
endif()
