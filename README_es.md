# ChatR800ZZ for Windows

[English](README.md) | [Русский](README_ru.md) | [Español](README_es.md) | [ภาษาไทย](README_th.md) | [中文](README_zh.md) | [한국어](README_ko.md) | [日本語](README_ja.md)

ChatR800ZZ es una aplicación para Windows x64 que permite conversar con modelos de lenguaje locales. Nació para probar la NPU de Intel de un PC y ahora también funciona con CPU y GPU.

- Carga modelos GGUF o modelos de lenguaje en formato OpenVINO IR. La aplicación también ofrece una lista de modelos GGUF para descargar.
- Elige OpenVINO para usar la CPU, una GPU Intel compatible o una NPU de Intel. Los modelos GGUF también pueden ejecutarse con los motores NVIDIA CUDA y Vulkan. La compatibilidad de los modelos y dispositivos depende del motor y los controladores disponibles.
- Activa **API Server** para usar el modelo cargado desde clientes compatibles con la API de OpenAI, en el mismo PC o en una red local privada. La URL local predeterminada de la API es `http://127.0.0.1:8080/v1`. [Configuración de la API](API_README.txt)
- Activa **WebXR Server** para servir por HTTPS el contenido de una carpeta de tu elección. El puerto predeterminado de WebXR es `8443`. [Configuración de WebXR y certificados](API_README.txt)

## Descarga

[https://github.com/r800zz/ChatR800ZZ/releases/latest](https://github.com/r800zz/ChatR800ZZ/releases/latest)

## Chat integrado y servidor de IA

Puedes conversar directamente en ChatR800ZZ. También puedes iniciar **API Server** para usar ChatR800ZZ como servidor local de IA para otras aplicaciones de chat.

## Sitio web de chat con avatar

[ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=es)

Puedes conectar esta aplicación de chat con avatar a ChatR800ZZ y usar ChatR800ZZ como servidor local de IA.

## PC Window Server

Permite controlar a distancia cualquier ventana del PC desde un visor de realidad virtual PICO o Meta, o desde una tableta o un teléfono Android.
Se parece un poco al PCVR. (Las diferencias con el PCVR son que esta función no es de realidad virtual y que solo permite controlar una ventana, en lugar de todo el escritorio.)
No utiliza SteamVR.
Hay dos opciones de cliente. Puedes usar la aplicación «PCwindow» (APK) o la interfaz HTML. Elige solo una.  
[Cliente APK: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_es.md)  
[Cliente HTML](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## PC Browser Server

Permite controlar el navegador web integrado en «ChatR800ZZ» en el PC desde un visor de realidad virtual PICO o Meta, o desde una tableta o un teléfono Android.
Se parece un poco al PCVR. (Las diferencias con el PCVR son que esta función no es de realidad virtual y que solo permite controlar el navegador web, en lugar de todo el escritorio.)
No utiliza SteamVR.
Hay dos opciones de cliente. Puedes usar la aplicación «PCwindow» (APK) o la interfaz HTML. Elige solo una.  
[Cliente APK: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_es.md)  
[Cliente HTML](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)


## Integración con aplicaciones web y visores de realidad virtual

ChatR800ZZ incorpora un servidor WebXR que permite alojar aplicaciones web en tu PC y acceder a ellas por HTTPS. Puedes usarlo para alojar aplicaciones de chat web, juegos de navegador y juegos WebXR.

Los navegadores habituales para visores de realidad virtual, como PICO Browser, Meta Quest Browser y Wolvic, pueden bloquear las solicitudes desde páginas HTTPS a servidores API HTTP de la red local. Esto puede dificultar que las aplicaciones web se conecten a ChatR800ZZ.

También desarrollé un navegador para visores de realidad virtual. En [R800ZZbrowser para PICO y Meta Quest](https://vr180g.com/browser/browser.php?l=es), activa **Allow HTTP API** en el menú para que una aplicación web pueda conectarse a ChatR800ZZ.

## Elegir un dispositivo para la IA
![Pantalla de selección del dispositivo](./jpeg/device.jpeg)  
Para usar las funciones de IA, elige un dispositivo en el que ejecutar el modelo.
Puedes elegir una CPU, una NPU de Intel o una GPU, como una de NVIDIA.
Lo ideal es usar una GPU con suficiente VRAM. También puedes usar una CPU o una NPU de Intel.
En mi equipo, el chat con IA también funcionó con la CPU.
En mi equipo, la NPU de Intel fue la que más errores dio. Solo funcionó después de que ajusté la configuración para reducir el consumo de memoria.
Con una GPU de NVIDIA, es posible que puedas elegir entre CUDA y Vulkan. CUDA suele ser la primera opción para las GPU de NVIDIA.

## Compilación en Windows

Clona el repositorio con las versiones fijadas de sus dependencias en una carpeta con una ruta corta.

```bat
git -c core.longpaths=true clone --recurse-submodules https://github.com/r800zz/ChatR800ZZ.git
cd ChatR800ZZ
```

Necesitas Visual Studio 2022 con la carga de trabajo «Desarrollo para el escritorio con C++», CMake, Git y el SDK de OpenVINO GenAI para Windows x64. Por defecto, los scripts buscan el SDK en `C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64`. Define `CHATR800ZZ_OPENVINO_SDK` si está en otra ubicación. Instala las cabeceras y la biblioteca de importación de OpenCL con CUDA Toolkit, o instala `opencl:x64-windows` en vcpkg y define `VCPKG_ROOT`.

```bat
build.bat
run.bat
```

La compilación usa `CUDA_PATH` y `VULKAN_SDK` para localizar las herramientas opcionales de CUDA y Vulkan. La primera compilación aplica el parche para Windows incluido a la versión fijada de llama.cpp. Después de compilar todo el proyecto, `build_app.bat` recompila la aplicación con los binarios de llama.cpp existentes. Si Inno Setup está instalado, `build_installer.bat` genera `installer\ChatR800ZZ_Setup.exe`.

El repositorio de código fuente y el instalador se distribuyen sin los pesos de los modelos. Selecciona un modelo después de iniciar la aplicación. [Detalles sobre los modelos y la configuración](README.txt)

## Licencia

El código fuente propio de ChatR800ZZ está disponible bajo la [licencia MIT](LICENSE). Las dependencias y los componentes de ejecución redistribuibles se rigen por sus propias licencias. La compilación copia los documentos de licencia en `build\Release\licenses` y el instalador incluye ese directorio.
