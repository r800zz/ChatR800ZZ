# ChatR800ZZ for Windows

[English](README.md) | [Русский](README_ru.md) | [Español](README_es.md) | [ภาษาไทย](README_th.md) | [中文](README_zh.md) | [한국어](README_ko.md) | [日本語](README_ja.md)

ChatR800ZZ — приложение для Windows x64, в котором можно общаться с локальными языковыми моделями. Изначально оно создавалось, чтобы опробовать Intel NPU на ПК. Теперь оно также работает на центральных и графических процессорах.

- Загружайте модели GGUF и языковые модели в формате OpenVINO IR. В приложении также есть список GGUF-моделей, доступных для скачивания.
- Выберите OpenVINO для работы на CPU, поддерживаемом GPU Intel или Intel NPU. Модели GGUF можно запускать и через бэкенды NVIDIA CUDA и Vulkan. Совместимость моделей и устройств зависит от бэкенда и драйверов.
- Включите **API Server**, чтобы обращаться к загруженной модели из клиентов, совместимых с API OpenAI, на том же ПК или в частной локальной сети. Локальный URL API по умолчанию — `http://127.0.0.1:8080/v1`. [Настройка API](API_README.txt)
- Включите **WebXR Server**, чтобы раздавать содержимое выбранной папки по HTTPS. Порт WebXR по умолчанию — `8443`. [Настройка WebXR и сертификатов](API_README.txt)

## Скачать

[https://github.com/r800zz/ChatR800ZZ/releases/latest](https://github.com/r800zz/ChatR800ZZ/releases/latest)

## Самостоятельный чат и сервер ИИ

Можно общаться с моделью прямо в ChatR800ZZ. Чтобы использовать ChatR800ZZ как локальный сервер ИИ для других чат-приложений, запустите **API Server**.

## Веб-сайт чата с аватаром

[ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=ru)

Это приложение для общения с аватаром можно подключить к ChatR800ZZ и использовать ChatR800ZZ как локальный сервер ИИ.

## PC Window Server

Позволяет удалённо управлять любым окном на ПК с VR-гарнитуры PICO или Meta либо с планшета или смартфона на Android.
Это немного похоже на PCVR. (Отличия от PCVR в том, что это не VR и что управлять можно только отдельным окном, а не всем рабочим столом.)
SteamVR не используется.
Предусмотрены два варианта клиента. Выберите один из них — приложение PCwindow (APK) или интерфейс на HTML.  
[APK-клиент: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_ru.md)  
[HTML-клиент](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## PC Browser Server

Позволяет управлять веб-браузером, встроенным в «ChatR800ZZ» на ПК, с VR-гарнитуры PICO или Meta либо с планшета или смартфона на Android.
Это немного похоже на PCVR. (Отличия от PCVR в том, что это не VR и что управлять можно только веб-браузером, а не всем рабочим столом.)
SteamVR не используется.
Предусмотрены два варианта клиента. Выберите один из них — приложение PCwindow (APK) или интерфейс на HTML.  
[APK-клиент: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_ru.md)  
[HTML-клиент](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## Интеграция с веб-приложениями и VR-гарнитурами

Встроенный сервер WebXR позволяет размещать локальные веб-приложения на ПК и открывать их по HTTPS. Он подходит для веб-чатов, браузерных игр и игр WebXR.

Популярные браузеры для VR-гарнитур, в том числе PICO Browser, Meta Quest Browser и Wolvic, могут блокировать запросы с HTTPS-страниц к HTTP API в локальной сети. Из-за этого веб-приложениям бывает трудно подключиться к ChatR800ZZ.

Я также разработал браузер для VR-гарнитур. В [R800ZZbrowser для PICO и Meta Quest](https://vr180g.com/browser/browser.php?l=ru) включите **Allow HTTP API** в меню, чтобы веб-приложение могло подключиться к ChatR800ZZ.

## Сборка под Windows

Клонируйте репозиторий вместе с зафиксированными версиями зависимостей в каталог с коротким путём.

```bat
git -c core.longpaths=true clone --recurse-submodules https://github.com/r800zz/ChatR800ZZ.git
cd ChatR800ZZ
```

Понадобятся Visual Studio 2022 с компонентом «Разработка классических приложений на C++», CMake, Git и OpenVINO GenAI SDK для Windows x64. По умолчанию скрипты ищут SDK в `C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64`. Чтобы указать другой путь, задайте переменную `CHATR800ZZ_OPENVINO_SDK`. Установите заголовочные файлы и библиотеку импорта OpenCL через CUDA Toolkit или установите пакет `opencl:x64-windows` через vcpkg и задайте переменную `VCPKG_ROOT`.

```bat
build.bat
run.bat
```

Для поиска необязательных инструментов сборки CUDA и Vulkan используются переменные `CUDA_PATH` и `VULKAN_SDK`. При первой сборке применяется входящий в репозиторий патч для Windows к зафиксированной версии llama.cpp. После полной сборки скрипт `build_app.bat` позволяет пересобрать приложение с уже готовыми бинарными файлами llama.cpp. Если установлен Inno Setup, скрипт `build_installer.bat` создаёт `installer\ChatR800ZZ_Setup.exe`.

Репозиторий и установщик поставляются без весов моделей. Выберите модель после запуска приложения. [Подробнее о моделях и настройках](README.txt)

## Лицензия

Собственный исходный код ChatR800ZZ доступен по [лицензии MIT](LICENSE). Для зависимостей и распространяемых компонентов среды выполнения действуют их собственные лицензии. Во время сборки файлы лицензий копируются в `build\Release\licenses`, а установщик включает этот каталог.
