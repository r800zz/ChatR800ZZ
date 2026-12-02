#pragma once
#include <winsock2.h>
#include <mbedtls/ssl.h>
#include <filesystem>
#include <memory>
#include <string>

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
    bool handshake(const TlsCredentials& credentials);
    bool receive(std::string& plaintext);
    void send(const std::string& plaintext);
    void close() noexcept;
private:
    static int readSocket(void*, unsigned char*, size_t);
    static int writeSocket(void*, const unsigned char*, size_t);
    SOCKET socket_;
    mbedtls_ssl_context context_{};
};
}
