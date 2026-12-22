#pragma once
// 20261129 - Loopback and private IPv4 LAN OpenAI-compatible transport.
#include <winsock2.h>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <atomic>
#include <vector>
#include <functional>
#include <mutex>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <string>
#include <stdexcept>
#include <set>

namespace ovapi {
using Json = nlohmann::json;
class TlsConnection;
class TlsCredentials;
struct Error : std::runtime_error {
    int status;
    Error(int code, const std::string& message) : std::runtime_error(message), status(code) {}
};
class Response {
    SOCKET socket_ = INVALID_SOCKET;
    TlsConnection* tls_ = nullptr;
    friend class Server;
    bool started_ = false, streaming_ = false, headOnly_ = false, allowCors_ = true;
    void sendAll(const std::string& data);
    void headers(int status, const std::string& type, const std::string& length,
                 const std::string& extra = {});
public:
    explicit Response(SOCKET s, TlsConnection* tls) : socket_(s), tls_(tls) {}
    bool started() const { return started_; }
    void json(int status, const Json& value);
    void bytes(const char* type, const std::string& data);
    void beginBinary(const char* type);
    void redirect(const char* location);
    void empty();
    bool headOnly() const { return headOnly_; }
    void fileHeaders(int status, const char* type, uint64_t length, const std::string& contentRange);
    void fileChunk(const std::string& data) { sendAll(data); }
    void beginStream();
    void event(const Json& value);
    void endStream();
    void error(int status, const std::string& message);
};
class Server {
public:
    using Handler = std::function<void(const std::string&, const Json&, Response&, const std::atomic<bool>&, bool)>;
    ~Server();
    void start(unsigned short port, std::optional<std::string> key, Handler handler, bool skipChecks = false);
    void setSkipApiChecks(bool skip);
    void startWebXr(unsigned short port, std::shared_ptr<TlsCredentials> tls,
                    const std::filesystem::path& webRoot);
    unsigned short startLocalFiles(const std::filesystem::path& root);
    void requestStop();
    bool running() const { return running_.load(); }
    void reap();
    std::string takeError();
    void logRequest(std::string message);
    std::vector<std::string> takeRequestMessages();
private:
    unsigned short startListener(unsigned short port, std::optional<std::string> key, Handler handler,
                       std::shared_ptr<TlsCredentials> tls, std::filesystem::path webRoot);
    void run(SOCKET listener, unsigned short port, const std::optional<std::string>& key,
             const Handler& handler, TlsCredentials* tls, const std::filesystem::path& webRoot);
    void handle(SOCKET client, unsigned short port, const std::optional<std::string>& key,
                const Handler& handler, TlsConnection* tls, const std::filesystem::path& webRoot);
    void runClient(SOCKET client, unsigned short port, const std::optional<std::string>& key,
                   const Handler& handler, TlsCredentials* tls, const std::filesystem::path& webRoot);
    std::atomic<bool> stop_{false}, running_{false};
    std::atomic<bool> skipApiChecks_{false}, hasApiKey_{false};
    std::mutex mutex_;
    std::set<SOCKET> clients_;
    std::thread thread_;
    std::string error_;
    std::vector<std::string> requestMessages_;
};
}
