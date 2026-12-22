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
Compatible con OpenAI API

## Características

### Multiservidor
- Servidor AI LLM
- Servidor de aplicaciones de PC (Solo una ventana)
- Servidor de navegador web de PC
- Servidor WebXR (Servidor HTTPS)

### Enfoque en equipos de especificaciones modestas

ChatR800ZZ está diseñado para equipos de especificaciones modestas y también puede usar una NPU. (En estos equipos, recomendamos usar la CPU y desaconsejamos usar la NPU.)  
Puedes usarlo en un PC sin una GPU costosa para juegos.
También es compatible con NVIDIA CUDA y Vulkan para su uso en equipos más potentes.

### Enfoque en la integración con VR/AR/XR

- Buscamos conectar la IA con la realidad virtual.
- Buscamos conectar los visores de realidad virtual con los PC.

### Ecosistema R800ZZ

Nuestro trabajo va más allá de crear una sola aplicación que funcione como servidor de IA.  
ChatR800ZZ es una de las muchas aplicaciones creadas por R800ZZ.
Estas aplicaciones forman un ecosistema y funcionan en conjunto.

## Sitio web de chat con avatar

Conecta el sitio web de chat con avatar [ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=es) a ChatR800ZZ para usar ChatR800ZZ como servidor local de IA.

[![ChatVRM R800ZZ Edition](./jpeg/chatvrm.jpeg)](https://vr180g.com/chatvrm/?l=es)

![API Server](./jpeg/apiserver.jpeg)

### Skip API key and model ID checks

Marca esta casilla si quieres conectar otra aplicación a ChatR800ZZ mediante la API sin tener que configurar el nombre ni la clave de la API.  
Con esta opción activada, la API sigue limitada a la red local, de modo que no se puede acceder a ella por Internet.

### API Server

Marca esta casilla para conectar otra aplicación a R800ZZ mediante la API.  
Compatible con OpenAI API

### Introduce la URL de ChatR800ZZ en la configuración de la otra aplicación

Si la aplicación se ejecuta en el mismo PC que ChatR800ZZ, introduce `http://127.0.0.1:8080/v1` (o usa una URL de AI LAN URL).  
Desde otro PC de la red local, introduce una de las direcciones que aparecen en AI LAN URL.  
Por ejemplo, la URL podría ser `http://192.168.1.10:8080/v1`.  
La URL de la red local puede cambiar. Si reinicias el router Wi-Fi o el PC, es posible que cambie.  
PICO Browser y Meta Quest Browser bloquean las solicitudes a API HTTP en los visores de realidad virtual, por lo que no pueden conectarse.  
En un visor de realidad virtual, puedes conectarte a ChatR800ZZ con [R800ZZbrowser for PICO/Meta](https://vr180g.com/browser/browser.php?l=es) si activas **Allow HTTP API** en su menú.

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

## Descargar modelos de IA
![Pantalla de selección de descarga de GGUF](./jpeg/downloadgguf.jpeg)  
La aplicación permite buscar y descargar modelos de Hugging Face. También puedes elegir entre varias opciones.  
Valores como 1.5B, 4B, 7B, 8B y 14B indican el tamaño del modelo (su número de parámetros).  
Cuanto menor sea este valor, más probable es que el modelo funcione sin errores.  
Si el modelo es demasiado grande, no funcionará.  
Empieza por un modelo de IA pequeño, como uno de 1.5B.

### Personalidad del modelo de IA
Incluso los modelos de IA con el mismo nombre de archivo pueden tener personalidades muy diferentes según quién los distribuya.  
El entrenamiento adicional puede cambiar la personalidad de un modelo de IA.  
Los modelos base sin entrenamiento adicional pueden ser demasiado serios y poco interesantes para conversar con la IA como con un amigo.  
Investigue por su cuenta en qué idiomas destaca cada modelo y qué tipo de personalidad tiene.

## Archivos del historial de conversación
Cuando usas ChatR800ZZ por sí solo, la conversación no se guarda y se pierde al cerrar la aplicación.  
Si lo usas como servidor de API, esto depende de la aplicación de chat conectada.

## Configuración de la memoria de la IA: System prompt, Max prompt, Min response, Max output
![Configuración de la memoria de la IA](./jpeg/aimemory.jpeg)

La IA pierde la memoria cada vez.  
La IA no se vuelve más inteligente a medida que avanza la conversación.  
Para que parezca que la IA recuerda la conversación, ChatR800ZZ le envía cada vez las instrucciones configuradas y parte del historial.

### System prompt
Estas instrucciones establecen las bases de la conversación.  
También puedes usarlas para pedir a la IA que interprete a un personaje concreto o para darle información sobre ti.  
Por ejemplo, la IA podría seguir una instrucción como «Eres mi mejor amigo. Háblame de forma amistosa».  
Cuando ChatR800ZZ funciona como servidor de API y la aplicación de chat conectada envía un mensaje de sistema, ChatR800ZZ usa el de esa aplicación e ignora su propio System prompt.  
Un System prompt demasiado largo aumenta el uso de memoria y hace más probable que se produzcan errores.

### Max prompt
En la versión actual, cuando usas ChatR800ZZ por sí solo, conserva parte de la conversación hasta que cierras la aplicación.  
Conserva la cantidad de texto en tokens que se establece en Max prompt.  
Envía ese texto a la IA hasta el límite de tokens indicado en Max prompt.  
El límite de tokens para el historial que se envía a la IA es Max prompt menos los tokens del System prompt.  
Puede que la NPU disponga de poca memoria. Es posible que aparezcan errores si no eliges un valor bajo, como 384.  
Cuanto mayor sea Max prompt, más probable es que se produzcan errores. Cuanto menor sea, más fácil es que la IA olvide partes anteriores de la conversación.

### Min response

Es el número de tokens que se reservan para la respuesta de la IA. Aunque la entrada alcance el límite de Max prompt, queda ese espacio para la respuesta. La respuesta puede ser más corta.  
Por ejemplo, con un modelo GGUF, si configuras Max prompt en 1024 y Min response en 128, se reservan 1152 tokens en total para la entrada y la respuesta. Si la entrada ocupa 1024 tokens, quedan hasta 128 para la respuesta. Una entrada más corta deja más espacio para la respuesta.  
Si necesitas una respuesta más larga y al aumentar Max output aparece un error por falta de espacio para la respuesta, aumenta también Min response y pulsa Load. Aumentar este valor puede elevar el uso de memoria.

### Max output
Indica el número máximo de tokens que puede generar la IA.  
Aumenta este valor si la respuesta de la IA se corta.  
Con valores mayores es más probable que aparezcan errores. Con valores menores es más probable que la respuesta se corte.  
Si quieres que la IA escriba un programa, configura un valor de 8000 o más.

## Vibe coding / Salida a archivos de texto
![Vibe coding settings](./jpeg/coding.jpeg)  
Activa la casilla "Coding" y pídele a la IA que guarde su respuesta en un archivo de texto.  
Si el archivo es HTML, también puedes pedirle a la IA que lo abra en tu navegador web.  
Desactiva "Coding" cuando no lo necesites para ahorrar memoria.  
Ajusta los valores de "Min response" y "Max output".  
Usa valores más altos para generar respuestas más largas.  
En la captura de arriba, ambos valores están configurados en 9000.  
Los valores demasiado bajos o demasiado altos pueden provocar errores.  
Generar archivos grandes puede resultar difícil en equipos menos potentes.  
Los archivos se guardan en la carpeta que aparece en "WebXR folder".  
Activa "WebXR Server/PC Server" para crear juegos WebXR y ejecutarlos en un visor de realidad virtual.  
Los servidores HTTP y HTTPS están integrados, así que no hace falta iniciar un servidor aparte.  
Por ahora, los errores de JavaScript no se recopilan automáticamente.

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
