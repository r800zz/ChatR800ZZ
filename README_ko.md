# ChatR800ZZ for Windows

[English](README.md) | [Русский](README_ru.md) | [Español](README_es.md) | [ภาษาไทย](README_th.md) | [中文](README_zh.md) | [한국어](README_ko.md) | [日本語](README_ja.md)

ChatR800ZZ는 로컬 언어 모델과 대화할 수 있는 Windows x64 앱입니다. PC의 Intel NPU를 써 보기 위해 만들기 시작했으며, 이제 CPU와 GPU에서도 실행할 수 있습니다.

- GGUF 모델과 OpenVINO IR 형식의 언어 모델을 불러올 수 있습니다. 앱에서 다운로드할 수 있는 GGUF 모델 목록도 제공합니다.
- CPU, 지원되는 Intel GPU 또는 Intel NPU를 사용하려면 OpenVINO를 선택하세요. GGUF 모델은 NVIDIA CUDA나 Vulkan 백엔드에서도 실행할 수 있습니다. 지원되는 모델과 장치는 사용 가능한 백엔드와 드라이버에 따라 달라집니다.
- **API Server**를 켜면 같은 PC나 사설 LAN의 OpenAI 호환 클라이언트에서 불러온 모델을 사용할 수 있습니다. 기본 로컬 API URL은 `http://127.0.0.1:8080/v1`입니다. [API 설정](API_README.txt)
- **WebXR Server**를 켜면 선택한 폴더의 콘텐츠를 HTTPS로 제공할 수 있습니다. 기본 WebXR 포트는 `8443`입니다. [WebXR 설정 및 인증서](API_README.txt)

## 다운로드

[https://github.com/r800zz/ChatR800ZZ/releases/latest](https://github.com/r800zz/ChatR800ZZ/releases/latest)

## 단독 채팅과 AI 서버

ChatR800ZZ에서 직접 대화할 수 있습니다. **API Server**를 시작하면 다른 채팅 앱에서 ChatR800ZZ를 로컬 AI 서버로 사용할 수도 있습니다.

## 아바타 채팅 웹사이트

[ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=kr)

이 아바타 채팅 앱을 ChatR800ZZ에 연결하고 ChatR800ZZ를 로컬 AI 서버로 사용할 수 있습니다.

## PC Window Server

VR 헤드셋(PICO 또는 Meta)이나 Android 태블릿·스마트폰에서 PC의 원하는 창을 원격으로 제어할 수 있습니다.
PCVR과 조금 비슷합니다. (PCVR과의 차이는 이 기능이 VR이 아니라는 점과, 데스크톱 전체가 아니라 개별 창만 제어한다는 점입니다.)
SteamVR을 사용하지 않습니다.
두 가지 클라이언트를 제공합니다. ‘PCwindow’ 앱(APK)과 HTML 인터페이스 중 하나를 선택해 사용합니다.  
[APK 클라이언트: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_ko.md)  
[HTML 클라이언트](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## PC Browser Server

VR 헤드셋(PICO 또는 Meta)이나 Android 태블릿·스마트폰에서 PC의 ‘ChatR800ZZ’에 내장된 웹 브라우저를 제어할 수 있습니다.
PCVR과 조금 비슷합니다. (PCVR과의 차이는 이 기능이 VR이 아니라는 점과, 데스크톱 전체가 아니라 웹 브라우저만 제어한다는 점입니다.)
SteamVR을 사용하지 않습니다.
두 가지 클라이언트를 제공합니다. ‘PCwindow’ 앱(APK)과 HTML 인터페이스 중 하나를 선택해 사용합니다.  
[APK 클라이언트: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_ko.md)  
[HTML 클라이언트](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## 웹 앱 및 VR 헤드셋과 연동

ChatR800ZZ에는 WebXR 서버가 내장되어 있습니다. PC에서 웹 채팅 앱, 브라우저 게임, WebXR 게임을 호스팅하고 HTTPS로 접속할 수 있습니다.

PICO Browser, Meta Quest Browser, Wolvic 등 주요 VR 헤드셋 브라우저는 HTTPS 페이지에서 로컬 네트워크의 HTTP API 서버로 보내는 요청을 차단할 수 있습니다. 이 경우 웹 앱에서 ChatR800ZZ에 연결하기 어려울 수 있습니다.

저는 VR 헤드셋용 브라우저도 개발했습니다. [PICO 및 Meta Quest용 R800ZZbrowser](https://vr180g.com/browser/browser.php?l=kr)의 메뉴에서 **Allow HTTP API**를 켜면 웹 앱을 ChatR800ZZ에 연결할 수 있습니다.

## AI에 사용할 장치 선택
![장치 선택 화면](./jpeg/device.jpeg)  
AI 기능을 사용하려면 모델을 실행할 장치를 선택합니다.
CPU, Intel NPU 또는 NVIDIA GPU 등의 그래픽 장치를 선택할 수 있습니다.
VRAM 용량이 큰 GPU가 이상적이지만 CPU나 Intel NPU도 사용할 수 있습니다.
제 환경에서는 CPU로도 AI 채팅을 할 수 있었습니다.
제 환경에서는 Intel NPU에서 오류가 가장 자주 발생했습니다. 메모리 사용량을 줄이도록 설정을 조정한 뒤에야 작동했습니다.
NVIDIA GPU에서는 CUDA와 Vulkan 중 하나를 선택할 수 있는 경우가 있습니다. NVIDIA GPU에서는 보통 CUDA를 먼저 선택합니다.

## Windows에서 빌드하기

버전이 고정된 종속성과 함께 저장소를 경로가 짧은 폴더에 복제합니다.

```bat
git -c core.longpaths=true clone --recurse-submodules https://github.com/r800zz/ChatR800ZZ.git
cd ChatR800ZZ
```

Visual Studio 2022의 ‘C++를 사용한 데스크톱 개발’ 워크로드와 CMake, Git, Windows x64용 OpenVINO GenAI SDK가 필요합니다. 스크립트는 기본적으로 `C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64`에서 SDK를 찾습니다. 다른 위치의 SDK를 사용하려면 `CHATR800ZZ_OPENVINO_SDK`를 설정하세요. CUDA Toolkit으로 OpenCL 헤더와 가져오기 라이브러리를 설치하거나, vcpkg로 `opencl:x64-windows`를 설치하고 `VCPKG_ROOT`를 설정합니다.

```bat
build.bat
run.bat
```

빌드 스크립트는 `CUDA_PATH`와 `VULKAN_SDK`를 통해 선택 사항인 CUDA 및 Vulkan 도구 모음을 찾습니다. 첫 빌드에서는 포함된 Windows 패치를 지정된 버전의 llama.cpp에 적용합니다. 전체 빌드 후에는 `build_app.bat`로 기존 llama.cpp 바이너리를 사용해 앱을 다시 빌드할 수 있습니다. Inno Setup이 설치되어 있다면 `build_installer.bat`로 `installer\ChatR800ZZ_Setup.exe`를 만들 수 있습니다.

소스 저장소와 설치 프로그램에는 모델 가중치가 포함되어 있지 않습니다. 앱을 시작한 후 모델을 선택하세요. [모델 및 설정 자세히 보기](README.txt)

## 라이선스

ChatR800ZZ 자체의 소스 코드는 [MIT 라이선스](LICENSE)로 공개됩니다. 종속성과 재배포용 런타임에는 각각의 라이선스가 적용됩니다. 빌드 시 라이선스 문서가 `build\Release\licenses`에 복사되며, 설치 프로그램에도 이 디렉터리가 포함됩니다.
