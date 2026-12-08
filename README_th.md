# ChatR800ZZ for Windows

[English](README.md) | [Русский](README_ru.md) | [Español](README_es.md) | [ภาษาไทย](README_th.md) | [中文](README_zh.md) | [한국어](README_ko.md) | [日本語](README_ja.md)

ChatR800ZZ เป็นแอปสำหรับ Windows x64 ที่ใช้แชทกับโมเดลภาษาในเครื่อง เริ่มจากการทดลองใช้ Intel NPU บนพีซี และตอนนี้ทำงานบน CPU และ GPU ได้ด้วย

- โหลดโมเดล GGUF หรือโมเดลภาษาในรูปแบบ OpenVINO IR ได้ ภายในแอปมีรายการโมเดล GGUF ให้ดาวน์โหลดด้วย
- เลือก OpenVINO เพื่อใช้ CPU, GPU ของ Intel ที่รองรับ หรือ Intel NPU นอกจากนี้ยังรันโมเดล GGUF ผ่านแบ็กเอนด์ NVIDIA CUDA หรือ Vulkan ได้ การรองรับโมเดลและอุปกรณ์ขึ้นอยู่กับแบ็กเอนด์และไดรเวอร์ที่ใช้ได้
- เปิด **API Server** เพื่อใช้โมเดลที่โหลดไว้จากไคลเอนต์ที่รองรับ API แบบเดียวกับ OpenAI ทั้งบนพีซีเครื่องเดียวกันและในเครือข่าย LAN ส่วนตัว URL ของ API ในเครื่องตามค่าเริ่มต้นคือ `http://127.0.0.1:8080/v1` [การตั้งค่า API](API_README.txt)
- เปิด **WebXR Server** เพื่อให้เข้าถึงไฟล์ในโฟลเดอร์ที่เลือกผ่าน HTTPS พอร์ตเริ่มต้นของ WebXR คือ `8443` [การตั้งค่า WebXR และใบรับรอง](API_README.txt)

## ดาวน์โหลด

[https://github.com/r800zz/ChatR800ZZ/releases/latest](https://github.com/r800zz/ChatR800ZZ/releases/latest)

## แชทในแอปและใช้เป็นเซิร์ฟเวอร์ AI

คุณสามารถแชทใน ChatR800ZZ ได้โดยตรง หรือเปิด **API Server** เพื่อใช้ ChatR800ZZ เป็นเซิร์ฟเวอร์ AI ในเครื่องสำหรับแอปแชทอื่น

## เว็บไซต์แชทกับอวตาร

[ChatVRM R800ZZ Edition](https://vr180g.com/chatvrm/?l=th)

คุณสามารถเชื่อมต่อแอปแชทกับอวตารนี้เข้ากับ ChatR800ZZ แล้วใช้ ChatR800ZZ เป็นเซิร์ฟเวอร์ AI ในเครื่องได้

## PC Window Server

ควบคุมหน้าต่างใดก็ได้บนพีซีจากระยะไกลผ่านแว่น VR (PICO หรือ Meta) หรือแท็บเล็ตหรือสมาร์ตโฟน Android
คล้ายกับ PCVR อยู่เล็กน้อย (จุดที่ต่างจาก PCVR คือฟังก์ชันนี้ไม่ใช่ VR และควบคุมได้เฉพาะหน้าต่างเดียว ไม่ใช่เดสก์ท็อปทั้งหมด)
ฟังก์ชันนี้ไม่ใช้ SteamVR
มีไคลเอนต์ให้เลือกสองแบบ เลือกใช้เพียงแบบใดแบบหนึ่งระหว่างแอป «PCwindow» (APK) กับอินเทอร์เฟซ HTML  
[ไคลเอนต์ APK: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_th.md)  
[ไคลเอนต์ HTML](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## PC Browser Server

ควบคุมเว็บเบราว์เซอร์ที่มีอยู่ในโปรแกรม «ChatR800ZZ» บนพีซีผ่านแว่น VR (PICO หรือ Meta) หรือแท็บเล็ตหรือสมาร์ตโฟน Android
คล้ายกับ PCVR อยู่เล็กน้อย (จุดที่ต่างจาก PCVR คือฟังก์ชันนี้ไม่ใช่ VR และควบคุมได้เฉพาะเว็บเบราว์เซอร์ ไม่ใช่เดสก์ท็อปทั้งหมด)
ฟังก์ชันนี้ไม่ใช้ SteamVR
มีไคลเอนต์ให้เลือกสองแบบ เลือกใช้เพียงแบบใดแบบหนึ่งระหว่างแอป «PCwindow» (APK) กับอินเทอร์เฟซ HTML  
[ไคลเอนต์ APK: PCwindow-ChatR800ZZ for PICO/Meta/Android](https://github.com/r800zz/pcwindow-chatr800zz/blob/main/README_th.md)  
[ไคลเอนต์ HTML](https://github.com/r800zz/ChatR800ZZ/tree/main/PCwindow-PCbrowser-ClientHTML)

## การใช้งานร่วมกับเว็บแอปและแว่น VR

ChatR800ZZ มีเซิร์ฟเวอร์ WebXR ในตัว คุณจึงโฮสต์เว็บแอปบนพีซีของตัวเองและเปิดใช้งานผ่าน HTTPS ได้ ไม่ว่าจะเป็นเว็บแชท เกมบนเบราว์เซอร์ หรือเกม WebXR

เบราว์เซอร์สำหรับแว่น VR ที่ใช้กันทั่วไป เช่น PICO Browser, Meta Quest Browser และ Wolvic อาจบล็อกคำขอจากหน้า HTTPS ไปยังเซิร์ฟเวอร์ HTTP API ในเครือข่ายท้องถิ่น จึงอาจทำให้เว็บแอปเชื่อมต่อกับ ChatR800ZZ ได้ยาก

ผมยังพัฒนาเบราว์เซอร์สำหรับแว่น VR ด้วย ใน [R800ZZbrowser สำหรับ PICO และ Meta Quest](https://vr180g.com/browser/browser.php?l=th) ให้เปิด **Allow HTTP API** ในเมนูเพื่อให้เว็บแอปเชื่อมต่อกับ ChatR800ZZ ได้


## เลือกอุปกรณ์สำหรับ AI
![หน้าจอเลือกอุปกรณ์](./jpeg/device.jpeg)  
หากต้องการใช้ฟังก์ชัน AI ให้เลือกอุปกรณ์สำหรับรันโมเดล
คุณสามารถเลือก CPU, Intel NPU หรือ GPU เช่น GPU ของ NVIDIA
GPU ที่มี VRAM มากเป็นตัวเลือกที่เหมาะที่สุด และยังสามารถใช้ CPU หรือ Intel NPU ได้ด้วย
บนเครื่องของผม ใช้ CPU แชทกับ AI ได้เช่นกัน
บนเครื่องของผม Intel NPU เกิดข้อผิดพลาดบ่อยที่สุด และใช้งานได้หลังจากที่ผมปรับการตั้งค่าเพื่อลดการใช้หน่วยความจำเท่านั้น
สำหรับ GPU ของ NVIDIA ในบางกรณีคุณสามารถเลือกได้ระหว่าง CUDA กับ Vulkan โดยปกติจะเลือก CUDA เป็นอันดับแรกสำหรับ GPU ของ NVIDIA

## การบิลด์บน Windows

โคลนรีโพซิทอรีพร้อมไลบรารีที่ระบุเวอร์ชันไว้ลงในโฟลเดอร์ที่มีพาธสั้น

```bat
git -c core.longpaths=true clone --recurse-submodules https://github.com/r800zz/ChatR800ZZ.git
cd ChatR800ZZ
```

ใช้ Visual Studio 2022 ที่ติดตั้งชุดเครื่องมือพัฒนาแอปเดสก์ท็อปด้วย C++, CMake, Git และ OpenVINO GenAI SDK สำหรับ Windows x64 สคริปต์จะค้นหา SDK ที่ `C:\OpenVINO_SDK\openvino_genai_windows_2026.4.1.0_x86_64` ตามค่าเริ่มต้น หากติดตั้ง SDK ไว้ที่อื่น ให้ตั้งตัวแปร `CHATR800ZZ_OPENVINO_SDK` ติดตั้งไฟล์เฮดเดอร์และไลบรารีอิมพอร์ตของ OpenCL ผ่าน CUDA Toolkit หรือติดตั้งแพ็กเกจ `opencl:x64-windows` ด้วย vcpkg แล้วตั้งตัวแปร `VCPKG_ROOT`

```bat
build.bat
run.bat
```

การบิลด์จะใช้ `CUDA_PATH` และ `VULKAN_SDK` เพื่อค้นหาชุดเครื่องมือเสริมของ CUDA และ Vulkan เมื่อบิลด์ครั้งแรก ระบบจะนำแพตช์สำหรับ Windows ที่ให้มาไปใช้กับซอร์สโค้ด llama.cpp เวอร์ชันที่ระบุไว้ หลังจากบิลด์ครบแล้ว ใช้ `build_app.bat` เพื่อบิลด์เฉพาะตัวแอปโดยใช้ไฟล์ไบนารี llama.cpp ที่มีอยู่ หากติดตั้ง Inno Setup แล้ว ให้ใช้ `build_installer.bat` เพื่อสร้าง `installer\ChatR800ZZ_Setup.exe`

รีโพซิทอรีซอร์สโค้ดและตัวติดตั้งไม่ได้รวมไฟล์น้ำหนักโมเดล ให้เลือกโมเดลหลังจากเปิดแอป [รายละเอียดเกี่ยวกับโมเดลและการตั้งค่า](README.txt)

## สัญญาอนุญาต

ซอร์สโค้ดของ ChatR800ZZ เผยแพร่ภายใต้ [สัญญาอนุญาต MIT](LICENSE) ไลบรารีที่ใช้และรันไทม์ที่นำมาเผยแพร่ต่ออยู่ภายใต้สัญญาอนุญาตของแต่ละรายการ การบิลด์จะคัดลอกเอกสารสัญญาอนุญาตไปยัง `build\Release\licenses` และตัวติดตั้งจะรวมโฟลเดอร์นั้นไว้ด้วย
