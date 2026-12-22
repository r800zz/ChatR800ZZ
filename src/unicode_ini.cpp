#define NOMINMAX
#include "unicode_ini.hpp"

#include <windows.h>
#include <objbase.h>
#include <climits>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {
namespace fs = std::filesystem;
constexpr std::string_view utf16LeBom = "\xff\xfe";
constexpr std::string_view utf16BeBom = "\xfe\xff";
constexpr std::string_view utf8Bom = "\xef\xbb\xbf";

bool hasUnicodeBom(std::ifstream& input) {
    char prefix[2]{};
    return input.read(prefix, sizeof(prefix)) && std::string_view(prefix, sizeof(prefix)) == utf16LeBom;
}

std::string readIni(std::ifstream& input) {
    input.clear();
    input.seekg(0, std::ios::end);
    const auto size = input.tellg();
    if (size < 0 || size > INT_MAX) throw std::runtime_error("Cannot read settings file size");
    std::string bytes(static_cast<size_t>(size), '\0');
    input.seekg(0);
    if (!input.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot read settings file");
    return bytes;
}

std::string toUnicodeIni(std::string bytes) {
    if (bytes.compare(0, utf16LeBom.size(), utf16LeBom) == 0) return bytes;
    if (bytes.compare(0, utf16BeBom.size(), utf16BeBom) == 0) {
        if (bytes.size() % 2 != 0) throw std::runtime_error("Invalid UTF-16 settings file");
        for (size_t index = 0; index < bytes.size(); index += 2)
            std::swap(bytes[index], bytes[index + 1]);
        return bytes;
    }

    std::string_view content = bytes;
    const bool markedUtf8 = content.substr(0, utf8Bom.size()) == utf8Bom;
    if (markedUtf8) content.remove_prefix(utf8Bom.size());
    std::string result(utf16LeBom);
    if (content.empty()) return result;
    if (content.find('\0') != std::string_view::npos)
        throw std::runtime_error("Settings file has an unrecognized encoding");
    const auto size = static_cast<int>(content.size());
    const UINT codePage = markedUtf8 ? CP_UTF8 : CP_ACP;
    const int length = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, content.data(), size, nullptr, 0);
    if (!length) throw std::runtime_error("Cannot decode settings file");
    std::wstring unicode(length, L'\0');
    if (!MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, content.data(), size, unicode.data(), length))
        throw std::runtime_error("Cannot convert settings file to Unicode");
    result.append(reinterpret_cast<const char*>(unicode.data()), unicode.size() * sizeof(wchar_t));
    return result;
}
}

void ensureUnicodeIni(const fs::path& path, const fs::path& legacy) {
    if (path.empty()) throw std::runtime_error("Settings directory unavailable");
    const bool existing = fs::exists(path);
    const auto source = existing ? path : legacy;
    std::string converted(utf16LeBom);
    if (existing || (!source.empty() && fs::is_regular_file(source))) {
        std::ifstream input(source, std::ios::binary);
        if (!input) throw std::runtime_error("Cannot open settings file");
        if (existing && hasUnicodeBom(input)) return;
        converted = toUnicodeIni(readIni(input));
    }

    GUID id{};
    wchar_t suffix[40]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, suffix, 40))
        throw std::runtime_error("Cannot create temporary settings filename");
    auto temp = path;
    temp += std::wstring(L".") + suffix + L".tmp";
    struct Cleanup {
        const fs::path& path;
        bool active = true;
        ~Cleanup() { if (active) DeleteFileW(path.c_str()); }
    } cleanup{temp};
    {
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        output.write(converted.data(), static_cast<std::streamsize>(converted.size()));
        output.close();
        if (!output) throw std::runtime_error("Cannot write Unicode settings file");
    }
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (existing ? MOVEFILE_REPLACE_EXISTING : 0);
    if (MoveFileExW(temp.c_str(), path.c_str(), flags)) {
        cleanup.active = false;
        return;
    }
    const auto error = GetLastError();
    if (!existing && (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS)) {
        std::ifstream latest(path, std::ios::binary);
        if (hasUnicodeBom(latest)) return;
    }
    throw std::runtime_error("Cannot install Unicode settings file (Windows error " + std::to_string(error) + ")");
}
