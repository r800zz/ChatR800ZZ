ChatR800ZZ explicit GPU selection (20261130)
All detected CUDA/Vulkan devices are displayed for GGUF, even if the same physical
GPU also appears under OpenVINO or another backend. OpenVINO GPU entries are limited
to Intel GPU names. The native device ID is passed to llama-server with --device.
XML models show only OpenVINO entries. No automatic backend fallback or name matching.
The existing separated runtime directories remain: llama/, llama/cuda/, llama/vulkan/.
Use build_app.bat to rebuild only the GUI with the existing backends.
Use build.bat for a complete build. Review CUDA/runtime redistribution terms.
API, NPU memory options, Thinking, model context and generation code are preserved.
