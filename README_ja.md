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
OpenAI API 互換。

## 特色

### マルチサーバー
- AI LLM Server
- PCアプリケーションサーバー(Windowひとつのみ)
- PCウェブブラウザサーバー
- WebXRサーバー(HTTPSサーバー)

### 低スペックのパソコン重視

低スペックに合わせておりNPUも使えます。(低スペックならCPUを推奨しNPUは推奨しません。)  
高価なゲーミングGPUがないパソコンでも使えます。
且つ、NVIDIA CUDA、Vulkanにも対応してハイスペックのパソコンにも対応します。

### VR/AR/XRとの関連を重視

- AIとVRをつなげることを考えています。
- VRゴーグルとパソコンをつなげることを考えています。

### R800ZZエコシステム

AIサーバーというたったひとつのアプリを作って終わりではありません。  
数多くのR800ZZ製アプリの中のひとつです。
数多くのアプリが連携するエコシステムを持っています。

## アバターチャットのウェブサイト

アバターチャットサイトの[ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=jp)をChatR800ZZに接続し、ChatR800ZZをローカルAIサーバーとして利用できます。

[![ChatVRM R800ZZ Edition](./jpeg/chatvrm.jpeg)](https://vr180g.com/chatvrm/?l=jp)

![API Server](./jpeg/apiserver.jpeg)

### Skip API key and model ID checks

他のアプリからAPIでChatR800ZZにつなぐ時、API名 と APIキーの設定をするのが面倒な場合にチェックボックスをオンにします。  
オンの設定でもLAN専用なのでインターネット経由で接続されることはありません。

### API Server

他のアプリからAPIでR800ZZにつなぐ場合にチェックボックスをオンにします。  
OpenAI API 互換。

### 他のアプリの設定でChatR800ZZのURLを入力する。

ChatR800ZZをインストールしたパソコンと同じパソコンにアプリがある場合は、`http://127.0.0.1:8080/v1` を入力します。(またはAI LAN URL)  
LAN内の別のパソコンからは、AI LAN URLに表示されているURLのどれかを入力します。  
例えば、`http://192.168.1.10:8080/v1` のようなURLになります。  
LAN URLは固定ではありません。Wi-Fiルーターまたはパソコンを再起動すればURLが変わることがあります。  
VRゴーグルのPICOブラウザ/Meta QuestブラウザではHTTP APIをブロックしているのでアクセスできません。  
VRゴーグルでは[R800ZZbrowser for PICO/Meta](https://vr180g.com/browser/browser.php?l=jp)でメニューの「Allow HTTP API」のチェックボックスをオンにすればChatR800ZZに接続できます。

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

## AIモデルのダウンロード
![GGUFダウンロード選択画面](./jpeg/downloadgguf.jpeg)  
Hugging Faceから検索してダウンロードする機能も付けていますが、いくつかの選択肢からも選べるようにしています。  
1.5B、4B、7B、8B、14Bなどはモデルの大きさ(パラメーター数)を表しています。  
この数値が小さいほどエラーが出にくく動作しやすくなります。  
この数値が大きすぎると動作しません。  
最初は1.5Bのような小さいAIモデルから試してください。

### AIモデルの性格
同じファイル名のAIモデルであっても配布者によって性格が大きく異なることがあります。  
AIモデルが追加トレーニングされていれば性格は変わります。  
追加トレーニングされていないベースモデルはAIと友達のように会話するには真面目すぎて面白くないかも知れません。  
どのモデルがどの言語に強くてどんな性格をしているかという情報はユーザー自身で調べてください。

## 会話ログファイル
ChatR800ZZ本体のみで使う場合は一度ChatR800ZZを終了すると会話内容は記録されず消えます。  
APIサーバーとして使う場合は接続したチャットソフトに依存します。

## AIのメモリの設定 : System prompt , Max prompt , Min response , Max output
![AIのメモリの設定](./jpeg/aimemory.jpeg)  

AIは毎回記憶喪失になります。  
会話を続けてもAIは賢くなりません。  
記憶喪失になっていないように見せるために設定した内容と会話履歴の一部を毎回送ります。

### System prompt
会話の前提となる設定内容です。  
AIに特定のキャラクターに成りきってもらいたいとか、ユーザーのことを知って欲しい場合にも使えます。　　
例えば「あなたは私の親友としてフレンドリーに話してください。」のように書いておけばAIが従う可能性があります。  
APIサーバーとして使う場合は、接続したチャットソフトがSystem promptを送ってきた場合はChatR800ZZのSystem promptを無視して接続ソフト側の設定を使います。  
System promptが長すぎるとメモリ消費量が増えるためエラーが出やすくなります。

### Max prompt
現在の仕様ではChatR800ZZは本体のみで使う場合、ChatR800ZZを終了するまである程度の会話を保持します。  
Max promptで設定したトークンの量を保持します。  
そしてMax promptで設定したトークンを限度としてAIに渡します。  
AIに渡す会話履歴は Max promptからSystem promptを引いたトークン量です。  
NPUは使えるメモリが少ない可能性があり、384 のように小さく設定しないとエラーが出るかも知れません。  
Max promptが大きいとエラーが出やすく、小さいとAIが以前の会話を忘れやすくなります。

### Min response

AIの返答用に確保しておくトークン数です。入力が Max prompt の上限まで埋まっても、この分の空きが返答用に残ります。実際の返答は、この数値より短くなることもあります。  
例えばGGUFで Max prompt を 1024、Min response を 128 にすると、入力と返答を合わせて 1152 トークン分の枠を確保します。入力が 1024 トークンなら返答に使えるのは最大 128 トークンです。入力が短ければ、返答に使える枠は増えます。  
長い返答が必要で、Max output を増やしたときに返答用の枠が足りないというエラーが出たら、Min response も増やして Load を押します。値を増やすとメモリ使用量も増えることがあります。

### Max output
AIが出力する最大トークン数を指定します。
AIからの返事が途中で切れる場合は数値を大きくします。
大きくするとエラーが出やすく、小さくするとAIの返事が途中で切れやすくなります。
もしAIにプログラムを書いて欲しい場合は 8000 とかあるいはそれ以上に大きくする必要があります。

## バイブコーディング/テキストファイル出力
![Vibe coding settings](./jpeg/coding.jpeg)  
"Coding"チェックボックスをオンにしてAIにプロンプトで指示すればテキストファイルの出力ができます。  
HTMLの場合はAIにHTMLファイルをウェブブラウザで開かせることもできます。  
必要ない時はオフにすればメモリを節約できます。  
"Min response" と "Max output" の調整が必要です。  
長文を出力するには値を大きく設定する必要があります。  
上の画像では9000を設定しています。  
設定値が小さすぎても大きすぎてもエラーになります。  
パソコンの性能が低いと大きいファイルの出力は難しいです。  
ファイル出力先は"WebXR folder"に表示されているフォルダです。  
"WebXR Server/PC Server"チェックボックスをオンにすればWebXRゲームを作ってVRゴーグルで実行することも可能です。  
HTTPSサーバーとHTTPサーバーは内蔵しているので別途起動する手間はありません。  
現在Javascriptエラーを自動取得する機能はありません。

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
