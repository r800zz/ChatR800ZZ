// 20261129 - Isolate backend initialization in one resident child per loaded model.
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include <objbase.h>
#include <nlohmann/json.hpp>
#include "llama_backend.hpp"
#include "api_prompt.hpp"
#include <algorithm>
#include <chrono>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <map>
#include <cwchar>
#include <regex>
using json = nlohmann::json;
namespace fs=std::filesystem;
namespace {
struct Handle {
    HANDLE h=nullptr;
    ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    Handle()=default; Handle(const Handle&)=delete; Handle& operator=(const Handle&)=delete;
};
class ModelLoadPriority {
public:
    explicit ModelLoadPriority(HANDLE process) : process_(process) {
        const DWORD priority = GetPriorityClass(process_);
        if (priority && priority != IDLE_PRIORITY_CLASS && priority != BELOW_NORMAL_PRIORITY_CLASS &&
            SetPriorityClass(process_, BELOW_NORMAL_PRIORITY_CLASS)) {
            originalCpu_ = priority;
        }

        MEMORY_PRIORITY_INFORMATION original{};
        MEMORY_PRIORITY_INFORMATION lowered{MEMORY_PRIORITY_BELOW_NORMAL};
        if (GetProcessInformation(process_, ProcessMemoryPriority, &original, sizeof(original)) &&
            original.MemoryPriority > lowered.MemoryPriority &&
            SetProcessInformation(process_, ProcessMemoryPriority, &lowered, sizeof(lowered))) {
            originalMemory_ = original.MemoryPriority;
        }

        // Win32 doesn't expose child process I/O priority. Use the NT API when available.
        constexpr auto classId = processIoPriority;
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        const auto query = ntdll ? reinterpret_cast<QueryProcess>(
            GetProcAddress(ntdll, "NtQueryInformationProcess")) : nullptr;
        setIo_ = ntdll ? reinterpret_cast<SetProcess>(
            GetProcAddress(ntdll, "NtSetInformationProcess")) : nullptr;
        ULONG originalIo = 0;
        ULONG loweredIo = 1; // IoPriorityLow
        if (query && setIo_ &&
            query(process_, classId, &originalIo, sizeof(originalIo), nullptr) >= 0 &&
            originalIo > loweredIo &&
            setIo_(process_, classId, &loweredIo, sizeof(loweredIo)) >= 0) {
            originalIo_ = originalIo;
        }
    }

    void restore() const {
        if (originalIo_) {
            ULONG original = originalIo_;
            setIo_(process_, processIoPriority, &original, sizeof(original));
        }
        if (originalMemory_) {
            MEMORY_PRIORITY_INFORMATION original{originalMemory_};
            SetProcessInformation(process_, ProcessMemoryPriority, &original, sizeof(original));
        }
        if (originalCpu_) SetPriorityClass(process_, originalCpu_);
    }

private:
    using QueryProcess = LONG (NTAPI *)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    using SetProcess = LONG (NTAPI *)(HANDLE, ULONG, PVOID, ULONG);
    static constexpr ULONG processIoPriority = 33; // PROCESSINFOCLASS::ProcessIoPriority

    HANDLE process_;
    DWORD originalCpu_ = 0;
    ULONG originalMemory_ = 0;
    ULONG originalIo_ = 0;
    SetProcess setIo_ = nullptr;
};

struct Http {
    HINTERNET h=nullptr;
    explicit Http(HINTERNET v):h(v){}
    ~Http(){if(h)WinHttpCloseHandle(h);}
    Http(const Http&)=delete; Http& operator=(const Http&)=delete;
};
std::runtime_error winerr(const char* what){return std::runtime_error(std::string(what)+": Windows error "+std::to_string(GetLastError()));}
std::string u8(const std::wstring& w){if(w.empty())return {};int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr);if(!n)throw winerr("UTF-8 conversion");std::string s(n,'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),(int)w.size(),s.data(),n,nullptr,nullptr))throw winerr("UTF-8 conversion");return s;}
fs::path exeDir(){std::wstring b(32768,L'\0');DWORD n=GetModuleFileNameW(nullptr,b.data(),(DWORD)b.size());if(!n||n>=b.size())throw winerr("GetModuleFileNameW");b.resize(n);return fs::path(b).parent_path();}
std::wstring quote(const std::wstring& s){std::wstring r=L"\"";size_t slash=0;for(wchar_t c:s){if(c==L'\\'){++slash;continue;}if(c==L'\"'){r.append(slash*2+1,L'\\');r+=c;}else{r.append(slash,L'\\');r+=c;}slash=0;}r.append(slash*2,L'\\');return r+L"\"";}
std::wstring uniqueId(){GUID g{};if(FAILED(CoCreateGuid(&g)))throw std::runtime_error("Cannot create private server identifier");wchar_t b[40]{};if(!StringFromGUID2(g,b,40))throw std::runtime_error("Cannot format server identifier");std::wstring id(b);id.erase(std::remove_if(id.begin(),id.end(),[](wchar_t c){return c==L'{'||c==L'}'||c==L'-';}),id.end());return id;}
unsigned short freePort(){WSADATA data{};int e=WSAStartup(MAKEWORD(2,2),&data);if(e)throw std::runtime_error("WSAStartup: "+std::to_string(e));SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(s==INVALID_SOCKET){e=WSAGetLastError();WSACleanup();throw std::runtime_error("socket: "+std::to_string(e));}sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);int n=sizeof(a);bool ok=bind(s,(sockaddr*)&a,sizeof(a))==0&&getsockname(s,(sockaddr*)&a,&n)==0;e=WSAGetLastError();closesocket(s);WSACleanup();if(!ok)throw std::runtime_error("Loopback port allocation: "+std::to_string(e));return ntohs(a.sin_port);}
struct CaseLess {bool operator()(const std::wstring& a,const std::wstring& b)const{return _wcsicmp(a.c_str(),b.c_str())<0;}};
// 20261129 - Each GPU backend has an isolated runtime directory.
std::wstring gpuFamily(const std::wstring& device){
    if(device.rfind(L"CUDA",0)==0)return L"cuda";
    if(device.rfind(L"Vulkan",0)==0)return L"vulkan";
    return {};
}
fs::path serverPath(const std::wstring& device){
    auto dir=exeDir()/L"llama";
    const auto family=gpuFamily(device);
    if(device==L"CPU")dir/=L"cpu";
    else if(!family.empty())dir/=family;
    return dir/L"llama-server.exe";
}
std::vector<wchar_t> childEnvironment(const std::wstring& device,const fs::path& dir){
    std::map<std::wstring,std::wstring,CaseLess> env;
    auto p=GetEnvironmentStringsW();if(!p)throw winerr("GetEnvironmentStringsW");
    for(auto q=p;*q;q+=wcslen(q)+1){std::wstring item(q);auto at=item.find(L'=',item[0]==L'='?1:0);if(at==std::wstring::npos)continue;auto key=item.substr(0,at);if(_wcsnicmp(key.c_str(),L"LLAMA_",6)==0||_wcsnicmp(key.c_str(),L"GGML_OPENVINO_",14)==0)continue;env[key]=item.substr(at+1);}
    FreeEnvironmentStringsW(p);
    if(device!=L"CPU"&&gpuFamily(device).empty()){env[L"GGML_OPENVINO_DEVICE"]=device;env[L"GGML_OPENVINO_STATEFUL_EXECUTION"]=L"0";}
    // 20261129 - Use the verified plugin compiler for NPU inference.
    if (device == L"NPU") {
        env[L"GGML_OPENVINO_NPU_CONFIG"] = L"NPU_COMPILER_TYPE=PLUGIN";
        // 20261129 - Reduce NPU prefill memory pressure.
        env[L"GGML_OPENVINO_PREFILL_CHUNK_SIZE"] = L"64";
        // 20261129 - Reduce NPU host memory during model compilation.
        env[L"GGML_OPENVINO_MEMORY_OPTIMIZE"] = L"1";
        env[L"GGML_OPENVINO_REDUCE_COMPILE_MEM"] = L"1";
    }
    // Prefer the deployed runtime, not an SDK installed on the developer PC.
    env[L"PATH"]=dir.wstring()+L";"+(gpuFamily(device).empty()?dir.parent_path().wstring()+L";":L"")+env[L"SystemRoot"]+L"\\System32;"+env[L"SystemRoot"];
    std::vector<wchar_t> out;for(const auto& kv:env){auto line=kv.first+L"="+kv.second;out.insert(out.end(),line.begin(),line.end());out.push_back(0);}out.push_back(0);return out;
}
class ChildOutput {
public:
    ChildOutput() = default;
    ~ChildOutput() { finish(); }

    void start(const SECURITY_ATTRIBUTES& attributes, bool watchNpuStartup = false,
               const fs::path& filePath = {}) {
        watchNpuStartup_ = watchNpuStartup;
        tail_.reserve(tailLimit + 4096);
        auto pipeAttributes = attributes;
        if (!CreatePipe(&reader_.h, &writer_.h, &pipeAttributes, 0))
            throw winerr("Create llama output pipe");
        if (!SetHandleInformation(reader_.h, HANDLE_FLAG_INHERIT, 0))
            throw winerr("Protect llama output pipe");
        if (!filePath.empty()) {
            file_.h = CreateFileW(filePath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file_.h == INVALID_HANDLE_VALUE) throw winerr("Create llama diagnostic log");
        }
        thread_ = std::thread([this] { read(); });
    }

    HANDLE childHandle() const { return writer_.h; }

    void closeParentWriter() {
        if (!writer_.h) return;
        CloseHandle(writer_.h);
        writer_.h = nullptr;
    }

    void finish() {
        closeParentWriter();
        if (thread_.joinable()) thread_.join();
    }

    std::string tail(size_t limit = tailLimit) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return tail_.substr(tail_.size() - std::min(tail_.size(), limit));
    }

    bool npuStartupFailed() const { return npuStartupFailed_.load(); }

private:
    void read() {
        char buffer[4096];
        DWORD received = 0;
        while (ReadFile(reader_.h, buffer, sizeof(buffer), &received, nullptr) && received) {
            if (file_.h) {
                DWORD written = 0;
                if (!WriteFile(file_.h, buffer, received, &written, nullptr) || written != received) {
                    CloseHandle(file_.h);
                    file_.h = nullptr;
                }
            }
            std::lock_guard<std::mutex> lock(mutex_);
            // Include enough overlap to detect error messages split between pipe reads.
            const auto searchFrom = tail_.size() - std::min<size_t>(tail_.size(), 80);
            tail_.append(buffer, received);
            if (watchNpuStartup_ && !npuStartupFailed_) {
                npuStartupFailed_ =
                    tail_.find("ZE_RESULT_ERROR_DEVICE_LOST", searchFrom) != std::string::npos ||
                    tail_.find("ggml_backend_sched_graph_compute_async failed", searchFrom) != std::string::npos ||
                    tail_.find("llama_process() failed", searchFrom) != std::string::npos;
            }
            if (tail_.size() > tailLimit) tail_.erase(0, tail_.size() - tailLimit);
        }
    }

    static constexpr size_t tailLimit = 64 * 1024;
    Handle reader_, writer_, file_;
    std::thread thread_;
    mutable std::mutex mutex_;
    std::string tail_;
    std::atomic<bool> npuStartupFailed_{false};
    bool watchNpuStartup_ = false;
};
bool hasText(const std::string& s){return s.find_first_not_of(" \t\r\n\v\f")!=std::string::npos;}
struct ComputeError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
bool isComputeError(const json& reply){
    const auto error=reply.find("error");
    return error!=reply.end()&&error->is_object()&&
           error->contains("code")&&(*error)["code"]==500&&
           error->contains("message")&&(*error)["message"]=="Compute error.";
}
}
// 20261129 - Query actual llama.cpp device IDs in a short-lived discovery process.
LlamaBackend::DeviceList LlamaBackend::gpuDevices(const std::wstring& backend){
    if(backend!=L"CUDA"&&backend!=L"Vulkan")throw std::invalid_argument("Invalid GPU backend");
    auto exe=serverPath(backend);if(!fs::is_regular_file(exe))return {};
    ChildOutput output;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle in, process, thread;
    in.h=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(in.h==INVALID_HANDLE_VALUE)throw winerr("Open NUL");
    output.start(sa);
    auto cmd=quote(exe.wstring())+L" --list-devices";auto env=childEnvironment(backend,exe.parent_path());
    STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=in.h;si.hStdOutput=si.hStdError=output.childHandle();PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT,env.data(),exe.parent_path().c_str(),&si,&pi))throw winerr("Start GPU discovery");
    process.h=pi.hProcess;thread.h=pi.hThread;
    output.closeParentWriter();
    const auto wait = WaitForSingleObject(process.h, 30000);
    if (wait != WAIT_OBJECT_0) {
        const auto error = wait == WAIT_TIMEOUT ? std::runtime_error("GPU discovery timed out: " + u8(backend))
                                               : winerr("Wait for GPU discovery");
        TerminateProcess(process.h, 1);
        WaitForSingleObject(process.h, INFINITE);
        throw error;
    }
    output.finish();
    DWORD code=0;if(!GetExitCodeProcess(process.h,&code))throw winerr("GPU discovery exit code");
    if(code!=0)throw std::runtime_error(u8(backend)+" discovery failed (exit="+std::to_string(code)+"): "+u8(exe.wstring())+"\n"+output.tail(6000));
    const auto discovery = output.tail();
    std::istringstream f(discovery);
    // 20261130 - Parse device IDs independently of the VRAM display format.
    std::regex pattern("^[ \\t]*("+u8(backend)+"[0-9]+):[ \\t]*(.+?)[ \\t\\r]*$");
    std::regex memorySuffix("[ \\t]+\\([0-9]+[ \\t]+(?:MiB|MB),[ \\t]*[0-9]+[ \\t]+(?:MiB|MB)[ \\t]+free\\)[ \\t]*$");
    std::string line;DeviceList result;bool listed=false;
    auto toWide=[](const std::string& s){int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,L'\0');if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;};
    while(std::getline(f,line)){
        if(line.find("Available devices:")!=std::string::npos){listed=true;continue;}
        std::smatch m;if(listed&&std::regex_match(line,m,pattern)){
            auto name=std::regex_replace(m[2].str(),memorySuffix,"");
            result.emplace_back(toWide(m[1].str()),toWide(name));
        }
    }
    if(!listed)throw std::runtime_error("Unexpected GPU discovery output: "+output.tail(6000));
    if(result.empty()&&!backend.empty()){
        // A genuinely empty list is valid; report unparsed native IDs as an error.
        if(discovery.find(u8(backend)+"0:")!=std::string::npos)throw std::runtime_error("Cannot parse GPU discovery output: "+output.tail(6000));
    }
    return result;
}

namespace {
fs::path imageProjector(const fs::path& model) {
    const auto folder = model.parent_path();
    const auto stem = model.stem().wstring();
    const auto base = std::regex_replace(stem, std::wregex(L"-[0-9]{5}-of-[0-9]{5}$"), L"");
    for (const auto& name : {base + L".mmproj.gguf", L"mmproj-" + base + L".gguf"}) {
        const auto file = folder / name;
        if (fs::is_regular_file(file)) return file;
    }

    const auto startsWith = [&](const wchar_t* prefix) {
        return _wcsnicmp(base.c_str(), prefix, std::wcslen(prefix)) == 0;
    };
    std::vector<const wchar_t*> names;
    if (startsWith(L"Qwen3.8-27B-"))
        names = {L"mmproj-F16.gguf", L"mmproj-BF16.gguf"};
    else if (startsWith(L"Qwen3.6-35B-A3B-"))
        names = {L"mmproj-Qwen3.6-35B-A3B-Q8_0.gguf", L"mmproj-Qwen3.6-35B-A3B-BF16.gguf"};
    else if (startsWith(L"Qwen4-35B-A3B-"))
        names = {L"mmproj-Qwen4-35B-A3B-Q8_0.gguf"};
    for (const auto* name : names) {
        const auto file = folder / name;
        if (fs::is_regular_file(file)) return file;
    }
    return {};
}

json userMessage(const std::string& text, const std::vector<std::string>& images) {
    if (images.empty()) return {{"role", "user"}, {"content", text}};
    auto parts = json::array();
    for (const auto& image : images)
        parts.push_back({{"type", "image_url"}, {"image_url", {{"url", image}}}});
    parts.push_back({{"type", "text"}, {"text", text}});
    return {{"role", "user"}, {"content", std::move(parts)}};
}
}

struct LlamaBackend::Impl {
    // Closing the job also closes the server on abnormal parent exit.
    ChildOutput output;
    Handle process, job;
    fs::path log;
    std::wstring key, alias;
    unsigned short port=0;
    int context=0, capacity=0;
    bool npu=false;
    bool qwen4=false;
    bool vision=false;
    bool templateThinking=false;
    bool alive() const{return process.h&&WaitForSingleObject(process.h,0)==WAIT_TIMEOUT;}
    std::string failure(const std::string& message) const {
        DWORD code = 0;
        if (process.h) GetExitCodeProcess(process.h, &code);
        auto detail = message + " (server exit=" + std::to_string(code) + ")";
        if (!log.empty()) detail += "\nLog: " + u8(log.wstring());
        const auto tail = output.tail(6000);
        if (!tail.empty()) detail += "\n" + tail;
        return detail;
    }
    // One request uses a private WinHTTP connection; no proxy or remote endpoint.
    DWORD request(const wchar_t* route,const std::string* body,const std::function<bool(const char*,size_t)>& consume,int timeout=120000){
        Http session(WinHttpOpen(L"ChatR800ZZ",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));if(!session.h)throw winerr("WinHttpOpen");
        if(!WinHttpSetTimeouts(session.h,3000,3000,timeout,timeout))throw winerr("WinHttpSetTimeouts");
        Http connection(WinHttpConnect(session.h,L"127.0.0.1",port,0));if(!connection.h)throw winerr("WinHttpConnect");
        Http req(WinHttpOpenRequest(connection.h,body?L"POST":L"GET",route,nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,0));if(!req.h)throw winerr("WinHttpOpenRequest");
        DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;if(!WinHttpSetOption(req.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect)))throw winerr("Disable HTTP redirects");
        std::wstring headers=L"Authorization: Bearer "+key+L"\r\nContent-Type: application/json\r\n";
        if(body&&body->size()>MAXDWORD)throw std::runtime_error("Request too large");DWORD size=body?(DWORD)body->size():0;
        if(!WinHttpSendRequest(req.h,headers.c_str(),(DWORD)headers.size(),body?(void*)body->data():WINHTTP_NO_REQUEST_DATA,size,size,0)||!WinHttpReceiveResponse(req.h,nullptr))throw winerr("llama-server HTTP request");
        DWORD status=0,len=sizeof(status);if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&len,WINHTTP_NO_HEADER_INDEX))throw winerr("HTTP status");
        char buffer[8192];for(;;){DWORD n=0;if(!WinHttpReadData(req.h,buffer,sizeof(buffer),&n))throw winerr("llama-server HTTP read");if(!n||!consume(buffer,n))break;}return status;
    }
    json post(const wchar_t* route,const json& payload,int timeout=120000){std::string body=payload.dump(),out;auto status=request(route,&body,[&](const char* b,size_t n){out.append(b,n);return true;},timeout);if(status!=200)throw std::runtime_error("llama-server HTTP "+std::to_string(status)+": "+out);return json::parse(out);}

    json templateOptions(bool thinking) const {
        if (!templateThinking) return json::object();
        return {{"chat_template_kwargs", {{"enable_thinking", thinking}}}};
    }

    void detectThinkingToggle() {
        // Render one neutral message both ways to check what this backend actually supports.
        const auto render = [&](bool enabled) {
            return post(L"/apply-template", {
                {"messages", json::array({{{"role", "user"}, {"content", "Hello."}}})},
                {"add_generation_prompt", true},
                {"chat_template_kwargs", {{"enable_thinking", enabled}}}
            }, 2500).at("prompt").get<std::string>();
        };
        try {
            const auto withoutThinking = render(false);
            templateThinking = render(true) != withoutThinking && render(false) == withoutThinking;
        } catch (const std::exception&) {
            // Preserve the existing Qwen4 behavior if a backend cannot answer the probe.
            templateThinking = qwen4;
        }
    }
    void start(const fs::path& model,const std::wstring& device,int promptLimit,int reserve,const std::atomic<bool>& stop){
        npu=device==L"NPU";
        constexpr wchar_t qwen4Prefix[]=L"Qwen4-35B-A3B";
        qwen4=_wcsnicmp(model.filename().c_str(),qwen4Prefix,std::size(qwen4Prefix)-1)==0;
        context=promptLimit;capacity=promptLimit+reserve;auto exe=serverPath(device);if(!fs::is_regular_file(exe))throw std::runtime_error("Missing backend executable: "+u8(exe.wstring()));
        port = freePort();
        key = uniqueId();
        alias = L"ChatR800ZZ-" + uniqueId();
#ifdef CHATR800ZZ_WRITE_DIAGNOSTIC_LOGS
        wchar_t temp[32768]{};
        const auto count = GetTempPathW(static_cast<DWORD>(std::size(temp)), temp);
        if (!count || count >= std::size(temp)) throw winerr("GetTempPathW");
        log = fs::path(temp) / (L"ChatR800ZZ-llama-" + key + L".log");
#endif
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        Handle in;
        in.h = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (in.h == INVALID_HANDLE_VALUE) throw winerr("Open NUL");
        output.start(sa, npu, log);
        job.h=CreateJobObjectW(nullptr,nullptr);if(!job.h)throw winerr("CreateJobObjectW");JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;if(!SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))throw winerr("SetInformationJobObject");
        auto cmd=quote(exe.wstring())+L" -m "+quote(fs::absolute(model).wstring())+L" --host 127.0.0.1 --port "+std::to_wstring(port)+L" --api-key "+key+L" --alias "+alias+L" --ctx-size "+std::to_wstring(capacity)+L" --parallel 1 --no-context-shift --no-webui --no-warmup";
        const bool nativeGpu=!gpuFamily(device).empty();
        if(device==L"CPU"){
            cmd+=L" --device none --n-gpu-layers 0";
            if(qwen4)cmd+=L" --load-mode mmap";
        }
        else if(nativeGpu)cmd+=L" --n-gpu-layers auto";
        else cmd+=L" --n-gpu-layers all";
        // Qwen4 may also place weights on CPU when automatic GPU fitting is in use.
        if(qwen4&&(device==L"CPU"||nativeGpu))cmd+=L" --no-repack";
        if (!npu && (device == L"CPU" || nativeGpu)) {
            const auto projector = imageProjector(model);
            if (!projector.empty()) {
                cmd += L" --mmproj " + quote(fs::absolute(projector).wstring());
                if (device == L"CPU") cmd += L" --no-mmproj-offload";
                vision = true;
            }
        }
        // 20261129 - Limit NPU logical and physical batch sizes only.
        if (npu) cmd += L" --batch-size 64 --ubatch-size 64";
        // 20261129 - Explicitly select the discovered GPU, not every available GPU.
        if(nativeGpu)cmd+=L" --device "+quote(device);
        auto env=childEnvironment(device,exe.parent_path());STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=in.h;si.hStdOutput=si.hStdError=output.childHandle();PROCESS_INFORMATION pi{};
        if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED|CREATE_UNICODE_ENVIRONMENT,env.data(),exe.parent_path().c_str(),&si,&pi))throw winerr("Start llama-server");process.h=pi.hProcess;Handle thread;thread.h=pi.hThread;
        output.closeParentWriter();
        if(!AssignProcessToJobObject(job.h,process.h)){auto e=winerr("Assign llama-server to job");TerminateProcess(process.h,1);throw e;}
        const ModelLoadPriority loadPriority(process.h);
        if(ResumeThread(thread.h)==(DWORD)-1)throw winerr("Resume llama-server");
        // Check readiness, then an authenticated endpoint to rule out a port collision.
        while(!stop.load()){
            if(!alive())throw std::runtime_error(failure("llama-server failed to load"));
            if(npu && output.npuStartupFailed())
                throw std::runtime_error(failure("NPU initialization compute failed"));
            bool ready=false;try{auto consume=[](const char*,size_t){return true;};if(request(L"/health",nullptr,consume,1000)==200){std::string models;auto code=request(L"/v1/models",nullptr,[&](const char* b,size_t n){models.append(b,n);return true;},1000);if(code==200){auto list=json::parse(models).at("data");for(const auto& modelInfo:list)if(modelInfo.value("id",std::string{})==u8(alias)){ready=true;break;}}}}catch(const std::exception&){if(!alive())throw std::runtime_error(failure("llama-server exited during load"));}
            if(ready&&alive()){
                if(npu && output.npuStartupFailed())
                    throw std::runtime_error(failure("NPU initialization compute failed"));
                detectThinkingToggle();
                loadPriority.restore();
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }throw std::runtime_error("llama-server load cancelled");
    }
};
LlamaBackend::LlamaBackend(const fs::path& model,const std::wstring& device,int context,int reserve,const std::atomic<bool>& stop):p(std::make_unique<Impl>()){p->start(model,device,context,reserve,stop);}
LlamaBackend::~LlamaBackend()=default;
bool LlamaBackend::alive()const{return p->alive();}
bool LlamaBackend::supportsImages()const{return p->vision;}
bool LlamaBackend::supportsThinkingToggle()const{return p->templateThinking;}
LlamaBackend::Generation LlamaBackend::generate(const std::string& system, Turns& turns, const std::string& prompt,
                                   const std::vector<std::string>& images, int promptLimit, int tokens,
                                   bool thinking, const std::atomic<bool>& stop, const Publish& publish,
                                   const Publish& publishAnswer, const std::function<void()>& onOutput) {
    if(!alive())throw std::runtime_error(p->failure("llama-server is not running"));
    if (!images.empty() && !supportsImages()) throw std::runtime_error("This model was loaded without image input");
    promptLimit=std::min(promptLimit,p->context);
    auto messages = [&](size_t first) {
        auto result = json::array();
        if (!system.empty()) result.push_back({{"role", "system"}, {"content", system}});
        for (size_t i = first; i < turns.size(); ++i) {
            const auto& turn = turns[i];
            result.push_back(userMessage(turn.user, turn.images));
            result.push_back({{"role", "assistant"}, {"content", turn.assistant}});
        }
        result.push_back(userMessage(prompt, images));
        return result;
    };

    json m;
    int count = 0;
    size_t first = 0;
    const int available = p->capacity - tokens;
    if (available < 1) throw std::runtime_error("Max output exceeds available context. Increase Min response and reload or reduce Max output.");
    auto templateOptions=p->templateOptions(thinking);
    for (;;) {
        if (stop.load()) return {};
        m = messages(first);
        auto request = templateOptions;
        request["messages"] = m;
        const bool hasImages = !images.empty() ||
            std::any_of(turns.begin() + first, turns.end(), [](const Turn& turn) { return !turn.images.empty(); });
        if (hasImages) {
            count = p->post(L"/v1/chat/completions/input_tokens", request).at("input_tokens").get<int>();
        } else {
            const auto formatted = p->post(L"/apply-template", request).at("prompt").get<std::string>();
            count = static_cast<int>(p->post(L"/tokenize", {{"content", formatted},
                {"add_special", true}, {"parse_special", true}}).at("tokens").size());
        }
        if (count <= promptLimit && count < p->capacity) break;
        if (first == turns.size()) throw std::runtime_error(
            "Input (" + std::to_string(count) + " tokens) exceeds Max prompt even without old turns");
        ++first;
    }
    if(tokens>p->capacity-count)throw std::runtime_error("Max output exceeds available context. Increase Min response and reload or reduce Max output.");
    if (first != 0) {
        turns.erase(turns.begin(), turns.begin() + first);
        publish("\n[Context: " + std::to_string(first) + " oldest turn(s) removed from AI history]\n");
    }
    auto request=std::move(templateOptions);
    request.update(json{{"model",u8(p->alias)},{"messages",m},{"stream",true},{"max_tokens",tokens},
                        {"temperature",0.7},{"top_p",0.9},{"top_k",20},{"repeat_penalty",1.1},{"cache_prompt",true}});
    request["stream_options"] = {{"include_usage", true}};
    std::string body=request.dump();
    // 20261129 - Stream reasoning separately; keep only final answers in chat history.
    Generation generation;
    auto& answer = generation.text;
    std::string line,raw;bool done=false,visible=false,reasoningVisible=false;DWORD status=0;
    const auto event = [&](std::string s) {
        if (!s.empty() && s.back() == '\r') s.pop_back();
        if (s.rfind("data:", 0) != 0) return;
        s.erase(0, 5);
        if (!s.empty() && s.front() == ' ') s.erase(0, 1);
        if (s == "[DONE]") { done = true; return; }
        const auto data = json::parse(s);
        if (data.contains("error")) throw std::runtime_error(data.dump());
        const auto usage = data.find("usage");
        if (usage != data.end() && usage->is_object()) {
            const auto count = usage->find("completion_tokens");
            if (count != usage->end() && count->is_number_integer() && *count >= 0)
                generation.outputTokens = count->get<std::size_t>();
        }
        if (!data.contains("choices") || data["choices"].empty()) return;
        const auto& choice = data["choices"][0];
        if (choice.contains("finish_reason") && !choice["finish_reason"].is_null()) {
            done = true;
            generation.outputLimitReached = choice["finish_reason"] == "length";
        }
        if (!choice.contains("delta")) return;
        const auto& delta = choice["delta"];
        const auto text = [&](const char* key) -> std::string {
            const auto item = delta.find(key);
            return item != delta.end() && item->is_string() ? item->get<std::string>() : std::string{};
        };
        const auto reason = text("reasoning_content");
        const auto part = text("content");
        if (reason.empty() && part.empty()) return;
        onOutput();
        if (!reason.empty()) {
            if (!reasoningVisible) {
                publish("\n[Thinking]\n");
                reasoningVisible = true;
            }
            publish(reason);
        }
        if (part.empty()) return;
        answer += part;
        if (visible) publishAnswer(part);
        else if (hasText(answer)) {
            visible = true;
            if (reasoningVisible) publish("\n[Answer]\n");
            publishAnswer(answer);
        }
    };
    try{status=p->request(L"/v1/chat/completions",&body,[&](const char* b,size_t n){if(stop.load())return false;raw.append(b,n);if(raw.size()>16000)raw.erase(0,raw.size()-16000);line.append(b,n);size_t at;while((at=line.find('\n'))!=std::string::npos){event(line.substr(0,at));line.erase(0,at+1);}return !stop.load();});}catch(const std::exception& e){if(stop.load())return generation;throw std::runtime_error(p->failure(e.what()));}
    if (stop.load()) return generation;
    if (status != 200)
        throw std::runtime_error(p->failure("llama-server HTTP "+std::to_string(status)+": "+raw));
    if (!line.empty()) event(line);
    if (!done) throw std::runtime_error(p->failure("Incomplete llama-server response"));
    if (!hasText(answer)) {
        if (!reasoningVisible && !generation.outputLimitReached)
            throw std::runtime_error(p->failure("No visible response from llama-server"));
        publish("\n[No final answer generated]\n");
        answer.clear();
    }
    return generation;
}

// 20261129 - Serve independent API messages using the already loaded private server.
std::string LlamaBackend::apiChat(const std::string& requestJson, int promptLimit, bool thinking, const std::atomic<bool>& stop,
                                 const Publish& event, const Publish& log) {
    if(!alive())throw std::runtime_error(p->failure("llama-server is not running"));
    auto body=json::parse(requestJson);
    const auto templateOptions=p->templateOptions(thinking);
    body.update(templateOptions);
    const bool streaming=body.value("stream",false);
    const auto budget=static_cast<size_t>(std::min({promptLimit,p->context,p->capacity-1}));
    auto countTokens=[&](const json& messages){
        if(stop.load()) throw std::runtime_error("API request cancelled");
        auto request=templateOptions;
        request["messages"]=messages;
        auto formatted=p->post(L"/apply-template",request).at("prompt").get<std::string>();
        return p->post(L"/tokenize",{{"content",formatted},{"add_special",true},{"parse_special",true}}).at("tokens").size();
    };
    auto& messages=body.at("messages");
    const auto count=ovapi::fitChatPrompt(messages,budget,countTokens);
    const auto maxTokens=body.at("max_tokens").get<int>();
    body["model"]=u8(p->alias);
    body["cache_prompt"]=false;
    bool sentStreamEvent=false;
    auto complete=[&](size_t promptTokens)->std::string{
        if(stop.load()) throw std::runtime_error("API request cancelled");
        body["max_tokens"]=std::min(maxTokens,p->capacity-static_cast<int>(promptTokens));
        const auto encoded=body.dump();
        std::string line,raw;
        bool done=false;
        auto parseEvent=[&](std::string s){
            if(!s.empty()&&s.back()=='\r') s.pop_back();
            if(s.rfind("data:",0)!=0) return;
            s.erase(0,5);
            if(!s.empty()&&s.front()==' ') s.erase(0,1);
            if(s=="[DONE]"){done=true;return;}
            if(s.empty()) return;
            auto value=json::parse(s);
            if(isComputeError(value)) throw ComputeError(value.dump());
            if(value.contains("error")) throw std::runtime_error(value.dump());
            value["model"]="r800zz";
            sentStreamEvent=true;
            event(value.dump());
        };
        DWORD status=p->request(L"/v1/chat/completions",&encoded,[&](const char* b,size_t n){
            if(stop.load()) return false;
            if(!streaming){raw.append(b,n);return true;}
            if(raw.size()<16384) raw.append(b,std::min(n,16384-raw.size()));
            line.append(b,n);
            size_t at;
            while((at=line.find('\n'))!=std::string::npos){
                parseEvent(line.substr(0,at));
                line.erase(0,at+1);
            }
            return !stop.load();
        });
        if(stop.load()) throw std::runtime_error("API request cancelled");
        if(status!=200){
            auto failure=p->failure("llama-server HTTP "+std::to_string(status)+": "+raw);
            if(status==500&&isComputeError(json::parse(raw,nullptr,false))) throw ComputeError(failure);
            throw std::runtime_error(failure);
        }
        if(streaming){
            if(!line.empty()) parseEvent(line);
            if(!done) throw std::runtime_error(p->failure("Incomplete API stream"));
            return {};
        }
        auto value=json::parse(raw);
        if(isComputeError(value)) throw ComputeError(value.dump());
        if(value.contains("error")) throw std::runtime_error(value.dump());
        value["model"]="r800zz";
        return value.dump();
    };
    try{
        return complete(count);
    }catch(const ComputeError&){
        if(!p->npu||sentStreamEvent||stop.load()||!alive()) throw;
        auto shorter=ovapi::chatPromptSuffix(messages,messages.size()-1);
        if(shorter.size()==messages.size()) throw;
        const auto retryCount=countTokens(shorter);
        if(retryCount>=count) throw;
        messages=std::move(shorter);
        if(!stop.load())
            log("NPU Compute error. Retrying with fewer prompt tokens ("+
                std::to_string(count)+" -> "+std::to_string(retryCount)+").");
        try{
            return complete(retryCount);
        }catch(const std::exception& e){
            throw std::runtime_error(std::string("NPU retry without older chat history failed: ")+e.what());
        }
    }
}
