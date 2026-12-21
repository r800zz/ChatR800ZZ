@echo off
setlocal
cd /d "%~dp0"
rem 20261129 - Build the pinned upstream OpenVINO backend with the existing SDK environment.
set "SRC=%~dp0third_party\llama.cpp"
set "OUT=%~dp0build\llama-ov"
set "CLHPP=%~dp0third_party\OpenCL-CLHPP\include"
if not exist "%SRC%\ggml\src\ggml-openvino\CMakeLists.txt" (
  echo ERROR: Pinned llama.cpp source missing. Run git submodule update --init --recursive.
  exit /b 2
)
if not exist "%CLHPP%\CL\opencl.hpp" (
  echo ERROR: OpenCL C++ headers missing. Run git submodule update --init --recursive.
  exit /b 3
)
set "PATCH=%~dp0patches\llama-openvino-windows.patch"
git -C "%SRC%" apply --reverse --check "%PATCH%" >nul 2>&1
if errorlevel 1 (
  git -C "%SRC%" apply "%PATCH%"
  if errorlevel 1 exit /b 3
)
set "TOOLCHAIN="
if defined VCPKG_ROOT if exist "%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" set TOOLCHAIN="-DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake"
rem OpenCL headers and import library may be supplied by CUDA_PATH or vcpkg.
cmake -S "%SRC%" -B "%OUT%" -G "Visual Studio 17 2022" -A x64 %TOOLCHAIN% -DGGML_OPENVINO=ON -DGGML_BACKEND_DL=OFF -DGGML_NATIVE=OFF -DGGML_CUDA=OFF -DGGML_VULKAN=OFF -DBUILD_SHARED_LIBS=ON -DLLAMA_BUILD_SERVER=ON -DLLAMA_BUILD_COMMON=ON -DLLAMA_BUILD_TOOLS=ON -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_UI=OFF -DLLAMA_OPENSSL=OFF -DLLAMA_CONNECT=OFF "-DCHATR800ZZ_OPENCL_HPP_DIR=%CLHPP%"
if errorlevel 1 (
  echo ERROR: llama.cpp configuration failed. For missing OpenCL, install opencl:x64-windows in vcpkg and set VCPKG_ROOT.
  exit /b 4
)
cmake --build "%OUT%" --config Release --target llama-server
if errorlevel 1 exit /b 5
if not exist "%OUT%\bin\Release\llama-server.exe" (
  echo ERROR: llama-server.exe not found after build.
  exit /b 6
)
if not exist "%OUT%\bin\Release\ggml-openvino.dll" (
  echo ERROR: ggml-openvino.dll not found after build.
  exit /b 7
)
rem Build the GGUF CPU runtime without OpenVINO or GPU SDK dependencies.
call :native cpu OFF OFF OFF
if errorlevel 1 exit /b 12
rem 20261129 - Build optional native GPU runtimes separately from OpenVINO.
if defined CUDA_PATH if exist "%CUDA_PATH%\bin\nvcc.exe" (
  call :native cuda ON OFF ON
  if errorlevel 1 exit /b 10
) else echo WARNING: CUDA Toolkit not found; CUDA runtime not built.
if not defined CUDA_PATH echo WARNING: CUDA_PATH not set; CUDA runtime not built.
if defined VULKAN_SDK if exist "%VULKAN_SDK%\Bin\glslc.exe" (
  call :native vulkan OFF ON ON
  if errorlevel 1 exit /b 11
) else echo WARNING: Vulkan SDK glslc not found; Vulkan runtime not built.
if not defined VULKAN_SDK echo WARNING: VULKAN_SDK not set; Vulkan runtime not built.
exit /b 0

:native
set "NATIVEOUT=%~dp0build\llama-%~1"
cmake -S "%SRC%" -B "%NATIVEOUT%" -G "Visual Studio 17 2022" -A x64 -DGGML_OPENVINO=OFF -DGGML_BACKEND_DL=OFF -DGGML_NATIVE=OFF -DGGML_CUDA=%~2 -DGGML_VULKAN=%~3 -DGGML_CPU_REPACK=%~4 -DBUILD_SHARED_LIBS=ON -DLLAMA_BUILD_SERVER=ON -DLLAMA_BUILD_COMMON=ON -DLLAMA_BUILD_TOOLS=ON -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_UI=OFF -DLLAMA_OPENSSL=OFF -DLLAMA_CONNECT=OFF
if errorlevel 1 exit /b 1
cmake --build "%NATIVEOUT%" --config Release --target llama-server
if errorlevel 1 exit /b 2
if not exist "%NATIVEOUT%\bin\Release\llama-server.exe" exit /b 3
if not exist "%NATIVEOUT%\bin\Release\ggml-%~1.dll" exit /b 4
exit /b 0
