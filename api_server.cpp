// 20261129 - Bounded HTTP/1.1 requests and SSE on the local IPv4 network.
#define NOMINMAX
#include "api_server.hpp"
#include "api_tls.hpp"
#include "webxr_files.hpp"
#include <windows.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <map>
#include <sstream>
#include <chrono>
#include <cctype>
#include <utility>

namespace ovapi {
namespace {
constexpr size_t maxHeader = 32768, maxBody = 1024 * 1024;
struct Socket { SOCKET s; ~Socket(){ if(s != INVALID_SOCKET) closesocket(s); } };
std::string lower(std::string s) { for(char& c:s) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string trim(const std::string& s) { auto a=s.find_first_not_of(" \t"); if(a==std::string::npos)return {}; return s.substr(a,s.find_last_not_of(" \t")-a+1); }
std::runtime_error socketError(const char* operation) { return std::runtime_error(std::string(operation)+": WSA="+std::to_string(WSAGetLastError())); }
const char* reason(int code) {
    switch(code){case 200:return "OK";case 204:return "No Content";case 206:return "Partial Content";case 400:return "Bad Request";case 401:return "Unauthorized";case 403:return "Forbidden";case 404:return "Not Found";case 405:return "Method Not Allowed";case 408:return "Request Timeout";case 411:return "Length Required";case 413:return "Payload Too Large";case 415:return "Unsupported Media Type";case 416:return "Range Not Satisfiable";case 429:return "Too Many Requests";case 503:return "Service Unavailable";default:return "Internal Server Error";}
}
}
void Response::sendAll(const std::string& data){
    if(tls_){tls_->send(data);return;}
    size_t at=0; while(at<data.size()){int n=send(socket_,data.data()+at,static_cast<int>(std::min<size_t>(data.size()-at,65536)),0);if(n<=0)throw socketError("API send");at+=static_cast<size_t>(n);}
}
void Response::headers(int status,const std::string& type,const std::string& length, const std::string& extra){
    if(started_)throw std::runtime_error("API response already started"); started_=true;
    sendAll("HTTP/1.1 "+std::to_string(status)+" "+reason(status)+"\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, HEAD, POST, OPTIONS\r\nAccess-Control-Allow-Headers: *, Authorization, Content-Type, Range\r\nAccess-Control-Allow-Private-Network: true\r\n"+(status==401?"WWW-Authenticate: Bearer\r\n":"")+"Content-Type: "+type+"\r\n"+(length.empty()?"":"Content-Length: "+length+"\r\n")+extra+"\r\n");
}
void Response::json(int status,const Json& value){
    auto data=value.dump(-1,' ',false,Json::error_handler_t::replace);
    headers(status,"application/json; charset=utf-8",std::to_string(data.size()));
    if(!headOnly_)sendAll(data);
}
void Response::empty(){headers(204,"text/plain","0");}
void Response::fileHeaders(int status, const char* type, uint64_t length, const std::string& contentRange){
    headers(status,type,std::to_string(length),std::string("Accept-Ranges: bytes\r\n")+
            (contentRange.empty()?"":"Content-Range: "+contentRange+"\r\n"));
}
void Response::beginStream(){streaming_=true;headers(200,"text/event-stream; charset=utf-8","");}
void Response::event(const Json& value){if(!streaming_)throw std::runtime_error("API stream not started");sendAll("data: "+value.dump(-1,' ',false,Json::error_handler_t::replace)+"\n\n");}
void Response::endStream(){if(streaming_){sendAll("data: [DONE]\n\n");streaming_=false;}}
void Response::error(int status,const std::string& message){
    Json e={{"error",{{"message",message},{"type",status>=500?"server_error":"invalid_request_error"},{"param",nullptr},{"code",status==401?"invalid_api_key":status==503?"model_unavailable":status==404?"not_found":"request_failed"}}}};
    if(!started_)json(status,e);else if(streaming_){event(e);endStream();}
}
Server::~Server(){requestStop();if(thread_.joinable())thread_.join();}
void Server::requestStop(){stop_=true;std::lock_guard<std::mutex> lock(mutex_);if(client_!=INVALID_SOCKET)shutdown(client_,SD_BOTH);}
void Server::reap(){if(!running()&&thread_.joinable())thread_.join();}
std::string Server::takeError(){std::lock_guard<std::mutex> lock(mutex_);std::string e; e.swap(error_);return e;}
void Server::logRequest(std::string message){
    std::lock_guard<std::mutex> lock(mutex_);
    if(stop_) return;
    constexpr size_t maxPendingMessages=32;
    if(requestMessages_.size()==maxPendingMessages) requestMessages_.erase(requestMessages_.begin());
    requestMessages_.push_back(std::move(message));
}
std::vector<std::string> Server::takeRequestMessages(){
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> messages;
    messages.swap(requestMessages_);
    return messages;
}
void Server::start(unsigned short port,std::optional<std::string> key,Handler handler){
    startListener(port,std::move(key),std::move(handler),{},{});
}
void Server::startWebXr(unsigned short port,std::shared_ptr<TlsCredentials> tls,
                       const std::filesystem::path& webRoot){
    if(!tls||webRoot.empty())throw std::invalid_argument("WebXR requires HTTPS and a shared folder");
    startListener(port,{}, {},std::move(tls),webRoot);
}
void Server::startListener(unsigned short port,std::optional<std::string> key,Handler handler,
                           std::shared_ptr<TlsCredentials> tls,std::filesystem::path webRoot){
    if(running())throw std::runtime_error("API server is already running or stopping");reap();
    if(key&&(key->empty()||key->size()>256||std::any_of(key->begin(),key->end(),[](unsigned char c){return c<=32||c>=127;})))throw std::runtime_error("API key must contain 1-256 printable ASCII characters without spaces");
    WSADATA data{};int rc=WSAStartup(MAKEWORD(2,2),&data);if(rc)throw std::runtime_error("API WSAStartup: "+std::to_string(rc));
    Socket listener{socket(AF_INET,SOCK_STREAM,IPPROTO_TCP)};
    try{
        if(listener.s==INVALID_SOCKET)throw socketError("API socket");
        BOOL exclusive=TRUE;if(setsockopt(listener.s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive))==SOCKET_ERROR)throw socketError("API exclusive bind");
        sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=tls?tls->bindAddress():htonl(INADDR_ANY);address.sin_port=htons(port);
        if(bind(listener.s,reinterpret_cast<sockaddr*>(&address),sizeof(address))==SOCKET_ERROR)throw socketError("API bind IPv4");
        if(listen(listener.s,8)==SOCKET_ERROR)throw socketError("API listen");
        stop_=false;running_=true;
        auto s=listener.s;thread_=std::thread([this,s,port,key=std::move(key),handler=std::move(handler),tls=std::move(tls),webRoot=std::move(webRoot)]{
            run(s,port,key,handler,tls.get(),webRoot);
        });listener.s=INVALID_SOCKET;
    }catch(...){running_=false;if(listener.s!=INVALID_SOCKET){closesocket(listener.s);listener.s=INVALID_SOCKET;}WSACleanup();throw;}
}
void Server::run(SOCKET listener,unsigned short port,const std::optional<std::string>& key,
                 const Handler& handler,TlsCredentials* tls,const std::filesystem::path& webRoot){
    try{
        while(!stop_){fd_set f;FD_ZERO(&f);FD_SET(listener,&f);timeval wait{0,200000};int n=select(0,&f,nullptr,nullptr,&wait);if(n==SOCKET_ERROR)throw socketError("API select");if(n==0)continue;
            sockaddr_in peer{};int peerLen=sizeof(peer);Socket client{accept(listener,reinterpret_cast<sockaddr*>(&peer),&peerLen)};if(client.s==INVALID_SOCKET)throw socketError("API accept");
            // 20261130 - Reject public IPv4 peers; only loopback and private LAN are supported.
            const auto ip=ntohl(peer.sin_addr.s_addr);
            if(!((ip>>24)==127||(ip>>24)==10||(ip>>20)==0xac1||(ip>>16)==0xc0a8))continue;
            {std::lock_guard<std::mutex> lock(mutex_);if(stop_)break;client_=client.s;}
            try{
                DWORD timeout=10000;
                if(setsockopt(client.s,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout))==SOCKET_ERROR||
                   setsockopt(client.s,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout))==SOCKET_ERROR)
                    throw socketError("API socket timeout");
                if(tls){
                    TlsConnection connection(client.s);
                    if(connection.handshake(*tls)){
                        handle(client.s,port,key,handler,&connection,webRoot);
                        if(!stop_)connection.close();
                    }
                }else handle(client.s,port,key,handler,nullptr,webRoot);
            }catch(const std::exception& e){if(!stop_){std::lock_guard<std::mutex> lock(mutex_);error_=e.what();}}
            {std::lock_guard<std::mutex> lock(mutex_);client_=INVALID_SOCKET;}
            shutdown(client.s,SD_SEND);
        }
    }catch(const std::exception& e){std::lock_guard<std::mutex> lock(mutex_);error_=e.what();}
    {std::lock_guard<std::mutex> lock(mutex_);client_=INVALID_SOCKET;}
    closesocket(listener);WSACleanup();running_=false;
}
void Server::handle(SOCKET client,unsigned short port,const std::optional<std::string>& key,
                    const Handler& handler,TlsConnection* tls,const std::filesystem::path& webRoot){
    Response response(client,tls);
    auto reject = [&](int status, const char* message) {
        const auto result = response.started() ? std::string("stream failed") : "HTTP " + std::to_string(status);
        logRequest(result + ": " + message);
        response.error(status, message);
    };
    try{
        std::string raw;char buffer[8192];size_t split;
        auto receive=[&](){
            if(stop_)throw Error(503,"API server stopping");
            if(tls){
                if(!tls->receive(raw))throw Error(408,"Incomplete HTTPS request");
                return;
            }
            const int n=recv(client,buffer,sizeof(buffer),0);
            if(n<=0)throw Error(408,"Incomplete HTTP request");
            raw.append(buffer,static_cast<size_t>(n));
        };
        while((split=raw.find("\r\n\r\n"))==std::string::npos){if(raw.size()>maxHeader)throw Error(413,"HTTP header too large");receive();}
        if(split>maxHeader)throw Error(413,"HTTP header too large");
        std::istringstream input(raw.substr(0,split));std::string line,method,path,version,extra;
        std::getline(input,line);if(!line.empty()&&line.back()=='\r')line.pop_back();std::istringstream first(line);if(!(first>>method>>path>>version)||(first>>extra)||(version!="HTTP/1.1"&&version!="HTTP/1.0"))throw Error(400,"Invalid HTTP request line");
        response.headOnly_=!webRoot.empty()&&method=="HEAD";
        std::map<std::string,std::string> h;
        while(std::getline(input,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();auto colon=line.find(':');if(colon==std::string::npos||colon==0)throw Error(400,"Invalid HTTP header");auto name=lower(line.substr(0,colon));if(!h.emplace(name,trim(line.substr(colon+1))).second)throw Error(400,"Duplicate HTTP header");}
        const auto host=lower(h["host"]);const auto suffix=":"+std::to_string(port);
        // 20261130 - Validate the Host against the actual destination address (DNS rebinding protection).
        sockaddr_in local{};int localLen=sizeof(local);
        if(getsockname(client,reinterpret_cast<sockaddr*>(&local),&localLen)==SOCKET_ERROR)throw socketError("API local address");
        char ip[INET_ADDRSTRLEN]{};if(!InetNtopA(AF_INET,&local.sin_addr,ip,INET_ADDRSTRLEN))throw socketError("API local IPv4 format");
        const std::string destination(ip);const auto v=ntohl(local.sin_addr.s_addr);
        const bool loop=(v>>24)==127;
        const bool privateLan=(v>>24)==10||(v>>20)==0xac1||(v>>16)==0xc0a8;
        if(!loop&&!privateLan)throw Error(403,"Use a private LAN or loopback API URL");
        const bool defaultPort=port==(tls?443:80);
        const bool validHost=host==destination+suffix||(defaultPort&&host==destination)||(loop&&(host=="localhost"+suffix||(defaultPort&&host=="localhost")));
        if(!validHost)throw Error(403,"Use the displayed local or LAN API URL");
        if(!webRoot.empty()){
            if(method=="OPTIONS"){response.empty();return;}
            if(method!="GET"&&method!="HEAD")throw Error(405,"WebXR serves files using GET and HEAD");
            serveWebXrFile(webRoot,path,method=="GET"?h["range"]:std::string{},response);
            return;
        }
        if(path!="/v1/models"&&path!="/v1/chat/completions")throw Error(404,"API endpoint not supported");
        if(method=="OPTIONS"){response.empty();return;}
        if(key&&h["authorization"]!="Bearer "+*key)throw Error(401,"Invalid ChatR800ZZ API key");
        if(method=="GET"&&path=="/v1/models"){handler(path,Json::object(),response,stop_);return;}
        if(method!="POST"||path!="/v1/chat/completions")throw Error(405,"HTTP method not supported");
        if(h.count("transfer-encoding"))throw Error(400,"Chunked request bodies are not supported");
        if(lower(h["content-type"]).find("application/json")!=0)throw Error(415,"Use application/json");
        if(!h.count("content-length"))throw Error(411,"Content-Length required");
        const auto length=h["content-length"];if(length.empty()||length.size()>10||length.find_first_not_of("0123456789")!=std::string::npos)throw Error(400,"Invalid Content-Length");
        const auto size=std::stoull(length);if(size>maxBody)throw Error(413,"Request body too large");
        if(h.count("expect"))throw Error(400,"Expect header not supported");
        const auto offset=split+4;while(raw.size()-offset<size)receive();
        Json body;try{body=Json::parse(raw.substr(offset,static_cast<size_t>(size)));}catch(const Json::exception&){throw Error(400,"Invalid JSON request");}
        handler(path,body,response,stop_);
    }catch(const Error& e){reject(e.status,e.what());}catch(const Json::exception& e){reject(400,e.what());}catch(const std::exception& e){reject(500,e.what());}
}
}
