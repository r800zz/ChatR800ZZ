#define NOMINMAX
#include "api_tls.hpp"
#include <windows.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#include <dpapi.h>
#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace ovapi {
namespace {
using Bytes = std::vector<unsigned char>;
constexpr char caName[] = "CN=ChatR800ZZ Local HTTPS CA";

int rng(void*, unsigned char* data, size_t size) {
    return size <= std::numeric_limits<ULONG>::max() && BCryptGenRandom(nullptr, data, static_cast<ULONG>(size),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 ? 0 : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

void check(int rc, const char* message) {
    if (rc >= 0) return;
    char details[160]{};
    mbedtls_strerror(rc, details, sizeof(details));
    throw std::runtime_error(std::string(message) + ": " + details);
}

struct Key {
    mbedtls_pk_context value{};
    Key() { mbedtls_pk_init(&value); }
    ~Key() { mbedtls_pk_free(&value); }
    void generate() {
        check(mbedtls_pk_setup(&value, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)), "Cannot initialize HTTPS key");
        check(mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(value), rng, nullptr),
            "Cannot generate HTTPS key");
    }
};

struct Certificate {
    mbedtls_x509_crt value{};
    Certificate() { mbedtls_x509_crt_init(&value); }
    ~Certificate() { mbedtls_x509_crt_free(&value); }
};

struct CertificateWriter {
    mbedtls_x509write_cert value{};
    CertificateWriter() { mbedtls_x509write_crt_init(&value); }
    ~CertificateWriter() { mbedtls_x509write_crt_free(&value); }
};

struct DpapiBuffer {
    DATA_BLOB value{};
    ~DpapiBuffer() {
        if (value.pbData) {
            SecureZeroMemory(value.pbData, value.cbData);
            LocalFree(value.pbData);
        }
    }
};

void writeBytes(const std::filesystem::path& path, const unsigned char* data, size_t size) {
    auto temporary = path;
    temporary += L".tmp-" + std::to_wstring(GetCurrentProcessId());
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    file.close();
    if (!file || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        throw std::runtime_error("Cannot save HTTPS certificate files");
    }
}

std::string asnTime(std::time_t time) {
    std::tm utc{};
    char value[16]{};
    if (gmtime_s(&utc, &time) || !std::strftime(value, sizeof(value), "%Y%m%d%H%M%S", &utc))
        throw std::runtime_error("Cannot format HTTPS certificate validity");
    return value;
}

Bytes makeCertificate(Key& subjectKey, Key& caKey, const char* subject, const IN_ADDR* ip) {
    CertificateWriter writer;
    auto& cert = writer.value;
    mbedtls_x509write_crt_set_version(&cert, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&cert, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&cert, &subjectKey.value);
    mbedtls_x509write_crt_set_issuer_key(&cert, &caKey.value);
    check(mbedtls_x509write_crt_set_subject_name(&cert, subject), "Invalid HTTPS certificate subject");
    check(mbedtls_x509write_crt_set_issuer_name(&cert, caName), "Invalid HTTPS CA name");
    std::array<unsigned char, 16> serial{};
    check(rng(nullptr, serial.data(), serial.size()), "Cannot create HTTPS certificate serial");
    serial.front() = (serial.front() & 0x3f) | 0x40;
    check(mbedtls_x509write_crt_set_serial_raw(&cert, serial.data(), serial.size()), "Invalid HTTPS certificate serial");
    const auto now = std::time(nullptr);
    check(mbedtls_x509write_crt_set_validity(&cert, asnTime(now - 300).c_str(),
        asnTime(now + (ip ? 90LL : 5LL * 365) * 86400).c_str()), "Invalid HTTPS certificate validity");
    check(mbedtls_x509write_crt_set_basic_constraints(&cert, ip ? 0 : 1, ip ? -1 : 0), "Invalid HTTPS constraints");
    check(mbedtls_x509write_crt_set_key_usage(&cert, ip ? MBEDTLS_X509_KU_DIGITAL_SIGNATURE :
        MBEDTLS_X509_KU_KEY_CERT_SIGN | MBEDTLS_X509_KU_CRL_SIGN), "Invalid HTTPS key usage");
    check(mbedtls_x509write_crt_set_subject_key_identifier(&cert), "Invalid HTTPS key identifier");
    check(mbedtls_x509write_crt_set_authority_key_identifier(&cert), "Invalid HTTPS issuer identifier");
    if (ip) {
        // Encode an IPv4 subject alternative name and the TLS server authentication EKU.
        std::array<unsigned char, 8> san{0x30, 6, 0x87, 4, 0, 0, 0, 0};
        std::memcpy(san.data() + 4, ip, 4);
        check(mbedtls_x509write_crt_set_extension(&cert, MBEDTLS_OID_SUBJECT_ALT_NAME,
            MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0, san.data(), san.size()), "Invalid HTTPS certificate IP");
        constexpr unsigned char eku[]{0x30, 10, 0x06, 8, 0x2b, 6, 1, 5, 5, 7, 3, 1};
        check(mbedtls_x509write_crt_set_extension(&cert, MBEDTLS_OID_EXTENDED_KEY_USAGE,
            MBEDTLS_OID_SIZE(MBEDTLS_OID_EXTENDED_KEY_USAGE), 0, eku, sizeof(eku)), "Invalid HTTPS extended key usage");
    }
    std::array<unsigned char, 4096> der{};
    const auto size = mbedtls_x509write_crt_der(&cert, der.data(), der.size(), rng, nullptr);
    check(size, "Cannot sign HTTPS certificate");
    return Bytes(der.end() - size, der.end());
}

Bytes loadOrCreateCa(const std::filesystem::path& path, Key& key) {
    if (std::filesystem::exists(path)) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        const auto size = file.tellg();
        if (size <= 0 || size > 8192) throw std::runtime_error("Invalid saved HTTPS CA");
        Bytes encrypted(static_cast<size_t>(size));
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(encrypted.data()), size))
            throw std::runtime_error("Cannot read saved HTTPS CA");
        DATA_BLOB input{static_cast<DWORD>(encrypted.size()), encrypted.data()};
        DpapiBuffer decoded;
        if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
            CRYPTPROTECT_UI_FORBIDDEN, &decoded.value))
            throw std::runtime_error("Windows could not unlock the saved HTTPS CA for this user");
        const auto* data = decoded.value.pbData;
        const auto length = decoded.value.cbData;
        if (length < 3) throw std::runtime_error("Invalid saved HTTPS CA");
        const size_t keySize = static_cast<size_t>(data[0]) * 256 + data[1];
        if (!keySize || keySize >= length - 2) throw std::runtime_error("Invalid saved HTTPS CA");
        check(mbedtls_pk_parse_key(&key.value, data + 2, keySize, nullptr, 0, rng, nullptr),
            "Cannot parse the saved HTTPS CA key");
        return Bytes(data + 2 + keySize, data + length);
    }
    key.generate();
    const auto cert = makeCertificate(key, key, caName, nullptr);
    struct Secret { std::array<unsigned char, 4096> data{}; ~Secret() { SecureZeroMemory(data.data(), data.size()); } } secret;
    const auto length = mbedtls_pk_write_key_der(&key.value, secret.data.data(), secret.data.size());
    check(length, "Cannot encode the HTTPS CA key");
    const auto total = 2 + static_cast<size_t>(length) + cert.size();
    if (total > secret.data.size()) throw std::runtime_error("HTTPS CA data is too large");
    std::memmove(secret.data.data() + 2, secret.data.data() + secret.data.size() - length, length);
    secret.data[0] = static_cast<unsigned char>(length / 256);
    secret.data[1] = static_cast<unsigned char>(length % 256);
    std::copy(cert.begin(), cert.end(), secret.data.data() + 2 + length);
    DATA_BLOB input{static_cast<DWORD>(total), secret.data.data()};
    DpapiBuffer encoded;
    if (!CryptProtectData(&input, L"ChatR800ZZ HTTPS CA", nullptr, nullptr, nullptr,
        CRYPTPROTECT_UI_FORBIDDEN, &encoded.value))
        throw std::runtime_error("Windows could not protect the HTTPS CA key");
    writeBytes(path, encoded.value.pbData, encoded.value.cbData);
    return cert;
}

bool wantIo(int result) {
    return result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE;
}
}

struct TlsCredentials::State {
    Key key;
    Certificate certificate;
    mbedtls_ssl_config config{};
    mutable std::mutex handshakeMutex;
    State() { mbedtls_ssl_config_init(&config); }
    ~State() { mbedtls_ssl_config_free(&config); }
};

TlsCredentials::TlsCredentials(const std::wstring& address, const std::filesystem::path& publicCertificate)
    : state_(std::make_unique<State>()) {
    IN_ADDR ip{};
    if (InetPtonW(AF_INET, address.c_str(), &ip) != 1)
        throw std::runtime_error("Choose a valid IPv4 address for HTTPS");
    const auto ipNumber = ntohl(ip.S_un.S_addr);
    if (!((ipNumber >> 24) == 127 || (ipNumber >> 24) == 10 ||
          (ipNumber >> 20) == 0xac1 || (ipNumber >> 16) == 0xc0a8))
        throw std::runtime_error("HTTPS requires a private LAN or loopback IPv4 address");
    bindAddress_ = ip.S_un.S_addr;
    Key caKey;
    const auto root = loadOrCreateCa(publicCertificate.parent_path() / L"ChatR800ZZ-HTTPS-CA.dpapi", caKey);
    Certificate ca;
    check(mbedtls_x509_crt_parse_der(&ca.value, root.data(), root.size()), "Cannot load the HTTPS CA");
    check(mbedtls_pk_check_pair(&ca.value.pk, &caKey.value, rng, nullptr), "HTTPS CA key does not match its certificate");
    if (mbedtls_x509_time_is_past(&ca.value.valid_to)) throw std::runtime_error("The local HTTPS CA has expired");
    state_->key.generate();
    char ipText[INET_ADDRSTRLEN]{};
    if (!InetNtopA(AF_INET, &ip, ipText, sizeof(ipText)))
        throw std::runtime_error("Cannot format the HTTPS certificate IP");
    const auto name = std::string("CN=") + ipText;
    const auto leaf = makeCertificate(state_->key, caKey, name.c_str(), &ip);
    check(mbedtls_x509_crt_parse_der(&state_->certificate.value, leaf.data(), leaf.size()), "Cannot load HTTPS server certificate");
    auto& config = state_->config;
    check(mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER,
        MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT), "Cannot configure HTTPS");
    mbedtls_ssl_conf_min_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_rng(&config, rng, nullptr);
    check(mbedtls_ssl_conf_own_cert(&config, &state_->certificate.value, &state_->key.value),
        "Cannot set the HTTPS server certificate");
    writeBytes(publicCertificate, root.data(), root.size());
}

TlsCredentials::~TlsCredentials() = default;

TlsConnection::TlsConnection(SOCKET socket) : socket_(socket) {
    static std::atomic<unsigned long long> nextId{0};
    tag_ = "[TLS #" + std::to_string(++nextId) + "] ";
    sockaddr_in peer{};
    int size = sizeof(peer);
    char ip[INET_ADDRSTRLEN]{};
    if (getpeername(socket_, reinterpret_cast<sockaddr*>(&peer), &size) == 0 &&
        peer.sin_family == AF_INET && InetNtopA(AF_INET, &peer.sin_addr, ip, sizeof(ip))) {
        tag_ += std::string(ip) + ":" + std::to_string(ntohs(peer.sin_port)) + " ";
    }
    mbedtls_ssl_init(&context_);
}
TlsConnection::~TlsConnection() { mbedtls_ssl_free(&context_); }

void TlsConnection::report(const char* operation, int rc) noexcept {
    if (!logger_) return;
    try {
        char details[192]{}, code[40]{};
        if (rc) mbedtls_strerror(rc, details, sizeof(details));
        std::snprintf(code, sizeof(code), "%d (%s0x%04X)", rc, rc < 0 ? "-" : "",
                      rc < 0 ? 0u - static_cast<unsigned>(rc) : static_cast<unsigned>(rc));
        auto message = tag_ + operation + " mbedTLS=" + code + " " + (rc ? details : "EOF");
        if (socketError_) message += " WSA=" + std::to_string(socketError_);
        logger_(std::move(message));
    } catch (...) { /* Diagnostics must not change connection handling. */ }
}

int TlsConnection::readSocket(void* context, unsigned char* data, size_t length) {
    const auto socket = static_cast<TlsConnection*>(context)->socket_;
    const int n = recv(socket, reinterpret_cast<char*>(data), static_cast<int>(length), 0);
    static_cast<TlsConnection*>(context)->socketError_ = n < 0 ? WSAGetLastError() : 0;
    return n < 0 ? MBEDTLS_ERR_NET_RECV_FAILED : n;
}

int TlsConnection::writeSocket(void* context, const unsigned char* data, size_t length) {
    const auto socket = static_cast<TlsConnection*>(context)->socket_;
    const int n = ::send(socket, reinterpret_cast<const char*>(data), static_cast<int>(length), 0);
    static_cast<TlsConnection*>(context)->socketError_ = n < 0 ? WSAGetLastError() : 0;
    return n <= 0 ? MBEDTLS_ERR_NET_SEND_FAILED : n;
}

bool TlsConnection::handshake(const TlsCredentials& credentials) {
    // The TLS 1.2 handshakes share the certificate's signing key.
    std::lock_guard lock(credentials.state_->handshakeMutex);
    const int setup = mbedtls_ssl_setup(&context_, &credentials.state_->config);
    if (setup) report("setup", setup);
    check(setup, "Cannot initialize the HTTPS connection");
    mbedtls_ssl_set_bio(&context_, this, writeSocket, readSocket, nullptr);
    int rc;
    do { rc = mbedtls_ssl_handshake(&context_); } while (wantIo(rc));
    if (rc) report("handshake", rc);
    return rc == 0;
}

bool TlsConnection::receive(std::string& plaintext) {
    std::array<unsigned char, 8192> data{};
    int rc;
    do { rc = mbedtls_ssl_read(&context_, data.data(), data.size()); } while (wantIo(rc));
    if (rc <= 0) { report("read", rc); return false; }
    plaintext.append(reinterpret_cast<const char*>(data.data()), static_cast<size_t>(rc));
    return true;
}

void TlsConnection::send(const std::string& plaintext) {
    for (size_t offset = 0; offset < plaintext.size();) {
        const auto count = std::min<size_t>(16384, plaintext.size() - offset);
        const auto* data = reinterpret_cast<const unsigned char*>(plaintext.data() + offset);
        int rc;
        do { rc = mbedtls_ssl_write(&context_, data, count); } while (wantIo(rc));
        if (rc <= 0) report("write", rc);
        check(rc, "Cannot send the HTTPS response");
        if (!rc) throw std::runtime_error("HTTPS client closed the connection");
        offset += static_cast<size_t>(rc);
    }
}

void TlsConnection::close() noexcept {
    int rc;
    do { rc = mbedtls_ssl_close_notify(&context_); } while (wantIo(rc));
    if (rc) {
        report("close", rc);
        return;
    }
    if (!deferTcpClose_) return;
    // The OpenXR emulator can truncate a large response if TCP FIN follows
    // close_notify immediately. Give the peer a bounded chance to close first.
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(socket_, &readable);
    timeval timeout{0, 200000};
    if (select(0, &readable, nullptr, nullptr, &timeout) == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (logger_) {
            try { logger_(tag_ + "close wait WSA=" + std::to_string(error)); }
            catch (...) {}
        }
    }
}
}
