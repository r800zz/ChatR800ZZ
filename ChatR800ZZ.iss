; 20261130 - Per-user installer with runtime only; models are not bundled.
#define AppVersion "0.9"

[Setup]
AppId=ChatR800ZZ
AppName=ChatR800ZZ
AppVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\ChatR800ZZ
DefaultGroupName=ChatR800ZZ
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=installer
OutputBaseFilename=ChatR800ZZ_Setup_{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=ChatR800ZZ.ico
UninstallDisplayIcon={app}\ChatR800ZZ.exe
[Files]
Source: "build\Release\ChatR800ZZ.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\Release\*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\Release\plugins.xml"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "build\Release\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs
; 20261129 - Ship the resident llama.cpp backend with its DLLs.
Source: "build\Release\llama\*"; DestDir: "{app}\llama"; Flags: ignoreversion recursesubdirs createallsubdirs
; Keep the Visual C++ runtime local to the app and its isolated llama.cpp backends.
#ifdef VCRuntimeDir
Source: "{#VCRuntimeDir}\*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#VCRuntimeDir}\*.dll"; DestDir: "{app}\llama"; Flags: ignoreversion
Source: "{#VCRuntimeDir}\*.dll"; DestDir: "{app}\llama\cpu"; Flags: ignoreversion
Source: "{#VCRuntimeDir}\*.dll"; DestDir: "{app}\llama\cuda"; Flags: ignoreversion
Source: "{#VCRuntimeDir}\*.dll"; DestDir: "{app}\llama\vulkan"; Flags: ignoreversion
#endif
[Icons]
Name: "{group}\ChatR800ZZ"; Filename: "{app}\ChatR800ZZ.exe"; WorkingDir: "{app}"
