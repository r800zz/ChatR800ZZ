# ChatR800ZZ for Windows

[English](README.md) | [Русский](README_ru.md) | [Español](README_es.md) | [ภาษาไทย](README_th.md) | [中文](README_zh.md) | [한국어](README_ko.md) | [日本語](README_ja.md)

ChatR800ZZは、ローカル言語モデルと会話できるWindows x64向けアプリです。PCに搭載されたIntel NPUを試すために作り始め、現在はCPUやGPUでも動作します。

- GGUFモデルとOpenVINO IR形式の言語モデルを読み込めます。アプリ内の一覧からGGUFモデルをダウンロードすることもできます。
- CPU、対応するIntel GPU、Intel NPUを使う場合はOpenVINOを選びます。GGUFモデルはNVIDIA CUDAやVulkanのバックエンドでも動かせます。利用できるモデルやデバイスは、バックエンドとドライバーによって異なります。
- **API Server** をオンにすると、同じPCやプライベートLAN上のOpenAI互換クライアントから、読み込んだモデルを利用できます。ローカルAPI URLの初期値は `http://127.0.0.1:8080/v1` です。[APIの設定](API_README.txt)
- **WebXR Server** をオンにすると、指定したフォルダーの内容をHTTPSで配信できます。WebXRの既定ポートは `8443` です。[WebXRの設定と証明書](API_README.txt)

## ダウンロード

[https://github.com/r800zz/ChatR800ZZ/releases/latest](https://github.com/r800zz/ChatR800ZZ/releases/latest)

## 単独利用とAIサーバー

ChatR800ZZ単独でチャットできます。**API Server** を起動すると、他のチャットアプリからChatR800ZZをローカルAIサーバーとして利用できます。

## アバターチャットのウェブサイト

[ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=jp)

このアバターチャットをChatR800ZZに接続し、ChatR800ZZをローカルAIサーバーとして利用できます。

## PC Window Server

PICOやMetaのVRヘッドセット、またはAndroidタブレットやスマートフォンから、PC上の任意のウィンドウを遠隔操作できます。
PCVRに少し近いです。（PCVRとの相違点は、VRではないことと、デスクトップ全体ではなくウィンドウだけを操作することです。）
SteamVRは使用しません。
クライアントは2種類用意しています。「PCwindow」（APK）とHTML版のうち、どちらか一方を選んで使います。  
[APKクライアント：PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_ja.md)  
[HTMLクライアント](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## PC Browser Server

PICOやMetaのVRヘッドセット、またはAndroidタブレットやスマートフォンから、PC上の「ChatR800ZZ」に内蔵されたウェブブラウザーを操作できます。
PCVRに少し近いです。（PCVRとの相違点は、VRではないことと、デスクトップ全体ではなくウェブブラウザーだけを操作することです。）
SteamVRは使用しません。
クライアントは2種類用意しています。「PCwindow」（APK）とHTML版のうち、どちらか一方を選んで使います。  
[APKクライアント：PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_ja.md)  
[HTMLクライアント](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## ウェブアプリとVRゴーグルとの連携

ChatR800ZZにはWebXRサーバーが内蔵されています。ウェブベースのチャットアプリ、ブラウザーゲーム、WebXRゲームを自分のPCに置き、HTTPSで配信できます。

PICO Browser、Meta Quest Browser、Wolvicなど、VRゴーグル向けの主要なブラウザーでは、HTTPSページからLAN内のHTTP APIサーバーへのアクセスがブロックされる場合があります。その場合、ウェブアプリからChatR800ZZに接続しにくくなります。

VRゴーグル向けのブラウザーも開発しました。[PICO・Meta Quest向けR800ZZbrowser](https://vr180g.com/browser/browser.php?l=jp) のメニューで **Allow HTTP API** をオンにすると、ウェブアプリからChatR800ZZへ接続できます。

## AIに使うデバイスの選択
![デバイスの選択画面](./jpeg/device.jpeg)  
AI機能を使うには、モデルを実行するデバイスを選択します。
CPU、Intel NPU、NVIDIAなどのGPUを選べます。
VRAM容量の多いGPUが理想ですが、CPUやIntel NPUも使えます。
私の環境では、CPUでもAIチャットができました。
私の環境ではIntel NPUが最もエラーが出やすく、メモリ使用量を減らすよう設定を調整して初めて動作しました。
NVIDIAのGPUでは、CUDAとVulkanの両方から選べる場合があります。NVIDIAのGPUでは通常、CUDAを最初に選びます。

## Windowsでビルド

バージョンを固定した依存ライブラリと一緒に、パスの短いフォルダーへリポジトリをクローンします。

```bat
git -c core.longpaths=true clone --recurse-submodules https://github.com/r800zz/ChatR800ZZ.git
cd ChatR800ZZ
```

Visual Studio 2022の「C++によるデスクトップ開発」ワークロード、CMake、Git、Windows x64用のOpenVINO GenAI SDKを用意してください。スクリプトは既定で `C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64` を参照します。別の場所にSDKを入れた場合は `CHATR800ZZ_OPENVINO_SDK` を設定してください。OpenCLのヘッダーとインポートライブラリはCUDA Toolkitから導入できます。vcpkgを使う場合は `opencl:x64-windows` をインストールし、`VCPKG_ROOT` を設定してください。

```bat
build.bat
run.bat
```

ビルドスクリプトは、オプションのCUDA・Vulkan用ツールチェーンを探す際に `CUDA_PATH` と `VULKAN_SDK` を使います。初回ビルド時には、指定バージョンのllama.cppに同梱のWindows用パッチを適用します。全体をビルドした後は `build_app.bat` で既存のllama.cppバイナリを使ってアプリだけを再ビルドできます。Inno Setupがインストールされていれば、`build_installer.bat` で `installer\ChatR800ZZ_Setup.exe` を作成できます。

ソースリポジトリとインストーラーにモデルの重みは含まれていません。アプリを起動してからモデルを選んでください。[モデルと設定の詳細](README.txt)

## ライセンス

ChatR800ZZの自作部分のソースコードは [MITライセンス](LICENSE) で公開しています。依存ライブラリと再配布用ランタイムには、それぞれのライセンスが適用されます。ライセンス文書はビルド時に `build\Release\licenses` にコピーされ、そのディレクトリはインストーラーにも含まれます。
