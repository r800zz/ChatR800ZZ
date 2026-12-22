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
OpenAI API Compatible.

## Features

### Multi-Server
- AI LLM Server
- PC Application Server (Single window only)
- PC Web Browser Server
- WebXR Server (HTTPS Server)

### Focus on low-spec PCs

ChatR800ZZ is designed for low-spec PCs and can also use an NPU. (On low-spec PCs, we recommend using the CPU and advise against using the NPU.)  
You can use it on a PC without an expensive gaming GPU.
It also supports NVIDIA CUDA and Vulkan for use on high-spec PCs.

### Focus on VR/AR/XR integration

- We aim to connect AI and VR.
- We aim to connect VR headsets and PCs.

### R800ZZ ecosystem

Our work goes beyond building a single AI server app.  
ChatR800ZZ is one of many apps made by R800ZZ.
These apps form an ecosystem and work together.

## Avatar Chat Website.

Connect the avatar chat website [ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=en) to ChatR800ZZ to use ChatR800ZZ as a local AI server.

[![ChatVRM R800ZZ Edition](./jpeg/chatvrm.jpeg)](https://vr180g.com/chatvrm/?l=en)

![API Server](./jpeg/apiserver.jpeg)

### Skip API key and model ID checks

Enable this checkbox if you want to connect another app to ChatR800ZZ via the API without having to configure the API name and API key.  
The API remains limited to the LAN even with this option enabled, so it cannot be accessed over the Internet.

### API Server

Enable this checkbox to connect another app to R800ZZ via the API.  
OpenAI API Compatible.

### Enter the ChatR800ZZ URL in the other app’s settings

If the app runs on the same PC as ChatR800ZZ, enter `http://127.0.0.1:8080/v1` (or use an AI LAN URL).  
From another PC on the LAN, enter one of the URLs shown under AI LAN URL.  
For example, the URL might be `http://192.168.1.10:8080/v1`.  
The LAN URL can change. Restarting the Wi-Fi router or the PC may change it.  
PICO Browser and Meta Quest Browser on VR headsets block HTTP API requests, so they cannot connect.  
On a VR headset, you can connect to ChatR800ZZ using [R800ZZbrowser for PICO/Meta](https://vr180g.com/browser/browser.php?l=en) by enabling **Allow HTTP API** in its menu.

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

## Download AI models
![GGUF download selection screen](./jpeg/downloadgguf.jpeg)  
The app lets you search and download models from Hugging Face. It also lets you choose from several options.  
Labels such as 1.5B, 4B, 7B, 8B, and 14B indicate the size of the model (its number of parameters).  
Smaller models are more likely to run without errors.  
If the model is too large, it will not run.  
Start with a small AI model, such as a 1.5B model.

### AI Model Personality
Even AI models with the same filename may have very different personalities depending on who distributes them.  
Additional training can change the personality of an AI model.  
Base models without additional training may be too serious and uninteresting for conversations with AI as a friend.  
Please research for yourself which languages each model excels at and what kind of personality it has.

## Conversation log files
When you use ChatR800ZZ on its own, the conversation is not saved and is lost when you close ChatR800ZZ.  
When you use ChatR800ZZ as an API server, this depends on the connected chat app.

## AI memory settings: System prompt, Max prompt, Min response, Max output
![AI memory settings](./jpeg/aimemory.jpeg)

The AI loses its memory each time.  
The AI does not get smarter as the conversation continues.  
To make it seem as if the AI remembers, ChatR800ZZ sends the configured instructions and part of the conversation history each time.

### System prompt
These instructions set the ground rules for the conversation.  
You can also use them to ask the AI to play a specific character or to tell the AI about yourself.  
For example, the AI may follow an instruction like “You are my best friend. Talk to me in a friendly way.”  
When ChatR800ZZ is used as an API server and the connected chat app sends a system prompt, ChatR800ZZ uses the prompt from that app and ignores its own System prompt.  
An excessively long System prompt increases memory usage, which makes errors more likely.

### Max prompt
With the current implementation, when you use ChatR800ZZ on its own, it keeps some of the conversation until you close the app.  
It keeps the amount of text specified by Max prompt, measured in tokens.  
It sends this text to the AI up to the number of tokens set in Max prompt.  
The token budget for the conversation history sent to the AI is Max prompt minus the tokens used by the System prompt.  
The NPU may have limited memory available. You may get errors unless you set a low value, such as 384.  
A higher Max prompt makes errors more likely. A lower value makes the AI more likely to forget earlier parts of the conversation.

### Min response

This is the number of tokens reserved for the AI’s reply. Even when the input reaches the Max prompt limit, this much room remains for the reply. The actual reply may be shorter.  
For example, with a GGUF model, setting Max prompt to 1024 and Min response to 128 reserves a total of 1152 tokens for the input and reply. If the input is 1024 tokens long, up to 128 tokens are available for the reply. A shorter input leaves more room for the reply.  
If you need a longer reply and increasing Max output results in an error about insufficient room for the reply, increase Min response as well and click Load. Raising the value may increase memory usage.

### Max output
Sets the maximum number of tokens the AI can generate.  
Increase this value if the AI’s reply is cut off.  
Higher values make errors more likely. Lower values make it more likely that the AI’s reply will be cut off.  
If you want the AI to write a program, set this to 8000 or higher.

## Vibe Coding / Text File Output
![Vibe coding settings](./jpeg/coding.jpeg)  
Enable the "Coding" checkbox and ask the AI to save its output as a text file.  
For HTML files, you can also ask the AI to open the file in your web browser.  
Turn off "Coding" when you do not need it to save memory.  
Adjust the "Min response" and "Max output" settings.  
Use higher values to generate longer output.  
The screenshot above shows both values set to 9000.  
Values that are too low or too high can cause errors.  
Generating large files can be difficult on less powerful PCs.  
Files are saved to the folder shown in "WebXR folder".  
Enable "WebXR Server/PC Server" to create WebXR games and run them on a VR headset.  
HTTP and HTTPS servers are built in, so there is no need to start a separate server.  
Automatic capture of JavaScript errors is currently unavailable.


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
