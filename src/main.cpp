// 20261128 - Native OpenVINO GenAI chat window.
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <ws2tcpip.h>
#include "api_server.hpp"
#include "api_tls.hpp"
#include "browser_preview.hpp"
#include "chat_attachments.hpp"
#include "api_prompt.hpp"
#include "resource.h"
#include <future>
#include <cstdint>
#include <commdlg.h>
#include <imm.h>
#include <commctrl.h>
#include <shellapi.h>
#include <objbase.h>
// 20261129 - Enable native Windows SysLink controls.
#ifdef _MSC_VER
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif
#include <shlobj.h>
#include <openvino/openvino.hpp>
#include <openvino/genai/llm_pipeline.hpp>
#include <openvino/genai/chat_history.hpp>
#include "llama_backend.hpp"
#include "webxr_output.hpp"
#include "unicode_ini.hpp"
#include "gguf_download.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <memory>
#include <optional>
#include <stdexcept>
#include <chrono>
#include <algorithm>
#include <wrl/client.h>
#include <initguid.h>
#include <dxcore.h>
namespace fs=std::filesystem;
static constexpr wchar_t version[] = L"0.9";
static constexpr wchar_t webXrServerLabel[] = L"WebXR Server/PC Server";
static constexpr wchar_t codingLabel[] = L"Coding (Save text to WebXR folder, open HTML)";
static constexpr wchar_t displayCodeLabel[] = L"Display code";
using namespace std::chrono;
using ov::genai::LLMPipeline;
using ov::genai::ChatHistory;
static constexpr int defaultMaxPrompt=1024;
static constexpr int defaultMinResponse=384;
static constexpr int defaultMaxOutput=384;
struct Settings {
    std::wstring path,device,system;
    int context=defaultMaxPrompt,reserve=defaultMinResponse,tokens=defaultMaxOutput;
    bool singleLine=false,thinking=false;
    int fontPoints=16;
};
struct Job {
    enum Kind {Load, Ask, Clear, Reset, Quit} kind=Load;
    Settings s;
    std::string prompt;
    bool webOutput=false;
    std::vector<fs::path> attachments{};
    bool displayCode=false;
};
struct Result {
    std::string text, status;
    bool done=false, loaded=false, failed=false;
    std::vector<webxr_output::Action> webActions;
    bool imageInput=false, thinkingControl=false;
    std::optional<steady_clock::time_point> lastOutput;
};
struct JobProgress {
    steady_clock::time_point started;
    std::optional<steady_clock::time_point> lastOutput;
};
static HWND wnd, pathBox, deviceBox, contextBox, reserveBox, tokensBox, systemBox, outputBox, inputBox, statusBox, browseBtn, loadBtn, saveBtn, sendBtn, clearBtn, stopBtn, resetBtn, singleBox;
static HWND lPath,lDevice,lContext,lReserve,lTokens,lSystem,maxPromptHint;
static HWND ggufDownloadBtn, historyBtn, webOutputBox, displayCodeBox;
static HWND attachBtn, attachedFilesBox, removeAttachmentBtn;
static std::vector<fs::path> attachments;
static std::wstring submittedAttachmentPrompt;
static bool imageInput=false, chatHasAttachments=false, thinkingControl=false;
static HWND settingsBox, websiteLink, channelLink, chatVrmLink, thinkingBox;
static HFONT font, chatFont;
static HBRUSH loadedChatBrush;
static constexpr COLORREF loadedChatBackground = RGB(224, 244, 255);
static HWND fontSlider, fontLabel;
static RECT inputDivider{};
static std::optional<int> requestedInputHeight;
static int inputDragStartY=0, inputDragStartHeight=0;
static bool draggingInputDivider=false;
// 20261130 - Models are user supplied; no bundled model is assumed.
static std::wstring defaultModel(){return {};}
static fs::path ini, activeWebXrRoot, replyWebRoot, localPreviewRoot;
static std::thread worker;
static std::mutex mx;
static std::condition_variable cv;
static Job pending;
static bool queued=false, busy=false, loaded=false, closing=false, generating=false;
static std::atomic<bool> stopRequested{false};
static Result updates;
static Settings active;
static Job::Kind activeJob=Job::Load;
static std::optional<JobProgress> jobProgress;
// 20261129 - Run API requests on the same resident worker, never on the network thread.
using ApiTask=std::function<void(LLMPipeline*,LlamaBackend*,const Settings&)>;
static ApiTask apiPending;
static ovapi::Server apiServer, webXrServer;
static std::unique_ptr<ovapi::Server> localPreview;
static unsigned short localPreviewPort=0;
static std::atomic<bool> apiThinking{false};
static std::atomic<int> apiMaxOutput{defaultMaxOutput};
static std::atomic<int> effectiveMaxPrompt{defaultMaxPrompt};
static bool apiStopping=false, webXrStopping=false;
static HWND apiBox,apiPortBox,apiKeyBox,skipApiChecksBox,apiUrlBox,lApiPort,lApiKey,lApiLocal,lApiLan,lApiName,apiLanBox,apiNameBox;
static HWND webXrBox,webXrPortBox,webXrIpBox,webXrUrlBox,lWebXrPort,lWebXrIp,lWebXrUrl,webXrCertificateButton;
static HWND lWebXrFolder,webXrFolderBox,webXrChooseButton,webXrOpenButton,webXrBrowserButton,webXrAppWindowButton;

static std::wstring newApiKey(){
    GUID g{};if(FAILED(CoCreateGuid(&g)))throw std::runtime_error("Cannot create local API key");
    wchar_t buf[40]{};if(!StringFromGUID2(g,buf,40))throw std::runtime_error("Cannot format local API key");
    std::wstring key(buf);key.erase(std::remove_if(key.begin(),key.end(),[](wchar_t c){return c==L'{'||c==L'}'||c==L'-';}),key.end());return L"r800zz-"+key;
}


// 20261129 - Keep OpenVINO device IDs separate from display names.
static std::vector<std::wstring> devices;
// 20261130 - Preserve each explicit backend/device pair, including duplicate physical GPUs.
static LlamaBackend::DeviceList deviceCatalog;
static std::wstring defaultGgufDevice=L"CPU";
static bool nativeGpu(const std::wstring& id){return id.rfind(L"CUDA",0)==0||id.rfind(L"Vulkan",0)==0;}
static bool isIR(const std::wstring& path){return CompareStringOrdinal(fs::path(path).extension().c_str(),-1,L".xml",-1,TRUE)==CSTR_EQUAL;}
static std::wstring engineName(const std::wstring& id){if(id==L"CPU")return L"CPU backend";if(id.rfind(L"CUDA",0)==0)return L"CUDA";if(id.rfind(L"Vulkan",0)==0)return L"Vulkan";return L"OpenVINO";}
static std::wstring selectedDevice(){
    LRESULT i=SendMessageW(deviceBox,CB_GETCURSEL,0,0);
    if(i==CB_ERR || static_cast<size_t>(i)>=devices.size()) return {};
    return devices[static_cast<size_t>(i)];
}
static LRESULT findDevice(const std::wstring& id){
    auto i=std::find(devices.begin(),devices.end(),id);
    return i==devices.end()?CB_ERR:static_cast<LRESULT>(i-devices.begin());
}
// 20261128 - UTF-16 Windows UI, UTF-8 model input/output.
static std::string utf8(const std::wstring& s) { if(s.empty()) return {}; int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr); if(!n) throw std::runtime_error("Invalid UTF-16 input"); std::string r(n,'\0'); WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),r.data(),n,nullptr,nullptr); return r; }
static std::wstring wide(const std::string& s) { if(s.empty()) return {}; int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0); if(!n) return L"[Text conversion error]"; std::wstring r(n,L'\0'); MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n); return r; }
static std::wstring text(HWND h) { int n=GetWindowTextLengthW(h); std::wstring s(n+1,L'\0'); int k=GetWindowTextW(h,s.data(),n+1); s.resize(k); return s; }
static void put(HWND h,const std::wstring& s){ SetWindowTextW(h,s.c_str()); }
static void append(std::wstring s){ std::wstring t; for(size_t i=0;i<s.size();++i){if(s[i]==L'\n' && (i==0||s[i-1]!=L'\r')) t+=L'\r'; t+=s[i];} auto end=GetWindowTextLengthW(outputBox); SendMessageW(outputBox,EM_SETSEL,end,end); SendMessageW(outputBox,EM_REPLACESEL,FALSE,(LPARAM)t.c_str()); SendMessageW(outputBox,EM_SCROLLCARET,0,0); }
static void appendLog(const std::wstring& entry){
    const auto lastLine=SendMessageW(outputBox,EM_GETLINECOUNT,0,0)-1;
    const bool openLine=SendMessageW(outputBox,EM_LINEINDEX,lastLine,0)!=GetWindowTextLengthW(outputBox);
    append((openLine?L"\n":L"")+entry+L"\n");
}
static void report(const std::wstring& s){ appendLog(L"[Error] "+s); put(statusBox,L"Error - see conversation log (copyable)"); }
static int number(HWND h,int lo,int hi,const char* name){ auto s=text(h); size_t pos=0; int v; try{v=std::stoi(s,&pos);}catch(...){throw std::runtime_error(std::string("Invalid ")+name);} if(pos!=s.size()||v<lo||v>hi) throw std::runtime_error(std::string("Out of range: ")+name); return v; }
static bool maxPromptNeedsLoad(const Settings& loadedSettings, int promptLimit){
    return promptLimit > loadedSettings.context &&
           (!isIR(loadedSettings.path) || loadedSettings.device == L"NPU");
}
static void updateMaxPrompt(bool apply=false){
    if(!loaded){put(maxPromptHint,L"");return;}
    int requested;
    try{requested=number(contextBox,128,131072,"Max prompt");}
    catch(const std::runtime_error&){put(maxPromptHint,L"Max prompt: enter 128 to 131072.");return;}
    if(maxPromptNeedsLoad(active,requested)){
        put(maxPromptHint,L"Max prompt: " + std::to_wstring(effectiveMaxPrompt.load()) +
                          L" active. Click Load to apply " + std::to_wstring(requested) + L".");
        return;
    }
    if(apply) effectiveMaxPrompt.store(requested);
    else if(requested!=effectiveMaxPrompt.load()){
        put(maxPromptHint,L"Max prompt: press Enter to apply.");
        return;
    }
    put(maxPromptHint,L"");
}
static Settings readUI(){ Settings s; s.thinking=SendMessageW(thinkingBox,BM_GETCHECK,0,0)==BST_CHECKED; s.path=text(pathBox); s.fontPoints=(int)SendMessageW(fontSlider,TBM_GETPOS,0,0); s.device=selectedDevice(); s.system=text(systemBox); s.singleLine=SendMessageW(singleBox,BM_GETCHECK,0,0)==BST_CHECKED; s.context=number(contextBox,128,131072,"MAX_PROMPT_LEN"); s.reserve=number(reserveBox,1,32768,"MIN_RESPONSE_LEN"); s.tokens=number(tokensBox,1,32768,"Max new tokens"); if(s.device.empty()) throw std::runtime_error("Select an available device"); apiThinking.store(s.thinking);apiMaxOutput.store(s.tokens);return s; }
// 20261128 - Save settings as a Unicode INI in LocalAppData.
static std::wstring getIni(const wchar_t* key,const wchar_t* def){ std::vector<wchar_t> b(32768); GetPrivateProfileStringW(L"Chat",key,def,b.data(),(DWORD)b.size(),ini.c_str()); return b.data(); }
static void save(const Settings& s){ ensureUnicodeIni(ini); auto w=[&](const wchar_t* key,const std::wstring& val){if(!WritePrivateProfileStringW(L"Chat",key,val.c_str(),ini.c_str())) throw std::runtime_error("Cannot save settings");}; w(L"Model",s.path);w(L"Device",s.device);w(L"Context",std::to_wstring(s.context));w(L"Reserve",std::to_wstring(s.reserve));w(L"Tokens",std::to_wstring(s.tokens));w(L"System",s.system);w(L"SingleLine",s.singleLine?L"1":L"0");w(L"FontPoints",std::to_wstring(s.fontPoints));w(L"Thinking",s.thinking?L"1":L"0"); }
// 20261129 - Resize chat text without changing model state or transcript.
static void applyChatFont(int points){points=std::clamp(points,10,36);HDC dc=GetDC(wnd);if(!dc)throw std::runtime_error("Cannot obtain display DPI");int height=-MulDiv(points,GetDeviceCaps(dc,LOGPIXELSY),72);ReleaseDC(wnd,dc);HFONT next=CreateFontW(height,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");if(!next)throw std::runtime_error("Cannot create chat font");for(HWND h:{inputBox,outputBox})SendMessageW(h,WM_SETFONT,(WPARAM)next,TRUE);if(chatFont)DeleteObject(chatFont);chatFont=next;put(fontLabel,L"Font size: "+std::to_wstring(points)+L" pt");SendMessageW(fontSlider,TBM_SETPOS,TRUE,points);}
// 20261130 - Filter the cached device catalog without starting another discovery process.
static void populateDevices(const std::wstring& preferred){
    SendMessageW(deviceBox,CB_RESETCONTENT,0,0);devices.clear();
    const bool ir=isIR(text(pathBox));
    const auto addDevice=[&](const std::wstring& id,const std::wstring& label){
        auto index=SendMessageW(deviceBox,CB_ADDSTRING,0,(LPARAM)label.c_str());
        if(index==CB_ERR||index==CB_ERRSPACE)throw std::runtime_error("Cannot add device to selection list");
        devices.insert(devices.begin()+index,id);
    };
    if(!ir)addDevice(L"CPU",L"CPU (llama.cpp)");
    for(const auto& d:deviceCatalog){
        if(ir?nativeGpu(d.first):d.first==L"CPU")continue;
        addDevice(d.first,d.second);
    }
    const auto index=findDevice(preferred.empty()?(ir?L"CPU":defaultGgufDevice):preferred);
    SendMessageW(deviceBox,CB_SETCURSEL,index,0);
}
static void restore(){
    SendMessageW(thinkingBox,BM_SETCHECK,getIni(L"Thinking",L"0")==L"1"?BST_CHECKED:BST_UNCHECKED,0);
    const auto fallback=defaultModel();
    const auto saved=getIni(L"Model",fallback.c_str());
    put(pathBox,saved.empty()?fallback:saved);
    int points=16;
    try{points=std::stoi(getIni(L"FontPoints",L"16"));}catch(...){points=16;}
    applyChatFont(points);
    put(contextBox,getIni(L"Context",std::to_wstring(defaultMaxPrompt).c_str()));
    put(reserveBox,getIni(L"Reserve",std::to_wstring(defaultMinResponse).c_str()));
    put(tokensBox,getIni(L"Tokens",std::to_wstring(defaultMaxOutput).c_str()));
    put(systemBox,getIni(L"System",L""));
    SendMessageW(singleBox,BM_SETCHECK,getIni(L"SingleLine",L"0")==L"1"?BST_CHECKED:BST_UNCHECKED,0);
    auto device=getIni(L"Device",L"");
    if(device==L"NPU-cache-build"||device==L"NPU-cache-mmap")device=L"NPU";
    populateDevices(device);
    if(!device.empty()&&selectedDevice().empty())
        appendLog(L"[Saved device unavailable; select a device before Load]");
}
static void publish(std::string s){std::lock_guard<std::mutex> lock(mx);updates.text+=s;}
static void recordModelOutput(){
    std::lock_guard<std::mutex> lock(mx);
    updates.lastOutput=steady_clock::now();
}
static void finish(bool ok,bool hasModel,std::string status,std::vector<webxr_output::Action> webActions={},bool acceptsImages=false,bool acceptsThinking=false){
    std::lock_guard<std::mutex> lock(mx);
    updates.done=true;
    updates.loaded=hasModel;
    updates.failed=!ok;
    updates.status=std::move(status);
    updates.webActions=std::move(webActions);
    updates.imageInput=acceptsImages;
    updates.thinkingControl=acceptsThinking;
}
// Older Qwen3 variants can also accept the original prompt-level switch.
static bool supportsLegacyThinking(const Settings& loadedSettings){
    fs::path model(loadedSettings.path);
    auto name=model.extension()==L".xml"?model.parent_path().filename().wstring():model.stem().wstring();
    for(auto& c:name) if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
    return name.rfind(L"qwen3-",0)==0 &&
        name.find(L"2507")==std::wstring::npos && name.find(L"instruct")==std::wstring::npos &&
        name.find(L"thinking")==std::wstring::npos && name.find(L"coder")==std::wstring::npos &&
        name.find(L"vl")==std::wstring::npos && name.find(L"embedding")==std::wstring::npos &&
        name.find(L"reranker")==std::wstring::npos && name.find(L"next")==std::wstring::npos;
}

static std::string effectiveSystem(const Settings& loadedSettings,bool thinking,const LlamaBackend* llama){
    auto result=utf8(loadedSettings.system);
    if((!llama||!llama->supportsThinkingToggle())&&supportsLegacyThinking(loadedSettings)){
        if(!result.empty())result+="\n";
        result+=thinking?"/think":"/no_think";
    }
    return result;
}
// 20261129 - Text-only OpenAI Chat Completions; client history is independent of GUI history.
static void serveApi(const std::string& route,const ovapi::Json& request,ovapi::Response& response,
                     const std::atomic<bool>& stop,LLMPipeline* pipe,LlamaBackend* llama,const Settings& s,bool skipChecks){
    using J=ovapi::Json;using E=ovapi::Error;
    if(stop.load())throw E(503,"API server stopping");
    const bool available=pipe||(llama&&llama->alive());
    if(route=="/v1/models"){
        J list=J::array();if(available)list.push_back({{"id","r800zz"},{"object","model"},{"created",0},{"owned_by","local"}});
        response.json(200,{{"object","list"},{"data",list}});return;
    }
    if(!available)throw E(503,"Load a model in ChatR800ZZ first");
    const int promptLimit=effectiveMaxPrompt.load();
    if(!request.is_object()||!request.contains("messages")||!request["messages"].is_array()||request["messages"].empty())throw E(400,"messages must be a nonempty array");
    // 20261130 - Keep the public model ID for existing OpenAI-compatible clients.
    if(!skipChecks&&request.value("model",std::string("r800zz"))!="r800zz")throw E(404,"Unknown model; use r800zz");
    if(request.value("n",1)!=1)throw E(400,"Only n=1 is supported");
    for(const char* k:{"tools","functions","tool_choice","function_call","stop","logit_bias","response_format","modalities","audio","prediction"})
        if(request.contains(k)&&!request[k].is_null()&&!request[k].empty())throw E(400,std::string("Unsupported parameter: ")+k);
    for(const char* k:{"presence_penalty","frequency_penalty"})if(request.contains(k)&&!request[k].is_null()&&request[k].get<double>()!=0.0)throw E(400,std::string("Unsupported parameter: ")+k);
    if(request.value("logprobs",false))throw E(400,"logprobs is not supported");
    const bool stream=request.value("stream",false);
    bool includeUsage=false;if(request.contains("stream_options")&&!request["stream_options"].is_null())includeUsage=request["stream_options"].value("include_usage",false);
    const double temp=request.contains("temperature")&&!request["temperature"].is_null()?request["temperature"].get<double>():0.7;
    const double topP=request.contains("top_p")&&!request["top_p"].is_null()?request["top_p"].get<double>():0.9;
    if(temp<0||temp>2||topP<=0||topP>1)throw E(400,"temperature must be 0-2 and top_p must be greater than 0 and at most 1");
    int limit=apiMaxOutput.load();
    for(const char* k:{"max_tokens","max_completion_tokens"})if(request.contains(k)&&!request[k].is_null()){
        if(!request[k].is_number_integer())throw E(400,std::string(k)+" must be a positive integer");
        const auto n=request[k].get<int64_t>();if(n<=0)throw E(400,std::string(k)+" must be positive");limit=static_cast<int>(std::min<int64_t>(limit,n));
    }
    J messages=J::array();bool hasSystem=false;size_t systemIndex=0;
    for(const auto& m:request["messages"]){
        if(!m.is_object()||!m.contains("role")||!m["role"].is_string()||!m.contains("content")||!m["content"].is_string())throw E(400,"Only text messages with role and string content are supported");
        auto role=m["role"].get<std::string>();if(role=="developer")role="system";
        if(role!="system"&&role!="user"&&role!="assistant")throw E(400,"Only system, user and assistant roles are supported");
        if(role=="system"&&!hasSystem){hasSystem=true;systemIndex=messages.size();}
        messages.push_back({{"role",role},{"content",m["content"]}});
    }
    if(messages.back()["role"]!="user")throw E(400,"The last message must have role user");
    // Preserve external system instructions; use the GUI default only if none was supplied.
    Settings apiSettings=s;if(hasSystem)apiSettings.system=wide(messages[systemIndex]["content"].get<std::string>());
    const bool thinking=apiThinking.load();
    const auto system=effectiveSystem(apiSettings,thinking,llama);
    if(hasSystem)messages[systemIndex]["content"]=system;
    else if(!system.empty())messages.insert(messages.begin(),J{{"role","system"},{"content",system}});
    if(llama){
        J body={{"messages",messages},{"stream",stream},{"max_tokens",limit},{"temperature",temp},{"top_p",topP},{"top_k",20},{"repeat_penalty",1.1}};
        if(stream&&includeUsage)body["stream_options"]={{"include_usage",true}};
        try{
            auto result=llama->apiChat(body.dump(),promptLimit,thinking,stop,
                [&](std::string part){if(!response.started())response.beginStream();response.event(J::parse(part));},
                [&](std::string message){apiServer.logRequest(std::move(message));});
            if(stream){if(!response.started())response.beginStream();response.endStream();}else response.json(200,J::parse(result));
        }catch(const std::invalid_argument& e){throw E(400,e.what());}
        return;
    }
    auto tokenizer=pipe->get_tokenizer();
    auto makeHistory=[](const J& input){
        ChatHistory result;
        for(const auto& m:input)
            result.push_back({{"role",m["role"].get<std::string>()},{"content",m["content"].get<std::string>()}});
        return result;
    };
    size_t promptCount;
    try{
        promptCount=ovapi::fitChatPrompt(messages,static_cast<size_t>(promptLimit),[&](const J& input){
            if(stop.load()) throw std::runtime_error("API request cancelled");
            return tokenizer.encode(tokenizer.apply_chat_template(makeHistory(input),true),
                ov::AnyMap{{"add_special_tokens",false}}).input_ids.get_size();
        });
    }catch(const std::invalid_argument& e){throw E(400,e.what());}
    const auto history=makeHistory(messages);
    if(s.device==L"NPU")limit=std::min(limit,s.reserve);
    auto config=pipe->get_generation_config();config.max_new_tokens=limit;config.do_sample=temp>0;config.num_beams=1;config.num_beam_groups=1;config.num_return_sequences=1;
    config.temperature=static_cast<float>(temp>0?temp:1.0);config.top_p=static_cast<float>(topP);config.top_k=20;config.repetition_penalty=1.1f;
    const auto id="chatcmpl-"+utf8(newApiKey());
    const auto created=duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
    auto base=[&](const char* object){return J{{"id",id},{"object",object},{"created",created},{"model","r800zz"}};};
    auto chunk=[&](const J& delta,const J& reason){auto c=base("chat.completion.chunk");c["choices"]=J::array({{{"index",0},{"delta",delta},{"finish_reason",reason}}});if(includeUsage)c["usage"]=nullptr;response.event(c);};
    if(stream){response.beginStream();chunk({{"role","assistant"},{"content",""}},nullptr);}
    std::string streamed,sendBuffer;bool sendFailed=false;
    auto streamer=[&](std::string text){
        streamed+=text;if(stream&&!sendFailed){try{sendBuffer+=text;auto probe=J(sendBuffer);probe.dump();chunk({{"content",sendBuffer}},nullptr);sendBuffer.clear();}catch(const J::type_error&){/* Wait for a complete UTF-8 sequence. */}catch(...){sendFailed=true;}}
        return stop.load()||sendFailed?ov::genai::StreamingStatus::STOP:ov::genai::StreamingStatus::RUNNING;
    };
    auto r=pipe->generate(history,config,ov::genai::StreamerVariant{streamer});
    if(stop.load()||sendFailed)throw std::runtime_error("API request cancelled or client disconnected");
    const auto answer=r.texts.empty()?streamed:r.texts.front();
    if(stream){if(!sendBuffer.empty()){chunk({{"content",sendBuffer}},nullptr);sendBuffer.clear();}if(answer.size()>streamed.size()&&answer.compare(0,streamed.size(),streamed)==0)chunk({{"content",answer.substr(streamed.size())}},nullptr);}
    // Retokenized output is an estimate; the runtime may omit EOS or other special tokens.
    const auto outputCount=answer.empty()?size_t(0):tokenizer.encode(answer,ov::AnyMap{{"add_special_tokens",false}}).input_ids.get_size();
    const char* reason=outputCount>=static_cast<size_t>(limit)?"length":"stop";
    J usage={{"prompt_tokens",promptCount},{"completion_tokens",outputCount},{"total_tokens",promptCount+outputCount}};
    if(stream){chunk(J::object(),reason);if(includeUsage){auto c=base("chat.completion.chunk");c["choices"]=J::array();c["usage"]=usage;response.event(c);}response.endStream();}
    else{auto c=base("chat.completion");c["choices"]=J::array({{{"index",0},{"message",{{"role","assistant"},{"content",answer}}},{"finish_reason",reason}}});c["usage"]=usage;response.json(200,c);}
}
static void dispatchApi(const std::string& route,const ovapi::Json& request,ovapi::Response& response,
                        const std::atomic<bool>& stop,bool skipChecks){
    using Task=std::packaged_task<void(LLMPipeline*,LlamaBackend*,const Settings&)>;
    auto task=std::make_shared<Task>([&,skipChecks](LLMPipeline* pipe,LlamaBackend* llama,const Settings& s){
        serveApi(route,request,response,stop,pipe,llama,s,skipChecks);
    });
    auto done=task->get_future();
    {std::lock_guard<std::mutex> lock(mx);if(stop.load())throw ovapi::Error(503,"API server stopping");if(apiPending)throw ovapi::Error(429,"API request already queued");apiPending=[task](LLMPipeline* p,LlamaBackend* l,const Settings& s){(*task)(p,l,s);};}
    cv.notify_one();done.get();
}

// 20261128 - One resident worker owns the pipeline and chat history.
static void runWorker(){ std::unique_ptr<LLMPipeline> pipe; std::unique_ptr<LlamaBackend> llama; LlamaBackend::Turns turns; Settings s; while(true){ Job j; {std::unique_lock<std::mutex> lock(mx);cv.wait(lock,[]{return queued||static_cast<bool>(apiPending);});if(!queued){auto task=std::move(apiPending);apiPending={};lock.unlock();task(pipe.get(),llama.get(),s);continue;}j=std::move(pending);queued=false;} if(j.kind==Job::Quit)break; try { if(j.kind==Job::Load){ pipe.reset();llama.reset();turns.clear();s=j.s; fs::path p(s.path); // 20261129 - Accept a GGUF file directly or a complete OpenVINO IR directory.
 if(s.path.empty())throw std::runtime_error("Select a model file using Browse first");
 const auto ext=p.extension().wstring();
 const bool gguf=CompareStringOrdinal(ext.c_str(),-1,L".gguf",-1,TRUE)==CSTR_EQUAL;
 const auto deviceName=utf8(s.device);
 const auto loading="[Loading "+utf8(s.path)+" on "+deviceName+"]\n";
 if(gguf)publish("[llama.cpp + "+utf8(engineName(s.device))+": "+deviceName+"]\n"+loading);
 else publish(loading);
 if(!fs::is_regular_file(p))throw std::runtime_error("Model file not found: "+utf8(p.wstring()));
 // 20261129 - Select the resident engine by file extension; no automatic CPU fallback.
 if(gguf){const auto& device=s.device;llama=std::make_unique<LlamaBackend>(p, device, s.context, s.reserve, stopRequested);effectiveMaxPrompt.store(s.context);const bool vision=llama->supportsImages();finish(true,true,"Model loaded: "+utf8(p.filename().wstring())+(vision?" (image input enabled)":""),{},vision,llama->supportsThinkingToggle()||supportsLegacyThinking(s));continue;}
 if(nativeGpu(s.device))throw std::runtime_error("CUDA/Vulkan devices require a GGUF model. Select an OpenVINO device for XML models.");
 auto dir=p.parent_path();
 if(p.filename()!=L"openvino_model.xml")throw std::runtime_error("Select openvino_model.xml or a .gguf model file"); for(auto name:{L"openvino_model.bin",L"openvino_tokenizer.xml",L"openvino_tokenizer.bin",L"openvino_detokenizer.xml",L"openvino_detokenizer.bin"}) if(!fs::is_regular_file(dir/name))throw std::runtime_error("Missing model file: "+utf8(name)); ov::AnyMap props={{"LOG_LEVEL",std::string("LOG_ERROR")}}; if(s.device==L"NPU"){props["MAX_PROMPT_LEN"]=s.context;props["MIN_RESPONSE_LEN"]=s.reserve;}
 pipe=std::make_unique<LLMPipeline>(dir,utf8(s.device),props); effectiveMaxPrompt.store(s.context);finish(true,true,"Model loaded: "+utf8(dir.filename().wstring()),{},false,supportsLegacyThinking(s)); }
 else if(j.kind==Job::Reset){pipe.reset();llama.reset();turns.clear();finish(true,false,"Settings reset - select a model using Browse");}
 else if(j.kind==Job::Clear){turns.clear();finish(true,!!pipe||(llama&&llama->alive()),"New conversation");}
 else if(j.kind==Job::Ask){
 auto message=chat_attachments::read(std::move(j.prompt),j.attachments);
 auto system=effectiveSystem(s,j.s.thinking,llama.get());
 if(j.webOutput){
    system+=R"(

To save a text file, put !z_textfileout followed by the file path on its own line.
Write the file contents on the following lines. Finish with !z_end_textfileout on its own line.
For example:

!z_textfileout site/example.html
<p>Example file content</p>
!z_end_textfileout

Start each command with ! as the first character of the line. Use plain command lines outside Markdown fences and put no Markdown fences around the file contents. File paths can be enclosed in double quotes.
Use paths within the WebXR output folder. Parent folders for saved files are created automatically.
To create a directory, write:
!z_mkdi_ad site/assets
To open an HTML file when asked, write this after !z_end_textfileout or use it for an existing file:
!z_https_run site/example.html
Use .html or .htm for the open command. Answer normally for other requests.)";
 }
 const auto start=steady_clock::now();
 webxr_output::Reply webReply(publish,j.displayCode);
 const auto displayAnswer=[&](std::string chunk){
    if(j.webOutput)webReply.append(chunk);
    else publish(std::move(chunk));
 };
 const auto completeAnswer=[&](const std::string& answer,bool outputLimitReached,
                               std::optional<std::size_t> outputTokens){
    if(answer.find_first_not_of(" \t\r\n\v\f")!=std::string::npos)
        turns.push_back({std::move(message.text),answer,std::move(message.images)});
    const bool stopped=stopRequested.load();
    auto actions=webReply.finish(!stopped);
    const char* status="Generation complete";
    if(stopped)status="Generation stopped by user";
    else if(outputLimitReached)status="Generation ended: output token limit reached";
    else if(webReply.hasIncompleteFile())status="Generation ended: incomplete file skipped";
    else if(webReply.hasInvalidFileCommand())status="Generation ended: file output command error";
    std::string completionStatus=status;
    if(outputTokens)completionStatus+=" | Output: "+std::to_string(*outputTokens)+" tokens";
    const auto ms=duration_cast<milliseconds>(steady_clock::now()-start).count();
    finish(true,true,completionStatus+" - "+std::to_string(ms)+" ms",std::move(actions));
 };
 if(llama){
    const auto generation=llama->generate(system,turns,message.text,message.images,j.s.context,j.s.tokens,j.s.thinking,stopRequested,publish,displayAnswer,recordModelOutput);
    completeAnswer(generation.text,generation.outputLimitReached,generation.outputTokens);
    continue;
 }
 if(!pipe)throw std::runtime_error("Load a model first");
 if(!message.images.empty())throw std::runtime_error("Image input requires a compatible GGUF model and projector");
 auto makeHistory=[&](size_t first){
    ChatHistory history;
    if(!system.empty())history.push_back({{"role","system"},{"content",system}});
    for(size_t i=first;i<turns.size();++i){
        history.push_back({{"role","user"},{"content",turns[i].user}});
        history.push_back({{"role","assistant"},{"content",turns[i].assistant}});
    }
    history.push_back({{"role","user"},{"content",message.text}});
    return history;
 };
 auto h=makeHistory(0);
 if(s.device==L"NPU" || !j.attachments.empty()){
    auto tokenizer=pipe->get_tokenizer();
    size_t first=0;
    for(;;){
        const auto count=tokenizer.encode(tokenizer.apply_chat_template(h,true),
            ov::AnyMap{{"add_special_tokens",false}}).input_ids.get_size();
        if(count<=static_cast<size_t>(j.s.context))break;
        if(first==turns.size())throw std::runtime_error(
            "Input ("+std::to_string(count)+" tokens) exceeds Max prompt even without old turns");
        h=makeHistory(++first);
    }
    if(first!=0){
        turns.erase(turns.begin(),turns.begin()+first);
        publish("\n[Context: "+std::to_string(first)+" oldest turn(s) removed from AI history]\n");
    }
 }
 auto config=pipe->get_generation_config(); config.max_new_tokens=j.s.tokens; config.do_sample=true;config.num_beams=1;config.num_beam_groups=1;config.num_return_sequences=1;
 // 20261129 - Reduce repetitive generation with single-sequence sampling.
 config.repetition_penalty=1.1f; config.temperature=0.7f; config.top_p=0.9f; config.top_k=20; std::string streamed; // 20261128 - Suppress leading whitespace-only chunks and validate the final decoded answer.
 bool visible=false; size_t chunks=0;
 auto hasText=[](const std::string& value){return value.find_first_not_of(" \t\r\n\v\f")!=std::string::npos;};
 auto streamer=[&](std::string chunk){
    ++chunks;
    if(!chunk.empty())recordModelOutput();
    streamed+=chunk;
    if(visible)displayAnswer(chunk);
    else if(hasText(streamed)){visible=true;displayAnswer(streamed);}
    return stopRequested.load()?ov::genai::StreamingStatus::STOP:ov::genai::StreamingStatus::RUNNING;
 };
 auto r=pipe->generate(h,config,ov::genai::StreamerVariant{streamer});
 const std::string decoded=r.texts.empty()?std::string{}:r.texts.front();
 std::string answer=hasText(decoded)?decoded:streamed;
 if(!hasText(answer)&&!stopRequested.load())throw std::runtime_error("No visible response from OpenVINO. Stream chunks="+std::to_string(chunks)+", stream bytes="+std::to_string(streamed.size())+", decoded bytes="+std::to_string(decoded.size())+", max_new_tokens="+std::to_string(j.s.tokens)+", device="+utf8(s.device));
 if(!visible&&hasText(answer))displayAnswer(answer);
 else if(visible&&hasText(decoded)&&decoded!=streamed){
    if(decoded.compare(0,streamed.size(),streamed)==0)displayAnswer(decoded.substr(streamed.size()));
    else {
        if(j.webOutput)webReply=webxr_output::Reply(publish,j.displayCode);
        publish("\n[Final decoded response]\n");
        displayAnswer(decoded);
    }
 }
 const auto outputTokens=r.perf_metrics.get_num_generated_tokens();
 completeAnswer(answer,outputTokens>=config.max_new_tokens,outputTokens); }
 }catch(const std::exception& e){finish(false,!!pipe||(llama&&llama->alive()),e.what());}catch(...){finish(false,!!pipe||(llama&&llama->alive()),"Unknown inference error");} } }
// 20261129 - API settings are independent of model settings and never enable networking at startup.
// 20261130 - Enumerate active private IPv4 addresses, and display all usable LAN URLs.
static bool obsoleteApiKey(std::wstring key){for(auto& c:key)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';return key.find(L"ovchat")!=std::wstring::npos;}
static std::vector<std::wstring> lanAddresses(){
    ULONG size=16384;std::vector<unsigned char> buf(size);ULONG rc;
    do{buf.resize(size);rc=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()),&size);}while(rc==ERROR_BUFFER_OVERFLOW);
    if(rc==ERROR_NO_DATA)return {};
    if(rc!=NO_ERROR)throw std::runtime_error("GetAdaptersAddresses: "+std::to_string(rc));
    std::vector<std::wstring> result;
    for(auto a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());a;a=a->Next){
        if(a->OperStatus!=IfOperStatusUp||a->IfType==IF_TYPE_SOFTWARE_LOOPBACK)continue;
        for(auto u=a->FirstUnicastAddress;u;u=u->Next){
            if(!u->Address.lpSockaddr||u->Address.lpSockaddr->sa_family!=AF_INET)continue;
            auto addr=reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr;auto v=ntohl(addr.s_addr);
            if(!((v>>24)==10||(v>>20)==0xac1||(v>>16)==0xc0a8))continue;
            wchar_t ip[INET_ADDRSTRLEN]{};if(!InetNtopW(AF_INET,&addr,ip,INET_ADDRSTRLEN))throw std::runtime_error("InetNtopW: "+std::to_string(WSAGetLastError()));
            if(std::find(result.begin(),result.end(),ip)==result.end())result.emplace_back(ip);
        }
    }return result;
}
static void selectWebXrIp(const std::wstring& preferred){
    auto addresses=lanAddresses();
    addresses.emplace_back(L"127.0.0.1");
    SendMessageW(webXrIpBox,CB_RESETCONTENT,0,0);
    LRESULT selection=0;
    for(const auto& ip:addresses){
        const auto index=SendMessageW(webXrIpBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(ip.c_str()));
        if(index>=0&&ip==preferred)selection=index;
    }
    SendMessageW(webXrIpBox,CB_SETCURSEL,selection,0);
}
static void updateServerUrls(){
    const auto port=text(apiPortBox);
    put(apiUrlBox,L"http://127.0.0.1:"+port+L"/v1");
    std::wstring lan;
    for(const auto& ip:lanAddresses()){
        if(!lan.empty())lan+=L" ; ";
        lan+=L"http://"+ip+L":"+port+L"/v1";
    }
    put(apiLanBox,lan.empty()?L"No private IPv4 address":lan);
    const auto httpsIp=text(webXrIpBox);
    put(webXrUrlBox,httpsIp.empty()?L"":L"https://"+httpsIp+L":"+text(webXrPortBox)+L"/");
}
static fs::path httpsCertificatePath(){
    if(ini.empty())throw std::runtime_error("Settings directory unavailable");
    return ini.parent_path()/L"ChatR800ZZ-HTTPS-CA.cer";
}
static fs::path defaultWebXrFolder(){
    return ini.empty()?fs::path{}:ini.parent_path()/L"webxr";
}
static void saveWebXrSettings(){
    ensureUnicodeIni(ini);
    const auto port=number(webXrPortBox,1,65535,"WebXR port");
    if(!WritePrivateProfileStringW(L"Chat",L"WebXrPort",std::to_wstring(port).c_str(),ini.c_str())||
       !WritePrivateProfileStringW(L"Chat",L"WebXrIp",text(webXrIpBox).c_str(),ini.c_str())||
       !WritePrivateProfileStringW(L"Chat",L"WebXrFolder",text(webXrFolderBox).c_str(),ini.c_str()))
        throw std::runtime_error("Cannot save " + utf8(webXrServerLabel) + " settings");
}
static void restoreWebXrSettings(){
    put(webXrPortBox,ini.empty()?L"8443":getIni(L"WebXrPort",getIni(L"HttpsApiPort",L"8443").c_str()));
    selectWebXrIp(ini.empty()?L"":getIni(L"WebXrIp",getIni(L"HttpsApiIp",L"").c_str()));
    const auto folder=defaultWebXrFolder().wstring();
    put(webXrFolderBox,ini.empty()?folder:getIni(L"WebXrFolder",folder.c_str()));
}
static fs::path webXrFolder(){
    const fs::path root(text(webXrFolderBox));
    if(!root.is_absolute())throw std::runtime_error("Choose a WebXR folder");
    if(root==defaultWebXrFolder())fs::create_directories(root);
    if(!fs::is_directory(root))throw std::runtime_error("The selected WebXR folder is unavailable");
    return fs::canonical(root);
}
static void chooseWebXrFolder(){
    const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    BROWSEINFOW info{};
    info.hwndOwner=wnd;
    info.lpszTitle=L"Select the WebXR folder to share";
    info.ulFlags=BIF_RETURNONLYFSDIRS|(SUCCEEDED(com)?BIF_NEWDIALOGSTYLE:0);
    const auto selection=SHBrowseForFolderW(&info);
    wchar_t path[MAX_PATH]{};
    const bool found=selection&&SHGetPathFromIDListW(selection,path);
    CoTaskMemFree(selection);
    if(SUCCEEDED(com))CoUninitialize();
    if(found){
        localPreview.reset();
        put(webXrFolderBox,path);
    }
}
static bool skipsApiChecks(){return SendMessageW(skipApiChecksBox,BM_GETCHECK,0,0)==BST_CHECKED;}
static bool validApiKey(const std::wstring& key){
    return !key.empty()&&key.size()<=256&&
        std::none_of(key.begin(),key.end(),[](wchar_t c){return c<=32||c>=127;});
}
static void saveApiSettings(){
    ensureUnicodeIni(ini);
    const auto port=number(apiPortBox,1,65535,"API port");
    const auto key=text(apiKeyBox);
    const bool requireKey=!skipsApiChecks();
    const bool retiredKey=obsoleteApiKey(key);
    const bool validKey=validApiKey(key);
    if(requireKey&&retiredKey) throw std::runtime_error("API key contains the retired product name; enter a new key");
    if(requireKey&&!validKey) throw std::runtime_error("API key must be printable ASCII without spaces (1-256 characters)");
    if(!WritePrivateProfileStringW(L"Chat",L"ApiPort",std::to_wstring(port).c_str(),ini.c_str())||
       (validKey&&!retiredKey&&!WritePrivateProfileStringW(L"Chat",L"ApiKey",key.c_str(),ini.c_str()))||
       !WritePrivateProfileStringW(L"Chat",L"RequireApiKey",requireKey?L"1":L"0",ini.c_str()))
        throw std::runtime_error("Cannot save API settings");
}
static void restoreApiSettings(){
    put(apiPortBox,ini.empty()?L"8080":getIni(L"ApiPort",L"8080"));
    auto key=ini.empty()?std::wstring{}:getIni(L"ApiKey",L"");if(key.empty()||obsoleteApiKey(key))key=newApiKey();put(apiKeyBox,key);
    const bool skipChecks=ini.empty()||getIni(L"RequireApiKey",L"0")==L"0";
    SendMessageW(skipApiChecksBox,BM_SETCHECK,skipChecks?BST_CHECKED:BST_UNCHECKED,0);
    restoreWebXrSettings();
    updateServerUrls();
}
static bool anyServerRunning(){return apiServer.running()||webXrServer.running();}
static void refreshApi(){
    const bool running=apiServer.running();
    EnableWindow(apiBox,!closing&&!apiStopping);
    EnableWindow(webXrBox,!closing&&!webXrStopping);
    EnableWindow(skipApiChecksBox,!closing&&!apiStopping);
    EnableWindow(webXrIpBox,!webXrServer.running()&&!closing);
    EnableWindow(webXrChooseButton,!webXrServer.running()&&!closing);
    EnableWindow(webXrOpenButton,!closing);
    EnableWindow(webXrBrowserButton,webXrServer.running()&&!webXrStopping&&!closing);
    EnableWindow(webXrAppWindowButton,webXrServer.running()&&!webXrStopping&&!closing);
    SendMessageW(apiPortBox,EM_SETREADONLY,apiServer.running()||closing,0);
    SendMessageW(webXrPortBox,EM_SETREADONLY,webXrServer.running()||closing,0);
    SendMessageW(apiKeyBox,EM_SETREADONLY,running||closing||skipsApiChecks(),0);
}
static void stopServer(bool webXr){
    if(webXr)browser_preview::close();
    auto& server=webXr?webXrServer:apiServer;
    auto& stopping=webXr?webXrStopping:apiStopping;
    server.requestStop();
    stopping=server.running();
    SendMessageW(webXr?webXrBox:apiBox,BM_SETCHECK,BST_UNCHECKED,0);
    refreshApi();
}
static void stopServers(){localPreview.reset();stopServer(false);stopServer(true);}
static void toggleServer(bool webXr){
    const auto box=webXr?webXrBox:apiBox;
    const std::wstring label=webXr?webXrServerLabel:L"API server";
    if(SendMessageW(box,BM_GETCHECK,0,0)!=BST_CHECKED){
        stopServer(webXr);
        put(statusBox,label+L" stopping");
        return;
    }
    try{
        const auto port=number(webXr?webXrPortBox:apiPortBox,1,65535,webXr?"WebXR port":"API port");
        auto& other=webXr?apiServer:webXrServer;
        if(other.running()&&port==number(webXr?apiPortBox:webXrPortBox,1,65535,"Server port"))
            throw std::runtime_error("Use different ports for API Server and " + utf8(webXrServerLabel));
        if(webXr){
            selectWebXrIp(text(webXrIpBox));
            const auto root=webXrFolder();
            saveWebXrSettings();
            updateServerUrls();
            auto tls=std::make_shared<ovapi::TlsCredentials>(text(webXrIpBox),httpsCertificatePath());
            webXrServer.startWebXr(static_cast<unsigned short>(port),std::move(tls),root);
            activeWebXrRoot=root;
            appendLog(std::wstring(L"[")+webXrServerLabel+L": "+text(webXrUrlBox)+L"]\n[WebXR folder: "+root.wstring()+
                      L"]\n[HTTPS public root certificate: "+httpsCertificatePath().wstring()+L"]");
        }else{
            save(readUI());
            saveApiSettings();
            updateServerUrls();
            const bool skipChecks=skipsApiChecks();
            const auto savedKey=text(apiKeyBox);
            std::optional<std::string> key;
            if(validApiKey(savedKey)&&!obsoleteApiKey(savedKey))key=utf8(savedKey);
            apiServer.start(static_cast<unsigned short>(port),std::move(key),dispatchApi,skipChecks);
            appendLog(L"[API server: "+text(apiUrlBox)+
                      (skipChecks?L" (API key and model ID checks disabled)]":L"]"));
        }
        put(statusBox,label+L" started");
        refreshApi();
    }catch(...){
        SendMessageW(box,BM_SETCHECK,BST_UNCHECKED,0);
        refreshApi();
        throw;
    }
}
static void pollServer(ovapi::Server& server,HWND box,bool& stopping,bool webXr){
    const auto error=server.takeError();
    if(!error.empty())report(webXr?std::wstring(webXrServerLabel)+L": "+wide(error):wide(error));
    for(const auto& message:server.takeRequestMessages())
        appendLog((webXr?std::wstring(L"[")+webXrServerLabel+L"] ":L"[API] ")+wide(message));
    if(server.running())return;
    server.reap();
    if(stopping||SendMessageW(box,BM_GETCHECK,0,0)==BST_CHECKED){
        if(webXr)browser_preview::close();
        stopping=false;
        SendMessageW(box,BM_SETCHECK,BST_UNCHECKED,0);
        refreshApi();
        if(!closing&&error.empty())put(statusBox,webXr?std::wstring(webXrServerLabel)+L" stopped":L"API server stopped");
    }
}

static void refresh(){for(HWND h:{pathBox,deviceBox,contextBox,reserveBox,systemBox,browseBtn,ggufDownloadBtn,historyBtn,webOutputBox,loadBtn,saveBtn,clearBtn,tokensBox,resetBtn,singleBox})EnableWindow(h,!busy&&!closing);
    const bool canToggleThinking=!loaded||thinkingControl;
    EnableWindow(thinkingBox,!busy&&!closing&&canToggleThinking);
    put(thinkingBox,canToggleThinking?L"Thinking":L"Thinking (N/A)");
    const bool coding=SendMessageW(webOutputBox,BM_GETCHECK,0,0)==BST_CHECKED;
    EnableWindow(loadBtn,!busy&&!closing&&!devices.empty());
    EnableWindow(sendBtn,!busy&&!closing);
    EnableWindow(displayCodeBox,!busy&&!closing&&coding);
    EnableWindow(stopBtn,busy&&generating&&!closing);
    EnableWindow(attachBtn,!busy&&!closing);
    EnableWindow(attachedFilesBox,!busy&&!closing&&!attachments.empty());
    EnableWindow(removeAttachmentBtn,!busy&&!closing&&!attachments.empty());
    static bool chatWasLoaded=false;
    if(chatWasLoaded!=loaded){
        chatWasLoaded=loaded;
        InvalidateRect(outputBox,nullptr,TRUE);
    }
    refreshApi();
}
static void updateJobStatus(){
    if(!jobProgress||closing)return;
    constexpr wchar_t spinner[]=L"-/|\\";
    const auto now=steady_clock::now();
    const auto elapsed=now-jobProgress->started;
    const auto frame=(duration_cast<milliseconds>(elapsed).count()/250)%4;
    const auto elapsedSeconds=duration_cast<seconds>(elapsed).count();
    const auto remainder=elapsedSeconds%60;
    std::wstring status=generating
        ? (stopRequested.load()?L"Stopping generation ":L"Generating ")
        : L"Loading model ";
    status+=spinner[frame];
    status+=L"  "+std::to_wstring(elapsedSeconds/60)+L":"+
        (remainder<10?L"0":L"")+std::to_wstring(remainder)+L" elapsed";
    if(generating){
        if(jobProgress->lastOutput)
            status+=L"  |  Last output "+std::to_wstring(duration_cast<seconds>(now-*jobProgress->lastOutput).count())+L" s ago";
        else status+=L"  |  Waiting for first output";
    }
    if(text(statusBox)!=status)put(statusBox,status);
}

static void submit(Job j){
    stopRequested=false;
    activeJob=j.kind;
    busy=true;
    generating=j.kind==Job::Ask;
    jobProgress.reset();
    if(generating||j.kind==Job::Load)jobProgress=JobProgress{steady_clock::now(),std::nullopt};
    {
        std::lock_guard<std::mutex> lock(mx);
        pending=std::move(j);
        queued=true;
        updates={};
    }
    cv.notify_one();
    refresh();
    updateJobStatus();
}
static void loadSelectedModel(){
    if(busy||closing)return;
    auto settings=readUI();
    save(settings);
    active=settings;
    loaded=false;
    imageInput=false;
    chatHasAttachments=false;
    updateMaxPrompt();
    submit({Job::Load,settings,{}});
}
using ModelHistory = std::vector<std::wstring>;

static fs::path modelHistoryFile(){
    if(ini.empty())throw std::runtime_error("Model history directory unavailable");
    return ini.parent_path()/L"model-history.txt";
}

static ModelHistory readModelHistory(){
    const auto file=modelHistoryFile();
    std::ifstream input(file,std::ios::binary);
    if(!input && !fs::exists(file))return {};
    if(!input)throw std::runtime_error("Cannot open model history");
    ModelHistory paths;
    std::string line;
    while(std::getline(input,line)){
        if(!line.empty())paths.push_back(wide(line));
    }
    if(input.bad())throw std::runtime_error("Cannot read model history");
    return paths;
}

static void saveModelHistory(const ModelHistory& paths){
    const auto file=modelHistoryFile();
    auto temp=file;
    temp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    try{
        std::ofstream output(temp,std::ios::binary|std::ios::trunc);
        for(const auto& path:paths)output<<utf8(path)<<'\n';
        output.close();
        if(!output)throw std::runtime_error("Cannot write model history");
        if(!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING))
            throw std::runtime_error("Cannot replace model history");
    }catch(...){
        std::error_code ignored;
        fs::remove(temp,ignored);
        throw;
    }
}

static void rememberModel(const std::wstring& path){
    const auto fullPath=fs::absolute(fs::path(path)).lexically_normal().wstring();
    auto paths=readModelHistory();
    if(!paths.empty() && paths.front()==fullPath)return;
    const auto previous=std::find_if(paths.begin(),paths.end(),[&](const std::wstring& entry){
        return CompareStringOrdinal(entry.c_str(),-1,fullPath.c_str(),-1,TRUE)==CSTR_EQUAL;
    });
    if(previous!=paths.end())paths.erase(previous);
    paths.insert(paths.begin(),fullPath);
    saveModelHistory(paths);
}

struct ModelHistoryDialog {
    ModelHistory paths;
    int selected=-1;
    bool changed=false;
};

static void updateHistoryButtons(HWND dialog, int index, int count){
    EnableWindow(GetDlgItem(dialog,IDOK),index>=0);
    EnableWindow(GetDlgItem(dialog,IDC_MODEL_HISTORY_REMOVE),index>=0);
    EnableWindow(GetDlgItem(dialog,IDC_MODEL_HISTORY_UP),index>0);
    EnableWindow(GetDlgItem(dialog,IDC_MODEL_HISTORY_DOWN),index>=0 && index+1<count);
}

static void fillHistoryList(HWND dialog, const ModelHistory& paths, int index){
    const auto list=GetDlgItem(dialog,IDC_MODEL_HISTORY_LIST);
    SendMessageW(list,LB_RESETCONTENT,0,0);
    const auto dc=GetDC(list);
    HGDIOBJ fontBefore=nullptr;
    if(dc)fontBefore=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(list,WM_GETFONT,0,0)));
    LONG extent=0;
    for(const auto& path:paths){
        SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(path.c_str()));
        SIZE size{};
        if(dc && GetTextExtentPoint32W(dc,path.data(),static_cast<int>(path.size()),&size))
            extent=std::max(extent,size.cx);
    }
    if(dc){
        if(fontBefore)SelectObject(dc,fontBefore);
        ReleaseDC(list,dc);
    }
    SendMessageW(list,LB_SETHORIZONTALEXTENT,extent+12,0);
    SendMessageW(list,LB_SETCURSEL,index,0);
    ShowWindow(list,paths.empty()?SW_HIDE:SW_SHOW);
    ShowWindow(GetDlgItem(dialog,IDC_MODEL_HISTORY_EMPTY),paths.empty()?SW_SHOW:SW_HIDE);
    updateHistoryButtons(dialog,index,static_cast<int>(paths.size()));
}

static INT_PTR CALLBACK modelHistoryProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam){
    if(message==WM_INITDIALOG){
        auto* state=reinterpret_cast<ModelHistoryDialog*>(lParam);
        SetWindowLongPtrW(dialog,DWLP_USER,lParam);
        fillHistoryList(dialog,state->paths,state->paths.empty()?-1:0);
        return TRUE;
    }
    if(message==WM_CLOSE){
        EndDialog(dialog,IDCANCEL);
        return TRUE;
    }
    if(message!=WM_COMMAND)return FALSE;

    auto& state=*reinterpret_cast<ModelHistoryDialog*>(GetWindowLongPtrW(dialog,DWLP_USER));
    const auto list=GetDlgItem(dialog,IDC_MODEL_HISTORY_LIST);
    auto index=static_cast<int>(SendMessageW(list,LB_GETCURSEL,0,0));
    const auto count=static_cast<int>(state.paths.size());
    const auto id=LOWORD(wParam);
    if(id==IDCANCEL){
        EndDialog(dialog,IDCANCEL);
        return TRUE;
    }
    if(id==IDC_MODEL_HISTORY_LIST && HIWORD(wParam)==LBN_SELCHANGE){
        updateHistoryButtons(dialog,index,count);
        return TRUE;
    }
    if(index<0 || index>=count)return FALSE;
    if(id==IDOK || (id==IDC_MODEL_HISTORY_LIST && HIWORD(wParam)==LBN_DBLCLK)){
        state.selected=index;
        EndDialog(dialog,IDOK);
        return TRUE;
    }
    if(id==IDC_MODEL_HISTORY_REMOVE){
        state.paths.erase(state.paths.begin()+index);
        index=std::min(index,count-2);
    }else if(id==IDC_MODEL_HISTORY_UP && index>0){
        std::swap(state.paths[index],state.paths[index-1]);
        --index;
    }else if(id==IDC_MODEL_HISTORY_DOWN && index+1<count){
        std::swap(state.paths[index],state.paths[index+1]);
        ++index;
    }else return FALSE;
    state.changed=true;
    fillHistoryList(dialog,state.paths,index);
    return TRUE;
}

static void showModelHistory(){
    ModelHistoryDialog state{readModelHistory()};
    const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_MODEL_HISTORY),
                                      wnd,modelHistoryProc,reinterpret_cast<LPARAM>(&state));
    if(result==-1)throw std::runtime_error("Cannot open Model History");
    if(state.changed)saveModelHistory(state.paths);
    if(result==IDOK){
        put(pathBox,state.paths[state.selected]);
        put(statusBox,selectedDevice().empty()?L"Select a compatible device and click Load":L"Click Load to load the selected model");
    }
}

static void selectModelFile(const fs::path& model){
    put(pathBox,model.wstring());
    if(selectedDevice().empty()){
        put(statusBox,L"Select a compatible device and click Load");
        return;
    }
    loadSelectedModel();
}
static void browse(){std::vector<wchar_t> buf(32768); auto old=text(pathBox);if(old.size()<buf.size())std::copy(old.begin(),old.end(),buf.begin());OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=wnd;o.lpstrFile=buf.data();o.nMaxFile=(DWORD)buf.size();o.lpstrFilter=L"LLM models (OpenVINO IR or GGUF)\0openvino_model.xml;*.gguf\0OpenVINO LLM (openvino_model.xml)\0openvino_model.xml\0GGUF models (*.gguf)\0*.gguf\0\0";o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER; if(GetOpenFileNameW(&o))selectModelFile(buf.data());else if(auto e=CommDlgExtendedError())throw std::runtime_error("File dialog error: "+std::to_string(e));}
static void showAttachments(size_t selection=0){
    SendMessageW(attachedFilesBox,CB_RESETCONTENT,0,0);
    if(attachments.empty()){
        SendMessageW(attachedFilesBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"No attachments"));
        selection=0;
    }else{
        for(const auto& path:attachments)
            SendMessageW(attachedFilesBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(path.filename().c_str()));
        selection=std::min(selection,attachments.size()-1);
    }
    SendMessageW(attachedFilesBox,CB_SETCURSEL,selection,0);
    refresh();
}

static void attachFiles(){
    std::vector<wchar_t> names(32768);
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=wnd;
    dialog.lpstrTitle=L"Attach text files or images";
    dialog.lpstrFile=names.data();
    dialog.nMaxFile=static_cast<DWORD>(names.size());
    dialog.lpstrFilter=L"All files\0*.*\0Text and source files\0*.txt;*.md;*.csv;*.tsv;*.json;*.xml;*.html;*.htm;*.ini;*.log;*.cpp;*.h;*.py;*.js;*.css\0PNG and JPEG images\0*.png;*.jpg;*.jpeg\0\0";
    dialog.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST;
    if(!GetOpenFileNameW(&dialog)){
        if(auto error=CommDlgExtendedError())throw std::runtime_error("Attachment dialog error: "+std::to_string(error));
        return;
    }
    auto next=attachments;
    auto add=[&](fs::path path){
        if(std::none_of(next.begin(),next.end(),[&](const fs::path& existing){
            return CompareStringOrdinal(existing.c_str(),-1,path.c_str(),-1,TRUE)==CSTR_EQUAL;
        })){
            if(next.size()>=chat_attachments::maxFiles)throw std::runtime_error("Attach up to 8 files per message");
            next.push_back(std::move(path));
        }
    };
    const fs::path first(names.data());
    const auto* item=names.data()+wcslen(names.data())+1;
    if(!*item)add(first);
    else for(;*item;item+=wcslen(item)+1)add(first/item);
    attachments=std::move(next);
    showAttachments(attachments.size()-1);
    if(!imageInput && std::any_of(attachments.begin(),attachments.end(),chat_attachments::isImage))
        put(statusBox,L"To send images, load a compatible GGUF with its mmproj file.");
}

static void removeAttachment(){
    const auto index=SendMessageW(attachedFilesBox,CB_GETCURSEL,0,0);
    if(index<0||static_cast<size_t>(index)>=attachments.size())return;
    attachments.erase(attachments.begin()+index);
    showAttachments(static_cast<size_t>(index));
}

static void downloadGguf(){
    const fs::path current(text(pathBox));
    fs::path folder;
    if(current.is_absolute()&&fs::is_directory(current.parent_path())) folder=current.parent_path();
    else if(!ini.empty()) folder=ini.parent_path()/L"llm";
    else throw std::runtime_error("Cannot locate the default GGUF folder");
    if(auto model=selectGgufDownload(wnd,std::move(folder)))selectModelFile(*model);
}
static HWND control(const wchar_t* cls,const wchar_t* title,DWORD style,int id=0,DWORD ex=0){auto h=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,0,0,0,0,wnd,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);if(!h)throw std::runtime_error("Cannot create UI control");SendMessageW(h,WM_SETFONT,(WPARAM)font,TRUE);return h;}
// 20261129 - Collapse model settings without changing their values or the loaded model.
static void layout(int w,int h){
    auto place=[](HWND control,int x,int y,int width,int height){
        MoveWindow(control,x,y,std::max(1,width),std::max(1,height),FALSE);
    };
    TEXTMETRICW metrics{};
    int fontHeight=14;
    int serverLabelWidth=165;
    int codingWidth=255, displayCodeWidth=100;
    if(auto dc=GetDC(wnd)){
        const auto previous=SelectObject(dc,font);
        if(GetTextMetricsW(dc,&metrics))fontHeight=metrics.tmHeight;
        SIZE serverLabelSize{};
        if(GetTextExtentPoint32W(dc,webXrServerLabel,lstrlenW(webXrServerLabel),&serverLabelSize))
            serverLabelWidth=std::max(serverLabelWidth,static_cast<int>(serverLabelSize.cx)+24);
        SIZE labelSize{};
        if(GetTextExtentPoint32W(dc,codingLabel,lstrlenW(codingLabel),&labelSize))
            codingWidth=labelSize.cx+28;
        if(GetTextExtentPoint32W(dc,displayCodeLabel,lstrlenW(displayCodeLabel),&labelSize))
            displayCodeWidth=labelSize.cx+28;
        if(previous)SelectObject(dc,previous);
        ReleaseDC(wnd,dc);
    }
    const int lineHeight=fontHeight+5;
    const int rowStep=lineHeight+3;
    const int margin=5;
    const auto rowY=[=](int row){return margin+row*rowStep;};
    auto cell=[&](HWND control,int x,int row,int width){place(control,x,rowY(row),width,lineHeight);};
    auto label=[&](HWND control,int x,int row,int width){place(control,x,rowY(row)+2,width,fontHeight+1);};
    const bool expanded=SendMessageW(settingsBox,BM_GETCHECK,0,0)==BST_CHECKED;
    cell(settingsBox,12,0,100);
    label(websiteLink,120,0,78);label(channelLink,208,0,63);label(chatVrmLink,281,0,160);
    place(maxPromptHint,451,rowY(0)+1,w-451-(expanded?12:200),lineHeight);
    for(HWND control:{lPath,pathBox,browseBtn,ggufDownloadBtn,historyBtn,lDevice,deviceBox,lContext,contextBox,lReserve,reserveBox,lTokens,tokensBox,resetBtn,thinkingBox,apiBox,lApiPort,apiPortBox,skipApiChecksBox,lApiKey,apiKeyBox,apiUrlBox,lApiLocal,lApiLan,lApiName,apiLanBox,apiNameBox,
                webXrBox,webXrPortBox,webXrIpBox,webXrUrlBox,lWebXrPort,lWebXrIp,lWebXrUrl,webXrCertificateButton,
                lWebXrFolder,webXrFolderBox,webXrChooseButton,webXrOpenButton,webXrBrowserButton,webXrAppWindowButton})
        ShowWindow(control,expanded?SW_SHOW:SW_HIDE);
    if(expanded){
        label(lPath,12,1,95);cell(pathBox,110,1,w-534);cell(historyBtn,w-416,1,66);cell(ggufDownloadBtn,w-342,1,142);
        cell(browseBtn,w-192,1,86);cell(loadBtn,w-98,1,86);
        label(lDevice,12,2,95);place(deviceBox,110,rowY(2),w-242,200);cell(thinkingBox,w-120,2,108);
        label(lContext,12,3,100);cell(contextBox,114,3,75);label(lReserve,201,3,104);cell(reserveBox,307,3,65);
        label(lTokens,385,3,85);cell(tokensBox,474,3,68);cell(resetBtn,554,3,124);cell(saveBtn,w-98,3,86);
        cell(apiBox,12,4,110);label(lApiPort,126,4,35);cell(apiPortBox,166,4,60);cell(skipApiChecksBox,244,4,250);
        const int rightColumn=w*42/100;
        const int rightField=rightColumn+90;
        label(lApiLocal,12,5,100);cell(apiUrlBox,114,5,rightColumn-126);
        label(lApiLan,rightColumn,5,88);cell(apiLanBox,rightField,5,w-rightField-12);
        label(lApiName,12,6,100);cell(apiNameBox,114,6,rightColumn-126);
        label(lApiKey,rightColumn,6,88);cell(apiKeyBox,rightField,6,w-rightField-12);
        const int serverControlsOffset=serverLabelWidth-110;
        cell(webXrBox,12,7,serverLabelWidth);label(lWebXrPort,126+serverControlsOffset,7,35);cell(webXrPortBox,166+serverControlsOffset,7,60);
        cell(webXrAppWindowButton,244+serverControlsOffset,7,130);cell(webXrBrowserButton,380+serverControlsOffset,7,135);
        cell(webXrCertificateButton,521+serverControlsOffset,7,130);
        label(lWebXrIp,12,8,100);place(webXrIpBox,114,rowY(8),170,220);
        label(lWebXrUrl,300,8,92);cell(webXrUrlBox,394,8,w-406);
        label(lWebXrFolder,12,9,100);cell(webXrFolderBox,114,9,w-328);
        cell(webXrChooseButton,w-206,9,94);cell(webXrOpenButton,w-106,9,94);
    }else{
        cell(loadBtn,w-192,0,86);cell(saveBtn,w-98,0,86);
    }
    const int systemRow=expanded?10:1;
    label(lSystem,12,systemRow,95);cell(systemBox,110,systemRow,w-122);
    const int outputY=rowY(systemRow+1);
    const int footerY=h-margin-lineHeight;
    const int attachmentsY=footerY-rowStep;
    const int dividerHeight=9;
    const int minInputHeight=std::max(2*lineHeight+3,fontHeight*4);
    const int minHistoryHeight=3*lineHeight;
    const int chatHeight=attachmentsY-6-dividerHeight-rowStep-outputY;
    const int maxInputHeight=std::max(minInputHeight,chatHeight-minHistoryHeight);
    const int inputHeight=std::clamp(requestedInputHeight.value_or(chatHeight/3),minInputHeight,maxInputHeight);
    const int inputY=attachmentsY-3-inputHeight;
    inputDivider={12,inputY-dividerHeight,w-12,inputY};
    const int chatToolsY=inputDivider.top-rowStep;
    place(outputBox,12,outputY,w-24,chatToolsY-outputY-3);
    place(singleBox,12,chatToolsY,150,lineHeight);place(fontLabel,170,chatToolsY+2,120,fontHeight+1);
    const int codingX=std::min(525,w-12-codingWidth-8-displayCodeWidth);
    place(fontSlider,295,chatToolsY,codingX-305,lineHeight);
    place(webOutputBox,codingX,chatToolsY,codingWidth,lineHeight);
    place(displayCodeBox,codingX+codingWidth+8,chatToolsY,displayCodeWidth,lineHeight);
    place(inputBox,12,inputY,w-124,inputHeight);
    place(sendBtn,w-100,inputY,88,lineHeight);place(stopBtn,w-100,inputY+rowStep,88,lineHeight);
    place(attachBtn,12,attachmentsY,110,lineHeight);
    place(attachedFilesBox,130,attachmentsY,w-240,170);
    place(removeAttachmentBtn,w-102,attachmentsY,90,lineHeight);
    place(clearBtn,12,footerY,110,lineHeight);place(statusBox,134,footerY+1,w-146,fontHeight+2);
    RedrawWindow(wnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
static std::wstring chatVrmUrl(LANGID language) {
    const wchar_t* code = L"en";
    switch (PRIMARYLANGID(language)) {
        case LANG_RUSSIAN: code = L"ru"; break;
        case LANG_SPANISH: code = L"es"; break;
        case LANG_THAI: code = L"th"; break;
        case LANG_CHINESE: code = L"cn"; break;
        case LANG_KOREAN: code = L"kr"; break;
        case LANG_JAPANESE: code = L"jp"; break;
    }
    return std::wstring(L"https://vr180g.com/chatvrm?l=") + code;
}

// Open the project's public links in the default browser.
static void openLink(const wchar_t* url){
    const auto result=reinterpret_cast<INT_PTR>(ShellExecuteW(wnd,L"open",url,nullptr,nullptr,SW_SHOWNORMAL));
    if(result<=32)throw std::runtime_error("Cannot open website: "+std::to_string(result));
}
struct FileConflict {
    fs::path root, original, suggestion, renamed;
};

static INT_PTR CALLBACK fileConflictProc(HWND dialog,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_INITDIALOG){
        const auto& file=*reinterpret_cast<FileConflict*>(lp);
        SetWindowLongPtrW(dialog,DWLP_USER,lp);
        put(GetDlgItem(dialog,IDC_WEBXR_CONFLICT_PATH),file.original.wstring());
        const auto entry=GetDlgItem(dialog,IDC_WEBXR_CONFLICT_NAME);
        put(entry,file.suggestion.wstring());
        SetFocus(entry);
        SendMessageW(entry,EM_SETSEL,0,-1);
        return FALSE;
    }
    if(message==WM_CLOSE){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(message!=WM_COMMAND)return FALSE;
    const auto id=LOWORD(wp);
    if(id==IDCANCEL||id==IDC_WEBXR_OVERWRITE){EndDialog(dialog,id);return TRUE;}
    if(id!=IDOK)return FALSE;

    auto& file=*reinterpret_cast<FileConflict*>(GetWindowLongPtrW(dialog,DWLP_USER));
    try{
        const auto name=webxr_output::filename(utf8(text(GetDlgItem(dialog,IDC_WEBXR_CONFLICT_NAME))));
        const auto destination=file.original.parent_path()/name;
        if(webxr_output::entryExists(file.root,destination))throw std::runtime_error("That name already exists");
        file.renamed=destination;
        EndDialog(dialog,IDOK);
    }catch(const std::exception& e){
        put(GetDlgItem(dialog,IDC_WEBXR_CONFLICT_STATUS),wide(e.what()));
    }
    return TRUE;
}

static fs::path saveWebFile(const fs::path& root,fs::path& file,std::string_view content){
    while(!webxr_output::save(root,file,content)){
        FileConflict conflict{root,file,webxr_output::availableName(root,file),{}};
        const auto choice=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_WEBXR_FILE_CONFLICT),
                                          wnd,fileConflictProc,reinterpret_cast<LPARAM>(&conflict));
        if(choice==-1)throw std::runtime_error("Cannot open the file conflict dialog");
        if(choice==IDCANCEL||closing)return {};
        if(choice==IDC_WEBXR_OVERWRITE){
            webxr_output::save(root,file,content,true);
            return file;
        }
        file=std::move(conflict.renamed);
    }
    return file;
}

static std::wstring webPreviewBase(const fs::path& root){
    if(webXrServer.running()&&!webXrStopping&&root==activeWebXrRoot)return text(webXrUrlBox);
    if(!localPreview||!localPreview->running()||root!=localPreviewRoot){
        localPreview.reset();
        auto server=std::make_unique<ovapi::Server>();
        localPreviewPort=server->startLocalFiles(root);
        localPreviewRoot=root;
        localPreview=std::move(server);
    }
    return L"http://127.0.0.1:"+std::to_wstring(localPreviewPort)+L"/";
}

static std::wstring webActionTarget(const webxr_output::Action& action){
    const wchar_t* operation=L"open HTML";
    if(action.kind==webxr_output::Action::Kind::Save)operation=L"save";
    else if(action.kind==webxr_output::Action::Kind::MakeDirectory)operation=L"create directory";
    return std::wstring(L"WebXR ")+operation+L" "+wide(webxr_output::pathForLog(action.name));
}

static void applyWebActions(const fs::path& root,const std::vector<webxr_output::Action>& actions,const std::wstring& generationStatus={}){
    std::vector<std::pair<fs::path,fs::path>> saves;
    for(const auto& action:actions){
        if(closing)break;
        fs::path name, target;
        try{
            name=webxr_output::relativePath(root,action.name);
            target=name;
            if(action.kind==webxr_output::Action::Kind::MakeDirectory){
                webxr_output::makeDirectories(root,name);
                appendLog(L"[Directory ready: "+(root/name).wstring()+L"]");
            }else if(action.kind==webxr_output::Action::Kind::Save){
                saves.emplace_back(name,fs::path{});
                const auto file=saveWebFile(root,target,action.text);
                if(file.empty())appendLog(L"[Save cancelled: "+name.wstring()+L"]");
                else {
                    saves.back().second=file;
                    appendLog(L"[Saved "+(root/file).wstring()+L"]");
                }
            }else{
                const auto previous=std::find_if(saves.rbegin(),saves.rend(),[&](const auto& saved){
                    return CompareStringOrdinal(name.c_str(),-1,saved.first.c_str(),-1,TRUE)==CSTR_EQUAL;
                });
                if(previous!=saves.rend()&&previous->second.empty()){
                    appendLog(L"["+webActionTarget(action)+L": save did not complete]");
                    continue;
                }
                if(previous!=saves.rend())target=previous->second;
                std::wstring urlPath;
                try{
                    urlPath=webxr_output::htmlUrlPath(root,target);
                }catch(const webxr_output::HtmlFileNotFound& e){
                    if(!generationStatus.empty()&&previous==saves.rend())
                        throw std::runtime_error(std::string(e.what())+
                            ". No save command for this file was recognized in this reply.");
                    throw;
                }
                const auto url=webPreviewBase(root)+urlPath;
                openLink(url.c_str());
                appendLog(L"[Opened "+url+L"]");
            }
        }catch(const std::exception& e){
            auto targetLabel=webActionTarget(action);
            if(target!=name&&!target.empty())
                targetLabel+=L" (selected path "+wide(webxr_output::pathForLog(target.u8string()))+L")";
            report(targetLabel+L": "+wide(e.what()));
            if(!generationStatus.empty())put(statusBox,L"WebXR error | "+generationStatus);
        }
    }
}

static void sendChat(){
    if(busy||closing)return;
    const auto q=text(inputBox);
    const auto lastQuestionCharacter=q.find_last_not_of(L" \t\r\n");
    const bool hasQuestion=lastQuestionCharacter!=std::wstring::npos;
    auto prompt=hasQuestion?utf8(q):std::string("Please review the attached files.");
    const bool webOutput=SendMessageW(webOutputBox,BM_GETCHECK,0,0)==BST_CHECKED;
    if(webOutput&&hasQuestion&&attachments.empty()){
        if(auto action=webxr_output::command(prompt)){
            try{
                const auto root=webXrFolder();
                put(inputBox,L"");
                applyWebActions(root,{*action});
            }catch(const std::exception& e){
                report(webActionTarget(*action)+L": "+wide(e.what()));
            }
            return;
        }
    }
    if(!loaded){
        report(L"Please load a model.");
        return;
    }
    if(!hasQuestion&&attachments.empty())return;
    if(!imageInput && std::any_of(attachments.begin(),attachments.end(),chat_attachments::isImage))
        throw std::runtime_error("Image input requires a compatible GGUF loaded with its matching mmproj file on CPU, CUDA or Vulkan.");
    auto settings=readUI();
    if(settings.path!=active.path||settings.device!=active.device||
       settings.reserve!=active.reserve||settings.system!=active.system)
        throw std::runtime_error("Settings changed: click Load to apply them");
    replyWebRoot=webOutput?webXrFolder():fs::path{};
    save(settings);
    settings.context=effectiveMaxPrompt.load();
    std::wstring transcript;
    for(const auto& path:attachments)transcript+=L"\n[Attached: "+path.filename().wstring()+L"]";
    transcript+=L"\nYou: ";
    if(hasQuestion)transcript.append(q,0,lastQuestionCharacter+1);
    append(transcript+L"\nAI: ");
    if(attachments.empty())put(inputBox,L"");
    else submittedAttachmentPrompt=q;
    const bool displayCode=webOutput&&SendMessageW(displayCodeBox,BM_GETCHECK,0,0)==BST_CHECKED;
    submit({Job::Ask,settings,std::move(prompt),webOutput,attachments,displayCode});
}

// 20261130 - List all supported backend/device pairs independently, with explicit labels.
static LlamaBackend::DeviceList::const_iterator firstDiscreteVulkan(const LlamaBackend::DeviceList& vulkanDevices){
    using Microsoft::WRL::ComPtr;
    struct Module {
        HMODULE handle=LoadLibraryExW(L"dxcore.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        ~Module(){if(handle)FreeLibrary(handle);}
    } module;
    if(!module.handle)return vulkanDevices.end();
    using CreateFactory=HRESULT(WINAPI*)(REFIID,void**);
    const auto createFactory=reinterpret_cast<CreateFactory>(GetProcAddress(module.handle,"DXCoreCreateAdapterFactory"));
    if(!createFactory)return vulkanDevices.end();

    ComPtr<IDXCoreAdapterFactory> factory;
    ComPtr<IDXCoreAdapterList> adapters;
    if(FAILED(createFactory(IID_PPV_ARGS(factory.GetAddressOf())))||
       FAILED(factory->CreateAdapterList(1,&DXCORE_ADAPTER_ATTRIBUTE_D3D12_GRAPHICS,
                                         IID_PPV_ARGS(adapters.GetAddressOf()))))return vulkanDevices.end();
    std::vector<std::pair<std::wstring,bool>> graphics;
    for(UINT index=0;index<adapters->GetAdapterCount();++index){
        ComPtr<IDXCoreAdapter> adapter;
        bool hardware=false,integrated=true;
        size_t bytes=0;
        if(FAILED(adapters->GetAdapter(index,IID_PPV_ARGS(adapter.GetAddressOf())))||
           FAILED(adapter->GetProperty(DXCoreAdapterProperty::IsHardware,&hardware))||!hardware||
           FAILED(adapter->GetProperty(DXCoreAdapterProperty::IsIntegrated,&integrated))||
           FAILED(adapter->GetPropertySize(DXCoreAdapterProperty::DriverDescription,&bytes))||!bytes)continue;
        std::string name(bytes,'\0');
        if(FAILED(adapter->GetProperty(DXCoreAdapterProperty::DriverDescription,bytes,name.data())))continue;
        if(const auto end=name.find('\0');end!=std::string::npos)name.resize(end);
        graphics.emplace_back(wide(name),!integrated);
    }
    return std::find_if(vulkanDevices.begin(),vulkanDevices.end(),[&](const auto& device){
        bool matched=false;
        for(const auto& [name,discrete]:graphics){
            if(CompareStringOrdinal(device.second.c_str(),-1,name.c_str(),-1,TRUE)!=CSTR_EQUAL)continue;
            if(!discrete)return false;
            matched=true;
        }
        return matched;
    });
}

static void enumerateDevices(){
    deviceCatalog.clear();
    defaultGgufDevice=L"CPU";
    try {
        ov::Core core;
        for(const auto& d:core.get_available_devices()){
            const bool gpu=d=="GPU"||d.rfind("GPU.",0)==0;
            if(d!="CPU"&&d!="NPU"&&!gpu)continue;
            auto id=wide(d);std::wstring name;
            try{name=wide(core.get_property(d,ov::device::full_name));if(name.empty())throw std::runtime_error("Empty device name");}
            catch(const std::exception& e){report(L"Device "+id+L": "+wide(e.what()));if(gpu)continue;name=L"Name unavailable";}
            // OpenVINO officially supports Intel GPUs, not non-Intel OpenCL devices.
            if(gpu){auto vendorName=name;for(auto& c:vendorName)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
                if(vendorName.find(L"intel")==std::wstring::npos){append(L"[OpenVINO GPU excluded: "+name+L"; use a native GPU backend]\n");continue;}}
            auto label=(gpu?L"GPU : ":d=="NPU"?L"NPU : ":L"CPU : ")+name+L" (OpenVINO, "+id+L")";
            deviceCatalog.emplace_back(id,label);
        }
    }catch(const std::exception& e){report(wide(e.what()));}
    for(const std::wstring backend:{L"CUDA",L"Vulkan"}){
        try{
            const auto list=LlamaBackend::gpuDevices(backend);
            if(!list.empty()&&backend==L"CUDA")defaultGgufDevice=list.front().first;
            if(!list.empty()&&backend==L"Vulkan"&&defaultGgufDevice==L"CPU"){
                const auto discrete=firstDiscreteVulkan(list);
                if(discrete!=list.end())defaultGgufDevice=discrete->first;
            }
            append(L"["+backend+L" discovery: "+std::to_wstring(list.size())+L" device(s)]\n");
            for(const auto& d:list){auto label=L"GPU : "+d.second+L" ("+backend+L", "+d.first+L")";deviceCatalog.emplace_back(d.first,label);append(L"["+label+L"]\n");}
        }catch(const std::exception& e){report(backend+L" discovery: "+wide(e.what()));}
    }
    // 20261130 - Keep CPU and NPU at the top, then list all GPU backends.
    auto rank=[](const auto& d){return d.first==L"CPU"?0:d.first==L"NPU"?1:2;};
    std::stable_sort(deviceCatalog.begin(),deviceCatalog.end(),[&](const auto& a,const auto& b){return rank(a)<rank(b);});
    populateDevices(L"");
    if(deviceCatalog.empty())report(L"No inference devices detected");
}
// 20261130 - Migrate legacy settings once, retaining the existing API credentials.
static void createUI(){font=(HFONT)GetStockObject(DEFAULT_GUI_FONT);maxPromptHint=control(L"STATIC",L"",SS_LEFT);settingsBox=control(L"BUTTON",L"Settings",BS_AUTOCHECKBOX|WS_TABSTOP,110);SendMessageW(settingsBox,BM_SETCHECK,BST_CHECKED,0);thinkingBox=control(L"BUTTON",L"Thinking",BS_AUTOCHECKBOX|WS_TABSTOP,113);apiBox=control(L"BUTTON",L"API Server",BS_AUTOCHECKBOX|WS_TABSTOP,114);skipApiChecksBox=control(L"BUTTON",L"Skip API key and model ID checks",BS_AUTOCHECKBOX|WS_TABSTOP,115);lApiPort=control(L"STATIC",L"Port",0);apiPortBox=control(L"EDIT",L"8080",ES_NUMBER|WS_TABSTOP,0,WS_EX_CLIENTEDGE);apiUrlBox=control(L"EDIT",L"",ES_READONLY|ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);lApiLocal=control(L"STATIC",L"AI local URL",0);lApiLan=control(L"STATIC",L"AI LAN URL",0);lApiName=control(L"STATIC",L"AI name",0);apiLanBox=control(L"EDIT",L"",ES_READONLY|ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);apiNameBox=control(L"EDIT",L"r800zz",ES_READONLY|ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);lApiKey=control(L"STATIC",L"API key",0);apiKeyBox=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);SendMessageW(thinkingBox,BM_SETCHECK,BST_UNCHECKED,0);websiteLink=control(WC_LINK,L"<a href=\"https://vr180g.com\">vr180g.com</a>",WS_TABSTOP,111);channelLink=control(WC_LINK,L"<a href=\"https://www.youtube.com/@R800ZZ\">R800ZZ</a>",WS_TABSTOP,112);
    const auto chatVrmAnchor = L"<a href=\"" + chatVrmUrl(GetUserDefaultUILanguage()) + L"\">ChatVRM_R800ZZ_Edition</a>";
    chatVrmLink = control(WC_LINK, chatVrmAnchor.c_str(), WS_TABSTOP, 117);
    webXrBox=control(L"BUTTON",webXrServerLabel,BS_AUTOCHECKBOX|WS_TABSTOP,120);
    lWebXrPort=control(L"STATIC",L"Port",0);
    webXrPortBox=control(L"EDIT",L"8443",ES_NUMBER|WS_TABSTOP,0,WS_EX_CLIENTEDGE);
    lWebXrIp=control(L"STATIC",L"HTTPS IPv4",0);
    webXrIpBox=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,118);
    lWebXrUrl=control(L"STATIC",L"WebXR URL",0);
    webXrUrlBox=control(L"EDIT",L"",ES_READONLY|ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);
    lWebXrFolder=control(L"STATIC",L"WebXR folder",0);
    webXrFolderBox=control(L"EDIT",L"",ES_READONLY|ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);
    webXrChooseButton=control(L"BUTTON",L"Choose...",WS_TABSTOP,121);
    webXrOpenButton=control(L"BUTTON",L"Open folder",WS_TABSTOP,122);
    webXrAppWindowButton=control(L"BUTTON",L"PC Window Server...",WS_TABSTOP,124);
    webXrBrowserButton=control(L"BUTTON",L"PC Browser Server...",WS_TABSTOP,123);
    webXrCertificateButton=control(L"BUTTON",L"Certificate folder",WS_TABSTOP,119);
    webOutputBox=control(L"BUTTON",codingLabel,BS_AUTOCHECKBOX|WS_TABSTOP,126);
    displayCodeBox=control(L"BUTTON",displayCodeLabel,BS_AUTOCHECKBOX|WS_TABSTOP,IDC_DISPLAY_CODE);
    lPath=control(L"STATIC",L"Model file",0);pathBox=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);historyBtn=control(L"BUTTON",L"History",WS_TABSTOP,IDC_MODEL_HISTORY);browseBtn=control(L"BUTTON",L"Browse...",WS_TABSTOP,101);ggufDownloadBtn=control(L"BUTTON",L"Download GGUF...",WS_TABSTOP,116);loadBtn=control(L"BUTTON",L"Load",WS_TABSTOP,102);lDevice=control(L"STATIC",L"Device",0);deviceBox=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);lContext=control(L"STATIC",L"Max prompt",0);contextBox=control(L"EDIT",std::to_wstring(defaultMaxPrompt).c_str(),ES_NUMBER|WS_TABSTOP,0,WS_EX_CLIENTEDGE);lReserve=control(L"STATIC",L"Min response",0);reserveBox=control(L"EDIT",std::to_wstring(defaultMinResponse).c_str(),ES_NUMBER|WS_TABSTOP,0,WS_EX_CLIENTEDGE);lTokens=control(L"STATIC",L"Max output",0);tokensBox=control(L"EDIT",std::to_wstring(defaultMaxOutput).c_str(),ES_NUMBER|WS_TABSTOP,0,WS_EX_CLIENTEDGE);saveBtn=control(L"BUTTON",L"Save",WS_TABSTOP,103);lSystem=control(L"STATIC",L"System prompt",0);systemBox=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE); outputBox=control(L"EDIT",L"",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);inputBox=control(L"EDIT",L"",ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL|WS_TABSTOP,0,WS_EX_CLIENTEDGE);SendMessageW(outputBox,EM_SETLIMITTEXT,0x7ffffffe,0);SendMessageW(inputBox,EM_SETLIMITTEXT,1000000,0);attachBtn=control(L"BUTTON",L"Attach files...",WS_TABSTOP,IDC_ATTACH_FILES);
    attachedFilesBox=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,IDC_ATTACHED_FILES);
    removeAttachmentBtn=control(L"BUTTON",L"Remove",WS_TABSTOP,IDC_REMOVE_ATTACHMENT);
    sendBtn=control(L"BUTTON",L"Send",WS_TABSTOP,104);stopBtn=control(L"BUTTON",L"Stop",WS_TABSTOP,105);clearBtn=control(L"BUTTON",L"New chat",WS_TABSTOP,106);resetBtn=control(L"BUTTON",L"Reset settings",WS_TABSTOP,107);singleBox=control(L"BUTTON",L"Single line",BS_AUTOCHECKBOX|WS_TABSTOP,108);statusBox=control(L"STATIC",L"Select a model file to load",SS_LEFT);fontLabel=control(L"STATIC",L"Font size: 16 pt",SS_LEFT);fontSlider=control(TRACKBAR_CLASSW,L"",TBS_AUTOTICKS|WS_TABSTOP,109);SendMessageW(fontSlider,TBM_SETRANGE,TRUE,MAKELPARAM(10,36));SendMessageW(fontSlider,TBM_SETTICFREQ,2,0);try{PWSTR p=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&p)))throw std::runtime_error("Cannot locate LocalAppData");fs::path d(p);CoTaskMemFree(p);auto legacy=d/L"OVChat"/L"settings.ini";d/=L"ChatR800ZZ";fs::create_directories(d);const auto settingsPath=d/L"settings.ini";ensureUnicodeIni(settingsPath,legacy);ini=settingsPath;}catch(const std::exception& e){report(wide(e.what()));} enumerateDevices(); if(!ini.empty())restore();else {put(pathBox,defaultModel());applyChatFont(16);populateDevices(L"");}restoreApiSettings();showAttachments();worker=std::thread(runWorker);
    SetTimer(wnd,1,50,nullptr);refresh();}
static void closeWindow(){if(!closing){try{save(readUI());saveApiSettings();saveWebXrSettings();}catch(const std::exception& e){report(wide(e.what()));}closing=true;stopRequested=true;stopServers();refresh();}if(busy||anyServerRunning()){put(statusBox,L"Waiting for current inference operation to finish...");return;} {std::lock_guard<std::mutex> lock(mx);pending.kind=Job::Quit;queued=true;}cv.notify_one();if(worker.joinable())worker.join();DestroyWindow(wnd);}
static LRESULT drawLoadButton(const NMCUSTOMDRAW& draw) {
    if (draw.dwDrawStage != CDDS_PREPAINT || (draw.uItemState & CDIS_DISABLED))
        return CDRF_DODEFAULT;

    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) ||
        (contrast.dwFlags & HCF_HIGHCONTRASTON))
        return CDRF_DODEFAULT;

    COLORREF background = RGB(21, 83, 172);
    if (draw.uItemState & CDIS_SELECTED) background = RGB(16, 57, 121);
    else if (draw.uItemState & CDIS_HOT) background = RGB(27, 98, 197);

    const int saved = SaveDC(draw.hdc);
    if (!saved) return CDRF_DODEFAULT;

    HBRUSH brush = CreateSolidBrush(background);
    if (!brush) {
        RestoreDC(draw.hdc, saved);
        return CDRF_DODEFAULT;
    }
    FillRect(draw.hdc, &draw.rc, brush);
    DeleteObject(brush);

    SetBkMode(draw.hdc, TRANSPARENT);
    SetTextColor(draw.hdc, RGB(255, 255, 255));
    SelectObject(draw.hdc, font);
    RECT bounds = draw.rc;
    wchar_t label[32]{};
    GetWindowTextW(draw.hdr.hwndFrom, label, static_cast<int>(sizeof(label) / sizeof(label[0])));
    DrawTextW(draw.hdc, label, -1, &bounds, DT_SINGLELINE | DT_CENTER | DT_VCENTER);

    if ((draw.uItemState & CDIS_FOCUS) &&
        !(SendMessageW(draw.hdr.hwndFrom, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        InflateRect(&bounds, -3, -3);
        DrawFocusRect(draw.hdc, &bounds);
    }
    RestoreDC(draw.hdc, saved);
    return CDRF_SKIPDEFAULT;
}

static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){try{switch(msg){case WM_CREATE:wnd=h;loadedChatBrush=CreateSolidBrush(loadedChatBackground);createUI();return 0;case WM_GETMINMAXINFO:{auto p=(MINMAXINFO*)lp;p->ptMinTrackSize={870,580};return 0;}case WM_SIZE:
    if(outputBox&&wp!=SIZE_MINIMIZED)layout(LOWORD(lp),HIWORD(lp));
    return 0;
case WM_CTLCOLORSTATIC:
    if(loaded&&loadedChatBrush&&reinterpret_cast<HWND>(lp)==outputBox){
        const auto dc=reinterpret_cast<HDC>(wp);
        SetBkColor(dc,loadedChatBackground);
        SetTextColor(dc,RGB(20,34,48));
        return reinterpret_cast<LRESULT>(loadedChatBrush);
    }
    break;
case WM_PAINT:{
    PAINTSTRUCT paint{};
    HDC dc=BeginPaint(h,&paint);
    const LONG center=(inputDivider.left+inputDivider.right)/2;
    const LONG middle=(inputDivider.top+inputDivider.bottom)/2;
    const RECT grip{center-18,middle-1,center+18,middle+1};
    FillRect(dc,&grip,GetSysColorBrush(COLOR_3DSHADOW));
    EndPaint(h,&paint);
    return 0;
}
case WM_SETCURSOR: {
    if(LOWORD(lp)!=HTCLIENT)break;
    POINT point{};
    if(draggingInputDivider || (GetCursorPos(&point)&&ScreenToClient(h,&point)&&PtInRect(&inputDivider,point))){
        SetCursor(LoadCursorW(nullptr,IDC_SIZENS));
        return TRUE;
    }
    break;
}
case WM_LBUTTONDOWN: {
    const POINT point{static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
    RECT rect{};
    if(!PtInRect(&inputDivider,point)||!GetWindowRect(inputBox,&rect))break;
    inputDragStartY=point.y;
    inputDragStartHeight=rect.bottom-rect.top;
    draggingInputDivider=true;
    SetCapture(h);
    return 0;
}
case WM_MOUSEMOVE:
    if(draggingInputDivider){
        RECT rect{};
        if(GetClientRect(h,&rect)){
            const int y=static_cast<short>(HIWORD(lp));
            requestedInputHeight=inputDragStartHeight+inputDragStartY-y;
            layout(rect.right,rect.bottom);
        }
        return 0;
    }
    break;
case WM_LBUTTONUP:
case WM_CANCELMODE:
    if(draggingInputDivider){
        draggingInputDivider=false;
        ReleaseCapture();
        return 0;
    }
    break;
case WM_CAPTURECHANGED:
    draggingInputDivider=false;
    break;
case WM_HSCROLL:if((HWND)lp==fontSlider){applyChatFont((int)SendMessageW(fontSlider,TBM_GETPOS,0,0));return 0;}break;case WM_NOTIFY:{auto n=reinterpret_cast<const NMHDR*>(lp);
    if(n && n->hwndFrom == loadBtn && n->code == NM_CUSTOMDRAW)
        return drawLoadButton(*reinterpret_cast<const NMCUSTOMDRAW*>(lp));
    if(n&&(n->code==NM_CLICK||n->code==NM_RETURN)){if(n->hwndFrom==websiteLink){openLink(L"https://vr180g.com");return 0;}if(n->hwndFrom==channelLink){openLink(L"https://www.youtube.com/@R800ZZ");return 0;}
        if(n->hwndFrom==chatVrmLink){openLink(chatVrmUrl(GetUserDefaultUILanguage()).c_str());return 0;}
    }break;}case WM_COMMAND:if(contextBox&&(HWND)lp==contextBox&&(HIWORD(wp)==EN_CHANGE||HIWORD(wp)==EN_KILLFOCUS)){updateMaxPrompt(HIWORD(wp)==EN_KILLFOCUS);return 0;}if(HIWORD(wp)==EN_CHANGE&&pathBox&&(HWND)lp==pathBox&&deviceBox){auto previous=selectedDevice();populateDevices(previous);return 0;}if(webXrUrlBox&&((HIWORD(wp)==EN_CHANGE&&((HWND)lp==apiPortBox||(HWND)lp==webXrPortBox))||(HIWORD(wp)==CBN_SELCHANGE&&(HWND)lp==webXrIpBox))){updateServerUrls();return 0;}if(HIWORD(wp)!=BN_CLICKED)break;switch(LOWORD(wp)){case 101:if(!busy)browse();break;case 116:if(!busy)downloadGguf();break;case IDC_MODEL_HISTORY:if(!busy&&!closing)showModelHistory();break;case 102:loadSelectedModel();break;case 103:if(!busy){save(readUI());saveApiSettings();saveWebXrSettings();put(statusBox,L"Settings saved");}break;case 104:sendChat();break;
case IDC_ATTACH_FILES:if(!busy&&!closing)attachFiles();break;
case IDC_REMOVE_ATTACHMENT:if(!busy&&!closing)removeAttachment();break;
case 126:refresh();break;case 105:if(busy&&generating){stopRequested=true;updateJobStatus();}break;case 106:if(!busy){put(outputBox,L"");attachments.clear();chatHasAttachments=false;showAttachments();submit({Job::Clear,{},{}});}break;
// 20261128 - Reset persisted settings; require explicit Load before further generation.
case 107:if(!busy){Settings defaults;defaults.path=defaultModel();put(pathBox,defaults.path);populateDevices(L"");defaults.device=selectedDevice();save(defaults);applyChatFont(defaults.fontPoints);put(contextBox,std::to_wstring(defaults.context));put(reserveBox,std::to_wstring(defaults.reserve));put(tokensBox,std::to_wstring(defaults.tokens));put(systemBox,L"");SendMessageW(singleBox,BM_SETCHECK,BST_UNCHECKED,0);SendMessageW(thinkingBox,BM_SETCHECK,BST_UNCHECKED,0);apiThinking=false;apiMaxOutput=defaults.tokens;stopServers();put(apiPortBox,L"8080");put(webXrPortBox,L"8443");selectWebXrIp(L"");put(webXrFolderBox,defaultWebXrFolder().c_str());put(apiKeyBox,newApiKey());SendMessageW(skipApiChecksBox,BM_SETCHECK,BST_CHECKED,0);updateServerUrls();saveApiSettings();saveWebXrSettings();loaded=false;imageInput=false;chatHasAttachments=false;attachments.clear();showAttachments();put(statusBox,L"Resetting settings...");submit({Job::Reset,{},{}});}break;
case 114:toggleServer(false);break;
case 115:{
    const bool skip=skipsApiChecks();
    if(apiServer.running()){
        try{apiServer.setSkipApiChecks(skip);}
        catch(...){SendMessageW(skipApiChecksBox,BM_SETCHECK,BST_CHECKED,0);refreshApi();throw;}
        appendLog(skip?L"[API] API key and model ID checks disabled":L"[API] API key and model ID checks enabled");
    }
    refreshApi();
    break;
}
case 120:toggleServer(true);break;
case 121:if(!webXrServer.running())chooseWebXrFolder();break;
case 122:openLink(webXrFolder().c_str());break;
case 123:
    if(webXrServer.running()&&!webXrStopping&&!closing)
        browser_preview::open(wnd,text(webXrUrlBox),ini.parent_path()/L"browser-preview");
    break;
case 124:
    if(webXrServer.running()&&!webXrStopping&&!closing)
        browser_preview::openAppWindow(wnd,text(webXrUrlBox));
    break;
case 119:openLink(httpsCertificatePath().parent_path().c_str());break;
case 108:case 113:if(!busy){save(readUI());}break;case 110:{RECT r{};if(!GetClientRect(wnd,&r))throw std::runtime_error("Cannot obtain window size");layout(r.right,r.bottom);break;}}return 0;case WM_TIMER:{pollServer(apiServer,apiBox,apiStopping,false);pollServer(webXrServer,webXrBox,webXrStopping,true);Result r;{std::lock_guard<std::mutex> lock(mx);r=std::move(updates);updates={};}if(!r.text.empty())append(wide(r.text));
if(jobProgress&&r.lastOutput)jobProgress->lastOutput=r.lastOutput;
if(r.done){jobProgress.reset();busy=false;generating=false;loaded=r.loaded;updateMaxPrompt();if(r.failed){
    if(activeJob==Job::Ask)appendLog(L"[Generation failed]");
    report(wide(r.status));
}else {put(statusBox,wide(r.status));if(activeJob==Job::Ask&&!attachments.empty()){
    chatHasAttachments=true;
    if(!stopRequested.load()){
        if(text(inputBox)==submittedAttachmentPrompt)put(inputBox,L"");
        attachments.clear();
        showAttachments();
    }
}if(activeJob==Job::Load&&r.loaded){
    imageInput=r.imageInput;
    thinkingControl=r.thinkingControl;
    appendLog(L"["+wide(r.status)+L"]");
    try{rememberModel(active.path);}
    catch(const std::exception& e){appendLog(L"[Model history: "+wide(e.what())+L"]");}
}if(!closing&&!stopRequested.load()&&!r.webActions.empty()){
    busy=true;
    if(!chatHasAttachments || MessageBoxW(wnd,
        L"The reply requests changes to the WebXR folder or opening an HTML page. Apply these actions?",
        L"Coding actions from an attachment conversation",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES)
        applyWebActions(replyWebRoot,r.webActions,wide(r.status));
    busy=false;
}
}refresh();}
updateJobStatus();
if(closing&&!busy&&!anyServerRunning())closeWindow();return 0;}case WM_CLOSE:closeWindow();return 0;case WM_DESTROY:KillTimer(h,1);if(loadedChatBrush){DeleteObject(loadedChatBrush);loadedChatBrush=nullptr;}if(chatFont){DeleteObject(chatFont);chatFont=nullptr;}PostQuitMessage(0);return 0;}}catch(const std::exception& e){if(outputBox)report(wide(e.what()));if(msg==WM_CREATE)return -1;return 0;}return DefWindowProcW(h,msg,wp,lp);}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR,int show){
    struct Apartment {
        HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        ~Apartment(){if(SUCCEEDED(initialized))CoUninitialize();}
    } apartment;

    INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_BAR_CLASSES|ICC_LINK_CLASS};
    if(!InitCommonControlsEx(&ic))return 4;

    WNDCLASSEXW c{};
    c.cbSize=sizeof(c);
    c.lpfnWndProc=proc;
    c.hInstance=inst;
    c.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    c.hIcon=static_cast<HICON>(LoadImageW(inst,MAKEINTRESOURCEW(IDI_CHATR800ZZ),IMAGE_ICON,
        GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_SHARED));
    c.hIconSm=static_cast<HICON>(LoadImageW(inst,MAKEINTRESOURCEW(IDI_CHATR800ZZ),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    c.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    c.lpszClassName=L"ChatR800ZZWindow";
    if(!RegisterClassExW(&c))return 1;

    const std::wstring title=std::wstring(L"ChatR800ZZ v")+version;
    auto h=CreateWindowW(c.lpszClassName,title.c_str(),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,1000,738,nullptr,nullptr,inst,nullptr);
    if(!h)return 2;
    ShowWindow(h,show);
    UpdateWindow(h);
    MSG m;
    int r;
    while((r=GetMessageW(&m,nullptr,0,0))>0){
// 20261128 - Enter sends only in Single line mode; preserve IME conversion and multiline input.
if(m.hwnd==contextBox&&m.message==WM_KEYDOWN&&m.wParam==VK_RETURN){updateMaxPrompt(true);continue;}
if(m.hwnd==inputBox&&m.message==WM_KEYDOWN&&m.wParam==VK_RETURN&&SendMessageW(singleBox,BM_GETCHECK,0,0)==BST_CHECKED){
    HIMC im=ImmGetContext(inputBox); bool composing=false;
    if(im){composing=ImmGetCompositionStringW(im,GCS_COMPSTR,nullptr,0)>0;ImmReleaseContext(inputBox,im);}
    if(!composing){if(!(m.lParam&(1LL<<30))&&IsWindowEnabled(sendBtn))SendMessageW(wnd,WM_COMMAND,MAKEWPARAM(104,BN_CLICKED),(LPARAM)sendBtn);continue;}
}TranslateMessage(&m);DispatchMessageW(&m);}return r<0?3:(int)m.wParam;}
