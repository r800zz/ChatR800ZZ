ChatR800ZZ / 20261130
Native Windows x64 local LLM chat and OpenAI-compatible API server.

See README.md for prerequisites and full build, app rebuild, and installer instructions.

Models are not bundled or copied by the build/installer. Download models separately.
Browse to a .gguf file or to openvino_model.xml in a complete OpenVINO IR directory.
Download GGUF... lists models and verifies the download before selecting it.
It defaults to the current model folder or the per-user ChatR800ZZ llm folder.
GGUF uses the resident llama.cpp server; IR uses OpenVINO GenAI.
Device lists each supported backend/device pair independently. XML filters out native
CUDA/Vulkan devices. If a selected device becomes unavailable, select another explicitly.
CPU/NPU/Intel GPU use OpenVINO. CUDA and Vulkan are separate native GPU entries.
No automatic backend substitution. NPU settings and model execution are unchanged.

Settings: %LOCALAPPDATA%\ChatR800ZZ\settings.ini. The old OVChat settings file is
copied once if the new settings file does not exist; old settings remain intact.
First launch without prior settings and Reset settings leave the model path blank.
Press Enter or leave Max prompt to apply changes within the loaded GGUF or
OpenVINO IR NPU prompt budget. The app displays the active limit and prompts you
to click Load for a higher limit. OpenVINO IR on CPU/GPU applies API prompt limit
changes without reloading.
Min response reserves additional GGUF/NPU context; Max output caps generation.
Load applies model, device, Min response and system prompt changes.
Thinking, Single line, font size, New chat, Stop and Settings retain existing behavior.
llama-server diagnostics stay in memory by default. For debugging, configure CMake
with -DCHATR800ZZ_WRITE_DIAGNOSTIC_LOGS=ON to write them to the Windows temp folder.

API: see API_README.txt. The public model ID is r800zz. Update the client model ID and API key.
Local and private LAN URLs are displayed; authentication and streaming are retained.

Installer: build_installer.bat (Inno Setup 7 or 6), output installer\ChatR800ZZ_Setup.exe.
No model files are included. The old installed OVChat is a separate product; no old
installation or model files are deleted. Keep accompanying runtime license notices.
For manual deployment, copy ChatR800ZZ.exe, runtime DLLs, plugins.xml if present,
licenses and the llama directory, not any old llm or OVChat.exe files.
