#define NOMINMAX
#include "api_server.hpp"
#include "webxr_files.hpp"
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cwctype>
#include <map>
#include <string_view>

namespace ovapi {
namespace {
struct File {
    HANDLE handle;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};

std::wstring finalPath(HANDLE file) {
    const DWORD flags = FILE_NAME_NORMALIZED | VOLUME_NAME_DOS;
    const auto size = GetFinalPathNameByHandleW(file, nullptr, 0, flags);
    if (!size) throw Error(500, "Cannot resolve the WebXR file path");
    std::wstring path(size, L'\0');
    const auto length = GetFinalPathNameByHandleW(file, path.data(), size, flags);
    if (!length || length >= size) throw Error(500, "Cannot resolve the WebXR file path");
    path.resize(length);
    return path;
}

std::filesystem::path relativePath(std::string_view target) {
    target = target.substr(0, target.find('?'));
    if (target.empty() || target.front() != '/') throw Error(400, "Invalid WebXR URL");

    std::string decoded;
    for (size_t i = 1; i < target.size(); ++i) {
        char c = target[i];
        if (c == '%') {
            if (i + 2 >= target.size()) throw Error(400, "Invalid URL encoding");
            const auto* first = target.data() + i + 1;
            unsigned int byte = 0;
            const auto result = std::from_chars(first, first + 2, byte, 16);
            if (result.ec != std::errc{} || result.ptr != first + 2)
                throw Error(400, "Invalid URL encoding");
            c = static_cast<char>(byte);
            i += 2;
        }
        if (static_cast<unsigned char>(c) < 32 || std::string_view("\\:*?\"<>|").find(c) != std::string_view::npos)
            throw Error(400, "Invalid WebXR file path");
        decoded.push_back(c);
    }

    if (decoded.empty() || decoded.back() == '/') decoded += "index.html";
    std::filesystem::path path;
    for (size_t at = 0; at < decoded.size();) {
        const auto slash = decoded.find('/', at);
        const auto part = decoded.substr(at, slash == std::string::npos ? slash : slash - at);
        if (part == "." || part == "..") throw Error(404, "WebXR file not found");
        if (!part.empty()) {
            if (part.back() == '.' || part.back() == ' ') throw Error(404, "WebXR file not found");
            path /= std::filesystem::u8path(part);
        }
        if (slash == std::string::npos) break;
        at = slash + 1;
    }
    return path;
}

const char* mimeType(const std::filesystem::path& path) {
    static const std::map<std::wstring, const char*> types = {
        {L".html", "text/html; charset=utf-8"}, {L".htm", "text/html; charset=utf-8"},
        {L".js", "text/javascript; charset=utf-8"}, {L".mjs", "text/javascript; charset=utf-8"},
        {L".css", "text/css; charset=utf-8"}, {L".json", "application/json; charset=utf-8"},
        {L".wasm", "application/wasm"}, {L".txt", "text/plain; charset=utf-8"},
        {L".glb", "model/gltf-binary"}, {L".vrm", "model/gltf-binary"},
        {L".vrma", "model/gltf-binary"}, {L".gltf", "model/gltf+json"},
        {L".png", "image/png"}, {L".jpg", "image/jpeg"}, {L".jpeg", "image/jpeg"},
        {L".webp", "image/webp"}, {L".svg", "image/svg+xml"}, {L".ico", "image/x-icon"},
        {L".mp4", "video/mp4"}, {L".m4v", "video/mp4"}, {L".webm", "video/webm"},
        {L".mp3", "audio/mpeg"}, {L".wav", "audio/wav"}, {L".ogg", "audio/ogg"},
        {L".woff", "font/woff"}, {L".woff2", "font/woff2"},
    };
    auto extension = path.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    const auto it = types.find(extension);
    return it != types.end() ? it->second : "application/octet-stream";
}

bool readNumber(std::string_view field, uint64_t& number) {
    if (field.empty()) return false;
    const auto* end = field.data() + field.size();
    const auto result = std::from_chars(field.data(), end, number);
    return result.ec == std::errc{} && result.ptr == end;
}

bool readRange(std::string_view value, uint64_t size, uint64_t& first, uint64_t& last) {
    if (!size || value.substr(0, 6) != "bytes=") return false;
    value.remove_prefix(6);
    const auto dash = value.find('-');
    if (dash == std::string_view::npos) return false;
    const auto end = value.substr(dash + 1);
    if (dash == 0) {
        uint64_t suffix = 0;
        if (!readNumber(end, suffix) || !suffix) return false;
        first = size - std::min(suffix, size);
        return true;
    }
    uint64_t requestedLast = last;
    if (!readNumber(value.substr(0, dash), first) || first >= size ||
        (!end.empty() && !readNumber(end, requestedLast)) || requestedLast < first)
        return false;
    last = std::min(last, requestedLast);
    return true;
}
}

void serveWebXrFile(const std::filesystem::path& root, const std::string& target,
                    const std::string& range, Response& response) {
    const auto relative = relativePath(target);
    constexpr DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    const File directory{CreateFileW(root.c_str(), FILE_READ_ATTRIBUTES, share, nullptr,
                                    OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr)};
    if (directory.handle == INVALID_HANDLE_VALUE) throw Error(500, "Cannot open the WebXR folder");
    auto prefix = finalPath(directory.handle);
    if (prefix.back() != L'\\') prefix += L'\\';
    const auto path = prefix + relative.native();
    const File file{CreateFileW(path.c_str(), GENERIC_READ, share, nullptr,
                               OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
    if (file.handle == INVALID_HANDLE_VALUE || GetFileType(file.handle) != FILE_TYPE_DISK)
        throw Error(404, "WebXR file not found");

    const auto resolved = finalPath(file.handle);
    if (resolved.size() <= prefix.size() ||
        CompareStringOrdinal(resolved.c_str(), static_cast<int>(prefix.size()),
                             prefix.c_str(), static_cast<int>(prefix.size()), FALSE) != CSTR_EQUAL)
        throw Error(404, "WebXR file not found");

    LARGE_INTEGER length{};
    if (!GetFileSizeEx(file.handle, &length)) throw Error(500, "Cannot read the WebXR file size");
    const auto size = static_cast<uint64_t>(length.QuadPart);
    uint64_t first = 0, last = size ? size - 1 : 0;
    const bool partial = !range.empty();
    if (partial && !readRange(range, size, first, last)) {
        response.fileHeaders(416, "text/plain", 0, "bytes */" + std::to_string(size));
        return;
    }
    const auto count = partial ? last - first + 1 : size;
    const auto contentRange = partial
        ? "bytes " + std::to_string(first) + "-" + std::to_string(last) + "/" + std::to_string(size)
        : std::string{};
    LARGE_INTEGER offset{};
    offset.QuadPart = static_cast<LONGLONG>(first);
    if (first && !SetFilePointerEx(file.handle, offset, nullptr, FILE_BEGIN))
        throw Error(500, "Cannot seek in the WebXR file");

    response.fileHeaders(partial ? 206 : 200, mimeType(relative), count, contentRange);
    if (response.headOnly()) return;
    std::string buffer(64 * 1024, '\0');
    for (auto remaining = count; remaining > 0;) {
        DWORD read = 0;
        if (!ReadFile(file.handle, buffer.data(),
                      static_cast<DWORD>(std::min<uint64_t>(remaining, buffer.size())), &read, nullptr) || !read)
            throw Error(500, "Cannot read the WebXR file");
        buffer.resize(read);
        response.fileChunk(buffer);
        remaining -= read;
        buffer.resize(64 * 1024);
    }
}
}
