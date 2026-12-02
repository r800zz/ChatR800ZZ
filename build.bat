@echo off
setlocal
cd /d "%~dp0"
rem 20261128 - Fixed SDK path and local runtime deployment.
if not defined CHATR800ZZ_OPENVINO_SDK set "SDK=C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64"
if defined CHATR800ZZ_OPENVINO_SDK set "SDK=%CHATR800ZZ_OPENVINO_SDK%"
if not exist "%SDK%\setupvars.bat" (
  echo ERROR: setupvars.bat not found in "%SDK%"
  exit /b 2
)
set "OPENVINO_LIB_PATHS="
call "%SDK%\setupvars.bat"
if errorlevel 1 exit /b 3
rem 20261129 - Build llama.cpp before compiling the shared GUI.
call "%~dp0build_llama.bat"
if errorlevel 1 exit /b 8
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 4
cmake --build build --config Release
if errorlevel 1 exit /b 5
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0deploy_runtime.ps1" -Sdk "%SDK%" -Destination "%~dp0build\Release"
if errorlevel 1 exit /b 6
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0deploy_llama.ps1"
if errorlevel 1 exit /b 9
rem 20261130 - Do not copy model files into the runtime directory.
echo Build and local runtime deployment succeeded. Run build\Release\ChatR800ZZ.exe.

exit /b 0
