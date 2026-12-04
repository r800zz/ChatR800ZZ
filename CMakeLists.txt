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
add_executable(ChatR800ZZ WIN32 main.cpp llama_backend.cpp api_server.cpp api_tls.cpp webxr_files.cpp gguf_download.cpp gguf_catalog.cpp ChatR800ZZ.rc)
target_include_directories(ChatR800ZZ PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/llama.cpp/vendor")
target_compile_features(ChatR800ZZ PRIVATE cxx_std_17)
target_compile_definitions(ChatR800ZZ PRIVATE UNICODE _UNICODE)
option(CHATR800ZZ_WRITE_DIAGNOSTIC_LOGS "Write llama-server diagnostics to the Windows temp folder" OFF)
if(CHATR800ZZ_WRITE_DIAGNOSTIC_LOGS)
  target_compile_definitions(ChatR800ZZ PRIVATE CHATR800ZZ_WRITE_DIAGNOSTIC_LOGS)
endif()
target_link_libraries(ChatR800ZZ PRIVATE openvino::runtime openvino::genai comdlg32 shell32 ole32 uuid user32 gdi32 imm32 comctl32 winhttp ws2_32 iphlpapi bcrypt crypt32 MbedTLS::mbedtls)
add_custom_command(TARGET ChatR800ZZ POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ChatR800ZZ>/licenses"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls-3.6.8/LICENSE"
    "$<TARGET_FILE_DIR:ChatR800ZZ>/licenses/Mbed-TLS.txt")
if(MSVC)
  target_compile_options(ChatR800ZZ PRIVATE /utf-8 /EHsc /W4)
endif()
