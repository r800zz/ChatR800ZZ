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
OpenAI API 호환.

## 특징

### 멀티 서버
- AI LLM 서버
- PC 애플리케이션 서버 (단일 창만 지원)
- PC 웹 브라우저 서버
- WebXR 서버 (HTTPS 서버)

### 저사양 PC 중시

ChatR800ZZ는 저사양 PC에 맞춰 설계되었으며 NPU도 사용할 수 있습니다. (저사양 PC에서는 CPU 사용을 권장하며 NPU 사용은 권장하지 않습니다.)  
고가의 게이밍 GPU가 없는 PC에서도 사용할 수 있습니다.
NVIDIA CUDA와 Vulkan도 지원해 고사양 PC에서도 사용할 수 있습니다.

### VR/AR/XR 연동 중시

- AI와 VR의 연결을 지향합니다.
- VR 헤드셋과 PC의 연결을 지향합니다.

### R800ZZ 생태계

AI 서버 앱 하나를 만드는 데서 그치지 않습니다.  
ChatR800ZZ는 R800ZZ가 만든 여러 앱 중 하나입니다.
이 앱들은 서로 연동되는 생태계를 이룹니다.

## 아바타 채팅 웹사이트

아바타 채팅 웹사이트 [ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=kr)을 ChatR800ZZ에 연결하면 ChatR800ZZ를 로컬 AI 서버로 사용할 수 있습니다.

[![ChatVRM R800ZZ Edition](./jpeg/chatvrm.jpeg)](https://vr180g.com/chatvrm/?l=kr)

![API Server](./jpeg/apiserver.jpeg)

### Skip API key and model ID checks

다른 앱에서 API로 ChatR800ZZ에 연결할 때 API 이름과 API 키를 설정하는 번거로움을 줄이려면 이 확인란을 선택합니다.  
이 옵션을 켜도 API는 LAN에서만 사용할 수 있으므로 인터넷을 통해 연결할 수 없습니다.

### API Server

다른 앱에서 API로 R800ZZ에 연결하려면 이 확인란을 선택합니다.  
OpenAI API 호환.

### 다른 앱의 설정에 ChatR800ZZ URL 입력하기

앱이 ChatR800ZZ와 같은 PC에서 실행되는 경우 `http://127.0.0.1:8080/v1`을 입력합니다(AI LAN URL의 주소도 사용할 수 있습니다).  
LAN에 있는 다른 PC에서 연결할 때는 AI LAN URL에 표시된 주소 중 하나를 입력합니다.  
예를 들어 `http://192.168.1.10:8080/v1`과 같은 URL을 사용합니다.  
LAN URL은 변경될 수 있습니다. Wi-Fi 공유기나 PC를 다시 시작하면 URL이 바뀔 수 있습니다.  
VR 헤드셋의 PICO Browser와 Meta Quest Browser는 HTTP API 요청을 차단하므로 연결할 수 없습니다.  
VR 헤드셋에서 [R800ZZbrowser for PICO/Meta](https://vr180g.com/browser/browser.php?l=kr)의 메뉴에 있는 **Allow HTTP API**를 켜면 ChatR800ZZ에 연결할 수 있습니다.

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

## AI 모델 다운로드
![GGUF 다운로드 선택 화면](./jpeg/downloadgguf.jpeg)  
Hugging Face에서 모델을 검색하고 다운로드할 수 있습니다. 제공되는 몇 가지 옵션 중에서 선택할 수도 있습니다.  
1.5B, 4B, 7B, 8B, 14B 등의 숫자는 모델의 크기(파라미터 수)를 나타냅니다.  
이 숫자가 작을수록 오류가 적고 모델이 작동하기 쉽습니다.  
모델이 너무 크면 작동하지 않습니다.  
처음에는 1.5B처럼 작은 AI 모델부터 사용해 보세요.

### AI 모델의 성격
파일 이름이 같은 AI 모델이라도 배포자에 따라 성격이 크게 다를 수 있습니다.  
추가 학습을 통해 AI 모델의 성격이 달라질 수 있습니다.  
추가 학습을 하지 않은 기본 모델은 AI와 친구처럼 대화하기에는 너무 진지하고 재미없을 수 있습니다.  
각 모델이 어떤 언어에 강하고 어떤 성격을 가지고 있는지는 사용자가 직접 조사해 주십시오.

## 대화 로그 파일
ChatR800ZZ만 사용하면 대화 내용이 저장되지 않으며, ChatR800ZZ를 종료하면 사라집니다.  
API 서버로 사용할 때는 연결한 채팅 앱에 따라 달라집니다.

## AI 메모리 설정: System prompt, Max prompt, Min response, Max output
![AI 메모리 설정](./jpeg/aimemory.jpeg)

AI는 매번 기억을 잃습니다.  
대화를 계속해도 AI가 더 똑똑해지지는 않습니다.  
AI가 이전 대화를 기억하는 것처럼 보이도록 ChatR800ZZ는 매번 설정한 지침과 대화 기록의 일부를 보냅니다.

### System prompt
대화의 전제가 되는 지침입니다.  
AI에 특정 캐릭터 역할을 맡기거나 사용자에 대한 정보를 알려 주는 데도 사용할 수 있습니다.  
예를 들어 “당신은 제 가장 친한 친구입니다. 친근하게 말해 주세요.”라고 쓰면 AI가 그 지침을 따를 수 있습니다.  
ChatR800ZZ를 API 서버로 사용할 때 연결된 채팅 앱이 시스템 프롬프트를 보내면, ChatR800ZZ의 System prompt는 무시하고 채팅 앱에서 보낸 설정을 사용합니다.  
System prompt가 너무 길면 메모리 사용량이 늘어 오류가 발생하기 쉬워집니다.

### Max prompt
현재 버전에서는 ChatR800ZZ만 사용하는 경우 앱을 종료할 때까지 대화의 일부를 보관합니다.  
Max prompt에 설정한 토큰 수만큼의 텍스트를 보관합니다.  
그리고 Max prompt에 설정한 토큰 수를 한도로 텍스트를 AI에 보냅니다.  
AI에 보내는 대화 기록에 사용할 수 있는 토큰 수는 Max prompt에서 System prompt가 차지하는 토큰 수를 뺀 값입니다.  
NPU에서 사용할 수 있는 메모리가 적을 수 있습니다. 384처럼 낮은 값을 설정하지 않으면 오류가 발생할 수 있습니다.  
Max prompt가 크면 오류가 발생하기 쉽고, 작으면 AI가 이전 대화를 잊기 쉽습니다.

### Min response

AI의 응답을 위해 확보해 두는 토큰 수입니다. 입력이 Max prompt의 한도까지 차도 이만큼의 공간이 응답용으로 남습니다. 실제 응답은 이 값보다 짧을 수 있습니다.  
예를 들어 GGUF에서 Max prompt를 1024, Min response를 128로 설정하면 입력과 응답을 합쳐 1152토큰의 공간을 확보합니다. 입력이 1024토큰이면 응답에 최대 128토큰을 쓸 수 있습니다. 입력이 짧을수록 응답에 사용할 수 있는 공간이 늘어납니다.  
긴 응답이 필요해 Max output을 늘렸을 때 응답 공간이 부족하다는 오류가 나오면 Min response도 늘리고 Load를 누릅니다. 값을 늘리면 메모리 사용량이 증가할 수 있습니다.

### Max output
AI가 생성할 수 있는 최대 토큰 수를 지정합니다.  
AI의 응답이 중간에 끊기면 이 값을 늘립니다.  
값이 크면 오류가 발생하기 쉽고, 값이 작으면 AI의 응답이 중간에 끊기기 쉽습니다.  
AI에 프로그램을 작성하게 하려면 8000 이상으로 설정해야 합니다.

## 바이브 코딩 / 텍스트 파일 출력
![Vibe coding settings](./jpeg/coding.jpeg)  
"Coding" 체크박스를 켜고 AI에 프롬프트로 요청하면 결과를 텍스트 파일로 저장할 수 있습니다.  
HTML 파일은 AI에 요청하여 웹 브라우저에서 열 수도 있습니다.  
필요하지 않을 때 "Coding"을 끄면 메모리를 절약할 수 있습니다.  
"Min response"와 "Max output" 값을 조정해야 합니다.  
긴 내용을 출력하려면 더 큰 값을 설정하세요.  
위 스크린샷에서는 두 값 모두 9000으로 설정되어 있습니다.  
설정값이 너무 작거나 너무 크면 오류가 발생할 수 있습니다.  
성능이 낮은 PC에서는 큰 파일을 생성하기 어려울 수 있습니다.  
파일은 "WebXR folder"에 표시된 폴더에 저장됩니다.  
"WebXR Server/PC Server" 체크박스를 켜면 WebXR 게임을 만들어 VR 헤드셋에서 실행할 수 있습니다.  
HTTP 및 HTTPS 서버가 내장되어 있어 별도의 서버를 시작할 필요가 없습니다.  
현재 JavaScript 오류를 자동으로 수집하는 기능은 제공되지 않습니다.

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
