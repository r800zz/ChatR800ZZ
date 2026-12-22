cmake_minimum_required(VERSION 3.20)

# 20261130 - Rename the application target, keeping the existing build directory.
project(ChatR800ZZ LANGUAGES C CXX RC)
find_package(OpenVINO REQUIRED COMPONENTS Runtime)
find_package(OpenVINOGenAI REQUIRED)
set(ENABLE_PROGRAMS OFF CACHE BOOL "Build Mbed TLS tools" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "Build Mbed TLS tests" FORCE)
add_subdirectory(third_party/mbedtls-3.6.8 EXCLUDE_FROM_ALL)
# 20261129 - Local llama-server transport; keep OpenVINO GenAI linked as before.
# 20261129 - Local/LAN HTTP server shares the resident model worker.
set(webview2_version 1.0.3856.49)
set(webview2_archive "${CMAKE_CURRENT_BINARY_DIR}/webview2-${webview2_version}.zip")
set(webview2_sdk "${CMAKE_CURRENT_BINARY_DIR}/webview2-${webview2_version}/build/native")
if(NOT EXISTS "${webview2_sdk}/include/WebView2.h")
  file(DOWNLOAD
    "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/${webview2_version}/microsoft.web.webview2.${webview2_version}.nupkg"
    "${webview2_archive}"
    EXPECTED_HASH SHA256=bc0f76eb911b569838dc4aa8f8d325269b966bedb592863d26211aef3a099f1a
    TLS_VERIFY ON TIMEOUT 90)
  file(ARCHIVE_EXTRACT INPUT "${webview2_archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/webview2-${webview2_version}")
endif()
add_executable(ChatR800ZZ WIN32
  src/main.cpp
  src/chat_attachments.cpp
  src/unicode_ini.cpp
  src/llama_backend.cpp
  src/api_server.cpp
  src/api_tls.cpp
  src/webxr_files.cpp
  src/webxr_output.cpp
  src/browser_preview.cpp
  src/app_window_preview.cpp
  src/browser_audio.cpp
  src/gguf_download.cpp
  src/gguf_catalog.cpp
  ChatR800ZZ.rc)
target_include_directories(ChatR800ZZ SYSTEM PRIVATE "${webview2_sdk}/include")
target_link_libraries(ChatR800ZZ PRIVATE "${webview2_sdk}/x64/WebView2LoaderStatic.lib" version)
set_property(SOURCE ChatR800ZZ.rc APPEND PROPERTY OBJECT_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/browser_preview.html"
  "${CMAKE_CURRENT_SOURCE_DIR}/browser_preview_stream.js"
  "${CMAKE_CURRENT_SOURCE_DIR}/browser_preview_audio.js")
target_include_directories(ChatR800ZZ PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/llama.cpp/vendor")
target_compile_features(ChatR800ZZ PRIVATE cxx_std_17)
target_compile_definitions(ChatR800ZZ PRIVATE UNICODE _UNICODE)
option(CHATR800ZZ_WRITE_DIAGNOSTIC_LOGS "Write llama-server diagnostics to the Windows temp folder" OFF)
if(CHATR800ZZ_WRITE_DIAGNOSTIC_LOGS)
  target_compile_definitions(ChatR800ZZ PRIVATE CHATR800ZZ_WRITE_DIAGNOSTIC_LOGS)
endif()
target_link_libraries(ChatR800ZZ PRIVATE openvino::runtime openvino::genai comdlg32 shell32 ole32 oleaut32 urlmon uuid user32 gdi32 imm32 comctl32 winhttp ws2_32 iphlpapi bcrypt crypt32 mmdevapi d3d11 dwmapi windowscodecs windowsapp MbedTLS::mbedtls)
add_custom_command(TARGET ChatR800ZZ POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ChatR800ZZ>/licenses"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls-3.6.8/LICENSE"
    "$<TARGET_FILE_DIR:ChatR800ZZ>/licenses/Mbed-TLS.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_BINARY_DIR}/webview2-${webview2_version}/LICENSE.txt"
    "$<TARGET_FILE_DIR:ChatR800ZZ>/licenses/WebView2-SDK.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_BINARY_DIR}/webview2-${webview2_version}/NOTICE.txt"
    "$<TARGET_FILE_DIR:ChatR800ZZ>/licenses/WebView2-SDK-Notice.txt")
if(MSVC)
  target_compile_options(ChatR800ZZ PRIVATE /utf-8 /EHsc /W4)
endif()
