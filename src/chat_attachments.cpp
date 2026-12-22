#define NOMINMAX
#include "chat_attachments.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wincrypt.h>
#include <wrl/client.h>
#include <climits>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace chat_attachments {
namespace {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

constexpr std::size_t maxTextBytes = 1024 * 1024;
constexpr std::size_t maxImageBytes = 8 * 1024 * 1024;

bool extensionIs(const fs::path& path, const wchar_t* extension) {
    return CompareStringOrdinal(path.extension().c_str(), -1, extension, -1, TRUE) == CSTR_EQUAL;
}

std::string toUtf8(std::wstring_view text) {
    if (text.empty()) return {};
    const auto size = static_cast<int>(text.size());
    const auto length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size,
                                            nullptr, 0, nullptr, nullptr);
    if (!length) throw std::runtime_error("Invalid Unicode text");
    std::string utf8(length, '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size,
                             utf8.data(), length, nullptr, nullptr))
        throw std::runtime_error("Cannot convert text to UTF-8");
    return utf8;
}

std::wstring decodeText(std::string_view bytes) {
    if (bytes.empty()) return {};
    const bool littleEndian = bytes.substr(0, 2) == "\xff\xfe";
    if (littleEndian || bytes.substr(0, 2) == "\xfe\xff") {
        bytes.remove_prefix(2);
        if (bytes.size() % 2 != 0) throw std::runtime_error("Invalid UTF-16 text");
        std::wstring text;
        text.reserve(bytes.size() / 2);
        for (size_t offset = 0; offset < bytes.size(); offset += 2) {
            const auto first = static_cast<unsigned char>(bytes[offset]);
            const auto second = static_cast<unsigned char>(bytes[offset + 1]);
            text.push_back(static_cast<wchar_t>(littleEndian ? first | (second << 8) : (first << 8) | second));
        }
        return text;
    }
    const bool hasUtf8Bom = bytes.substr(0, 3) == "\xef\xbb\xbf";
    if (hasUtf8Bom) bytes.remove_prefix(3);
    if (bytes.empty()) return {};
    const auto size = static_cast<int>(bytes.size());
    UINT codePage = CP_UTF8;
    auto length = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (!length && !hasUtf8Bom) {
        codePage = 932;
        length = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    }
    if (!length) throw std::runtime_error("Expected plain text in UTF-8, UTF-16 with BOM, or Windows Shift-JIS");
    std::wstring text(length, L'\0');
    if (!MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, bytes.data(), size, text.data(), length))
        throw std::runtime_error("Cannot decode attached text");
    return text;
}

std::string readBytes(const fs::path& path, std::size_t limit, const char* limitError) {
    if (!fs::is_regular_file(path)) throw std::runtime_error("Attachment is no longer a file");
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size < 0) throw std::runtime_error("Cannot open attachment");
    if (static_cast<std::uintmax_t>(size) > limit) throw std::runtime_error(limitError);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(bytes.data(), static_cast<std::streamsize>(bytes.size())) ||
        file.peek() != std::char_traits<char>::eof() || file.bad())
        throw std::runtime_error("Cannot read attachment or it changed while being read");
    return bytes;
}

std::string imageUrl(std::string& bytes) {
    struct Apartment {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
    } apartment;
    if (FAILED(apartment.result) && apartment.result != RPC_E_CHANGED_MODE)
        throw std::runtime_error("Cannot initialize image reader");
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    GUID format{};
    UINT width = 0, height = 0;
    const auto size = static_cast<DWORD>(bytes.size());
    if (bytes.empty() ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(bytes.data()), size)) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetContainerFormat(&format)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)))
        throw std::runtime_error("Cannot read PNG or JPEG image");
    const bool png = IsEqualGUID(format, GUID_ContainerFormatPng);
    if (!png && !IsEqualGUID(format, GUID_ContainerFormatJpeg))
        throw std::runtime_error("Expected a PNG or JPEG image");
    if (!width || !height || width > 8192 || height > 8192 ||
        static_cast<unsigned long long>(width) * height > 32000000)
        throw std::runtime_error("Image exceeds 8192 pixels on one side or 32 megapixels");

    const DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    const auto encoded = reinterpret_cast<const BYTE*>(bytes.data());
    DWORD length = 0;
    if (!CryptBinaryToStringA(encoded, size, flags, nullptr, &length))
        throw std::runtime_error("Cannot size image transfer");
    std::string base64(length, '\0');
    if (!CryptBinaryToStringA(encoded, size, flags, base64.data(), &length))
        throw std::runtime_error("Cannot prepare image transfer");
    base64.resize(length);
    return std::string(png ? "data:image/png;base64," : "data:image/jpeg;base64,") + base64;
}
}

bool isImage(const std::filesystem::path& path) {
    return extensionIs(path, L".png") || extensionIs(path, L".jpg") || extensionIs(path, L".jpeg");
}

Message read(std::string prompt, const std::vector<std::filesystem::path>& paths) {
    if (paths.size() > maxFiles) throw std::runtime_error("Attach up to 8 files per message");
    Message message{std::move(prompt), {}};
    std::size_t textBytesLeft = maxTextBytes;
    std::size_t imageBytesLeft = maxImageBytes;
    for (const auto& path : paths) {
        const auto name = toUtf8(path.filename().wstring());
        try {
            if (isImage(path)) {
                auto bytes = readBytes(path, imageBytesLeft, "PNG and JPEG attachments must total 8 MiB or less per message");
                message.images.push_back(imageUrl(bytes));
                imageBytesLeft -= bytes.size();
                continue;
            }
            const auto bytes = readBytes(path, textBytesLeft, "Text attachments must total 1 MiB or less per message");
            textBytesLeft -= bytes.size();
            const auto text = decodeText(bytes);
            for (const auto ch : text) {
                if ((ch < 32 && ch != L'\r' && ch != L'\n' && ch != L'\t' && ch != L'\f') ||
                    (ch >= 127 && ch <= 159))
                    throw std::runtime_error("Unsupported attachment. Select a plain text, PNG or JPEG file");
            }
            message.text += "\n\n--- Attached text file: " + name + " ---\n";
            message.text += toUtf8(text);
            message.text += "\n--- End of attached file ---";
        } catch (const std::exception& error) {
            throw std::runtime_error(name + ": " + error.what());
        }
    }
    return message;
}
}
