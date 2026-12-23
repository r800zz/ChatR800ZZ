#pragma once
#include <winsock2.h>
#include <mbedtls/ssl.h>
#include <filesystem>
#include <memory>
#include <string>
#include <functional>
#include <utility>

namespace ovapi {
class TlsCredentials {
public:
    TlsCredentials(const std::wstring& address, const std::filesystem::path& publicCertificate);
    ~TlsCredentials();
    unsigned long bindAddress() const { return bindAddress_; }
private:
    struct State;
    std::unique_ptr<State> state_;
    unsigned long bindAddress_{};
    friend class TlsConnection;
};

class TlsConnection {
public:
    explicit TlsConnection(SOCKET socket);
    ~TlsConnection();
    TlsConnection(const TlsConnection&) = delete;
    TlsConnection& operator=(const TlsConnection&) = delete;
    using Logger = std::function<void(std::string)>;
    void setLogger(Logger logger) { logger_ = std::move(logger); }
    const std::string& tag() const { return tag_; }
    bool handshake(const TlsCredentials& credentials);
    bool receive(std::string& plaintext);
    void send(const std::string& plaintext);
    void deferTcpClose() noexcept { deferTcpClose_ = true; }
    void close() noexcept;
private:
    static int readSocket(void*, unsigned char*, size_t);
    static int writeSocket(void*, const unsigned char*, size_t);
    void report(const char* operation, int rc) noexcept;
    Logger logger_;
    std::string tag_;
    bool deferTcpClose_ = false;
    int socketError_ = 0;
    SOCKET socket_;
    mbedtls_ssl_context context_{};
};
}
