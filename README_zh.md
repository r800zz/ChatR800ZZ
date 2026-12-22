# ChatR800ZZ for Windows

[English](README.md) | [Русский](README_ru.md) | [Español](README_es.md) | [ภาษาไทย](README_th.md) | [中文](README_zh.md) | [한국어](README_ko.md) | [日本語](README_ja.md)

ChatR800ZZ 是一款 Windows x64 应用，可以在电脑上与本地语言模型聊天。它最初是为了试用电脑里的 Intel NPU 而开发的，现在也能在 CPU 和 GPU 上运行。

- 支持加载 GGUF 模型和 OpenVINO IR 格式的语言模型。应用内也提供了可下载的 GGUF 模型列表。
- 可通过 OpenVINO 使用 CPU、受支持的 Intel GPU 或 Intel NPU。GGUF 模型还可以通过 NVIDIA CUDA 或 Vulkan 后端运行。模型和设备的兼容性取决于可用的后端和驱动程序。
- 开启 **API Server** 后，同一台电脑或私有局域网中的 OpenAI 兼容客户端就能使用已加载的模型。默认本地 API 地址为 `http://127.0.0.1:8080/v1`。[API 设置](API_README.txt)
- 开启 **WebXR Server** 后，可以通过 HTTPS 提供指定文件夹中的内容。WebXR 默认端口为 `8443`。[WebXR 设置和证书](API_README.txt)

## 下载

[https://github.com/r800zz/ChatR800ZZ/releases/latest](https://github.com/r800zz/ChatR800ZZ/releases/latest)

## 独立聊天和 AI 服务器

可以直接在 ChatR800ZZ 中与模型聊天，也可以启动 **API Server**，让 ChatR800ZZ 为其他聊天应用提供本地 AI 服务。  
兼容 OpenAI API。

## 特色

### 多服务器
- AI LLM 服务器
- PC 应用程序服务器（仅限单个窗口）
- PC 网页浏览器服务器
- WebXR 服务器（HTTPS 服务器）

### 注重低配置电脑

ChatR800ZZ 针对低配置电脑设计，也可以使用 NPU。（低配置电脑建议使用 CPU，不建议使用 NPU。）  
没有昂贵游戏显卡的电脑也能使用。
ChatR800ZZ 还支持 NVIDIA CUDA 和 Vulkan，可以在高配置电脑上使用。

### 注重与 VR/AR/XR 的整合

- 我们希望将 AI 与 VR 连接起来。
- 我们希望将 VR 头显与电脑连接起来。

### R800ZZ 生态系统

我们的工作不限于开发一款 AI 服务器应用。  
ChatR800ZZ 是 R800ZZ 开发的众多应用之一。
这些应用相互协作，形成一个生态系统。

## 虚拟角色聊天网站

将虚拟角色聊天网站 [ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=cn) 连接到 ChatR800ZZ，即可将 ChatR800ZZ 用作本地 AI 服务器。

[![ChatVRM R800ZZ Edition](./jpeg/chatvrm.jpeg)](https://vr180g.com/chatvrm/?l=cn)

![API Server](./jpeg/apiserver.jpeg)

### Skip API key and model ID checks

如果希望其他应用通过 API 连接 ChatR800ZZ，又想省去配置 API 名称和 API 密钥的步骤，请勾选此复选框。  
即使启用此选项，API 也仅限局域网访问，无法通过互联网连接。

### API Server

要让其他应用通过 API 连接 R800ZZ，请勾选此复选框。  
兼容 OpenAI API。

### 在其他应用的设置中输入 ChatR800ZZ 的 URL

如果应用与 ChatR800ZZ 在同一台电脑上运行，请输入 `http://127.0.0.1:8080/v1`（也可以使用 AI LAN URL 中的地址）。  
如果从局域网内的另一台电脑连接，请输入 AI LAN URL 中显示的任一地址。  
例如，URL 可能是 `http://192.168.1.10:8080/v1`。  
局域网 URL 并非固定地址。重启 Wi-Fi 路由器或电脑后，URL 可能会改变。  
VR 头显上的 PICO Browser 和 Meta Quest Browser 会拦截 HTTP API 请求，因此无法连接。  
在 VR 头显上使用 [R800ZZbrowser for PICO/Meta](https://vr180g.com/browser/browser.php?l=cn) 时，只需在菜单中启用 **Allow HTTP API** 即可连接 ChatR800ZZ。

## PC Window Server

可以通过 VR 头显（PICO 或 Meta）、Android 平板电脑或手机，远程控制电脑上的任意窗口。
它与 PCVR 有一点相似。（与 PCVR 的区别在于，这不是 VR，而且只能控制单个窗口，而不是整个桌面。）
不使用 SteamVR。
提供两种客户端。使用时任选其一，「PCwindow」应用（APK）或 HTML 界面。  
[APK 客户端：PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_zh.md)  
[HTML 客户端](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## PC Browser Server

可以通过 VR 头显（PICO 或 Meta）、Android 平板电脑或手机，控制电脑上「ChatR800ZZ」内置的网页浏览器。
它与 PCVR 有一点相似。（与 PCVR 的区别在于，这不是 VR，而且只能控制网页浏览器，而不是整个桌面。）
不使用 SteamVR。
提供两种客户端。使用时任选其一，「PCwindow」应用（APK）或 HTML 界面。  
[APK 客户端：PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_zh.md)  
[HTML 客户端](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## 与网页应用和 VR 头显配合使用

ChatR800ZZ 内置 WebXR 服务器，可以在自己的电脑上托管网页应用，并通过 HTTPS 访问。网页聊天应用、浏览器游戏和 WebXR 游戏都可以用它来托管。

PICO Browser、Meta Quest Browser 和 Wolvic 等常见的 VR 头显浏览器可能会阻止 HTTPS 页面向局域网中的 HTTP API 服务器发送请求，导致网页应用难以连接到 ChatR800ZZ。

我也开发了一款 VR 头显浏览器。在 [适用于 PICO 和 Meta Quest 的 R800ZZbrowser](https://vr180g.com/browser/browser.php?l=cn) 菜单中开启 **Allow HTTP API**，即可让网页应用连接到 ChatR800ZZ。

## 选择 AI 设备
![设备选择界面](./jpeg/device.jpeg)  
要使用 AI 功能，请选择运行模型的设备。
你可以选择 CPU、Intel NPU，或 NVIDIA GPU 等图形处理器。
显存（VRAM）充足的 GPU 是理想选择，CPU 和 Intel NPU 也可以使用。
在我的电脑上，使用 CPU 也能进行 AI 聊天。
在我的电脑上，Intel NPU 最容易出错。我调整设置以降低内存占用后，它才正常运行。
使用 NVIDIA GPU 时，有时可以在 CUDA 和 Vulkan 之间选择。对于 NVIDIA GPU，通常首选 CUDA。

## 下载 AI 模型
![GGUF 下载选择界面](./jpeg/downloadgguf.jpeg)  
应用可以从 Hugging Face 搜索并下载模型，也可以从提供的几个选项中选择。  
1.5B、4B、7B、8B、14B 等数字表示模型的大小（参数数量）。  
数字越小，模型越容易正常运行，越不容易出错。  
模型太大时，无法运行。  
请先尝试 1.5B 之类的小型 AI 模型。

### AI 模型的性格
即使是文件名相同的 AI 模型，其性格也可能因发布者不同而存在很大差异。  
额外训练可以改变 AI 模型的性格。  
未经额外训练的基础模型可能过于严肃，在像朋友一样与 AI 聊天时可能会显得乏味。  
请用户自行了解各个模型擅长哪些语言，以及具有什么样的性格。

## 对话日志文件
单独使用 ChatR800ZZ 时，对话内容不会保存，关闭 ChatR800ZZ 后就会消失。  
用作 API 服务器时，是否保存取决于连接的聊天应用。

## AI 内存设置：System prompt、Max prompt、Min response、Max output
![AI 内存设置](./jpeg/aimemory.jpeg)

AI 每次都会失去记忆。  
继续对话也不会让 AI 变得更聪明。  
为了让 AI 看起来还记得之前的对话，ChatR800ZZ 每次都会发送已设置的指令和部分对话历史。

### System prompt
这是用于设定对话前提的指令。  
你也可以用它让 AI 扮演特定角色，或让 AI 了解你的情况。  
例如，写下「你是我最好的朋友，请用友好的语气和我说话」，AI 可能会遵循这条指令。  
当 ChatR800ZZ 用作 API 服务器，而连接的聊天应用发送了系统提示词时，ChatR800ZZ 会使用该应用发来的提示词，忽略自己的 System prompt。  
System prompt 太长会增加内存占用，使错误更容易发生。

### Max prompt
在当前版本中，单独使用 ChatR800ZZ 时，应用会保留部分对话，直至关闭。  
保留的文本量按 Max prompt 设置的 token 数计算。  
发送给 AI 的文本以 Max prompt 设置的 token 数为上限。  
发送给 AI 的对话历史可用的 token 数等于 Max prompt 减去 System prompt 所占的 token 数。  
NPU 可用的内存可能较少。若不设置成 384 之类的较小数值，可能会出现错误。  
Max prompt 越大，越容易出错。数值越小，AI 越容易忘记之前的对话。

### Min response

为 AI 的回复预留的 token 数。即使输入达到 Max prompt 的上限，也会为回复留出这么多空间。实际回复可能比这个数值短。  
例如，使用 GGUF 时，如果将 Max prompt 设为 1024、Min response 设为 128，就会为输入和回复共预留 1152 个 token。如果输入占用 1024 个 token，回复最多可用 128 个 token。输入越短，留给回复的空间就越多。  
如果需要更长的回复，而调高 Max output 后出现回复空间不足的错误，请同时调高 Min response 并点击 Load。增大该值可能会增加内存占用。

### Max output
指定 AI 可以生成的最大 token 数。  
如果 AI 的回复中途被截断，请调高这个数值。  
数值越大，越容易发生错误。数值越小，AI 的回复越容易被截断。  
如果你想让 AI 编写程序，请将这个数值调到 8000 或更高。

## 氛围式编程 / 文本文件输出
![Vibe coding settings](./jpeg/coding.jpeg)  
勾选 "Coding"，然后在提示词中要求 AI 将输出保存为文本文件。  
对于 HTML 文件，还可以让 AI 在网页浏览器中打开它。  
不需要此功能时，可以取消勾选 "Coding" 以节省内存。  
请调整 "Min response" 和 "Max output" 的设置。  
如需生成较长的内容，请增大这些设置值。  
上图中两项均设置为 9000。  
设置值过小或过大都可能导致错误。  
性能较低的电脑可能难以生成大文件。  
文件会保存到 "WebXR folder" 中显示的文件夹。  
勾选 "WebXR Server/PC Server" 后，可以创建 WebXR 游戏并在 VR 头显上运行。  
应用内置 HTTP 和 HTTPS 服务器，无需另行启动服务器。  
目前还不支持自动收集 JavaScript 错误。

## 在 Windows 上构建

将仓库及其锁定版本的依赖克隆到路径较短的目录中。

```bat
git -c core.longpaths=true clone --recurse-submodules https://github.com/r800zz/ChatR800ZZ.git
cd ChatR800ZZ
```

需要 Visual Studio 2022（安装「使用 C++ 的桌面开发」工作负载）、CMake、Git 和适用于 Windows x64 的 OpenVINO GenAI SDK。脚本默认在 `C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64` 查找 SDK。如需使用其他位置，请设置 `CHATR800ZZ_OPENVINO_SDK`。可通过 CUDA Toolkit 安装 OpenCL 头文件和导入库，也可以用 vcpkg 安装 `opencl:x64-windows` 并设置 `VCPKG_ROOT`。

```bat
build.bat
run.bat
```

构建脚本通过 `CUDA_PATH` 和 `VULKAN_SDK` 查找可选的 CUDA 和 Vulkan 工具链。首次构建会将随仓库提供的 Windows 补丁应用到指定版本的 llama.cpp。完整构建后，可运行 `build_app.bat`，利用已有的 llama.cpp 二进制文件重新构建应用。安装 Inno Setup 后，可以运行 `build_installer.bat` 生成 `installer\ChatR800ZZ_Setup.exe`。

源代码仓库和安装程序不包含模型权重。启动应用后请选择模型。[模型和设置说明](README.txt)

## 许可证

ChatR800ZZ 自身的源代码采用 [MIT 许可证](LICENSE)。依赖库和可再分发的运行时组件各自适用其许可证。构建时会将许可证文件复制到 `build\Release\licenses`，安装程序也会包含这个目录。
