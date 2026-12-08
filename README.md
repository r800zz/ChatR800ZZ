# ChatR800ZZ for Windows

[English](README.md) | [Русский](README_ru.md) | [Español](README_es.md) | [ภาษาไทย](README_th.md) | [中文](README_zh.md) | [한국어](README_ko.md) | [日本語](README_ja.md)

ChatR800ZZ is a Windows x64 app for chatting with local language models. It started as a way to try the Intel NPU in a PC and now also runs on CPUs and GPUs.

- Load GGUF models or OpenVINO IR language models. The app also offers a list of GGUF models to download.
- Choose OpenVINO for a CPU, supported Intel GPU or Intel NPU. GGUF models can also run through the NVIDIA CUDA and Vulkan backends. Model and device support depends on the available backend and drivers.
- Enable **API Server** to use the loaded model from OpenAI-compatible clients on the same PC or a private LAN. The default local API URL is `http://127.0.0.1:8080/v1`. [API setup](API_README.txt)
- Enable **WebXR Server/PC Server** to serve a chosen folder over HTTPS. The default WebXR port is `8443`. [WebXR setup and certificates](API_README.txt)

## Download
[https://github.com/r800zz/ChatR800ZZ/releases/latest](https://github.com/r800zz/ChatR800ZZ/releases/latest)

## Standalone Chat and AI Server

You can chat directly in ChatR800ZZ. You can also start the **API Server** to use ChatR800ZZ as a local AI backend for other chat apps.

## Avatar Chat Website.
[ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/l=en)
You can connect this avatar chat app to ChatR800ZZ and use it as a local AI server.


## PC Window Server
Allows you to remotely control any window on your PC from a VR headset (PICO/Meta) or an Android tablet/smartphone.
It is somewhat similar to PCVR (though it differs in that it is not VR and is limited to individual windows rather than the entire desktop).
It does not use SteamVR.
Two client options are available. Use either the "PCwindow" APK or the HTML interface.  
[Client APK : PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README.md)  
[Client HTML](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## PC Browser Server
Allows you to control the web browser built into the "ChatR800ZZ" software on your PC from a VR headset (PICO/Meta) or an Android tablet/smartphone.
It is somewhat similar to PCVR (though it differs in that it is not VR and is limited to the web browser rather than the entire desktop).
It does not use SteamVR.
Two client options are available. Use either the "PCwindow" APK or the HTML interface.  
[Client APK : PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README.md)  
[Client HTML](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)


## Integration with Web Apps and VR Headsets

ChatR800ZZ includes a built-in WebXR server that hosts local web apps over HTTPS. You can use it to host web-based chat apps, browser games, and WebXR games on your PC.

Common VR headset browsers, including PICO Browser, Meta Quest Browser, and Wolvic, can block requests from HTTPS pages to HTTP API servers on your local network. This can make it difficult for web apps to connect to ChatR800ZZ.

I also developed a browser for VR headsets. With [R800ZZbrowser for PICO and Meta Quest](https://vr180g.com/browser/browser.php?l=en), you can connect a web app to ChatR800ZZ by turning on **Allow HTTP API** in the browser menu.

## Choose an AI device
![Device](./jpeg/device.jpeg)  
To use the AI features, select a device to run the model.
You can choose a CPU, an Intel NPU, or a GPU such as an NVIDIA GPU.
A GPU with plenty of VRAM is ideal, and you can also use a CPU or an Intel NPU.
On my system, AI chat worked on the CPU.
The Intel NPU was the most prone to errors on my system. It only worked after I adjusted the settings to reduce memory usage.
With an NVIDIA GPU, you may be able to choose between CUDA and Vulkan. CUDA is usually the first choice for NVIDIA GPUs.

## Build on Windows

Clone the repository into a short path with its pinned dependencies.

```bat
git -c core.longpaths=true clone --recurse-submodules https://github.com/r800zz/ChatR800ZZ.git
cd ChatR800ZZ
```

Use Visual Studio 2022 with the desktop C++ workload, CMake, Git, and the OpenVINO GenAI Windows x64 SDK. The scripts default to `C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64`. Set `CHATR800ZZ_OPENVINO_SDK` to use a different SDK location. Install the OpenCL headers and import library through the CUDA Toolkit or install `opencl:x64-windows` in vcpkg and set `VCPKG_ROOT`.

```bat
build.bat
run.bat
```

The build uses `CUDA_PATH` and `VULKAN_SDK` to find the optional CUDA and Vulkan toolchains. The first build applies the included Windows patch to the pinned llama.cpp source. After the full build, `build_app.bat` rebuilds the app with the existing llama.cpp binaries. With Inno Setup installed, `build_installer.bat` creates `installer\ChatR800ZZ_Setup_0.3.exe`.

The source repository and installer omit model weights. Select a model after launching the app. [Model and settings details](README.txt)

## License

ChatR800ZZ's own source is available under the [MIT License](LICENSE). The dependencies and redistributable runtimes have their own licenses. The build copies license documents into `build\Release\licenses`, and the installer includes that directory.
