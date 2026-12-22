@echo off
setlocal
cd /d "%~dp0"
rem 20261129 - Package the existing build without a bundled model.
if not defined ISCC set "ISCC=%ProgramFiles%\Inno Setup 7\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 7\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
  echo ERROR: Inno Setup compiler not found.
  exit /b 1
)
if not defined VC_RUNTIME_DIR (
  set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
  call :find_vc_runtime
)
if not exist "%VC_RUNTIME_DIR%\msvcp140.dll" (
  echo ERROR: Visual C++ x64 redistributable DLLs not found. Set VC_RUNTIME_DIR to the Microsoft.VC143.CRT folder.
  exit /b 2
)
rem 20261130 - Package only application and runtime; models are user supplied.
for %%F in (ChatR800ZZ.exe openvino.dll openvino_genai.dll openvino_intel_npu_plugin.dll openvino_intel_cpu_plugin.dll openvino_tokenizers.dll) do (
  if not exist "build\Release\%%F" (
    echo ERROR: Missing build\Release\%%F - run build.bat first.
    exit /b 4
  )
)
for %%F in (llama-server.exe ggml-base.dll) do (
  if not exist "build\Release\llama\cpu\%%F" (
    echo ERROR: Missing GGUF CPU runtime %%F - run build.bat first.
    exit /b 4
  )
)
if not exist "build\Release\llama\cpu\ggml-cpu*.dll" (
  echo ERROR: Missing GGUF CPU backend DLL - run build.bat first.
  exit /b 4
)
"%ISCC%" "/DVCRuntimeDir=%VC_RUNTIME_DIR%" "%~dp0ChatR800ZZ.iss"
if errorlevel 1 exit /b 5
for /f "usebackq tokens=1-3" %%A in ("%~dp0ChatR800ZZ.iss") do (
  if "%%A %%B"=="#define AppVersion" (
    for %%F in ("installer\ChatR800ZZ_Setup_%%~C.exe") do echo Installer bytes: %%~zF
  )
)
 echo GitHub Releases requires each asset to be smaller than 2147483648 bytes.
exit /b 0

:find_vc_runtime
if not exist "%VSWHERE%" exit /b 1
for /f "delims=" %%I in ('call "%VSWHERE%" -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "VS_ROOT=%%I"
if not defined VS_ROOT exit /b 1
set "VC_REDIST_VERSION_FILE=%VS_ROOT%\VC\Auxiliary\Build\Microsoft.VCRedistVersion.default.txt"
if not exist "%VC_REDIST_VERSION_FILE%" exit /b 1
set /p "VC_REDIST_VERSION="<"%VC_REDIST_VERSION_FILE%"
set "VC_RUNTIME_DIR=%VS_ROOT%\VC\Redist\MSVC\%VC_REDIST_VERSION%\x64\Microsoft.VC143.CRT"
exit /b 0
