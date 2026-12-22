#define NOMINMAX
#include "webxr_output.hpp"
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;
namespace webxr_output {
namespace {
constexpr std::string_view opening = "<z_textfileout name=\"";
constexpr std::string_view endOpening = "\">";
constexpr std::string_view closing = "</z_textfileout>";

bool equalWindows(std::wstring_view a, std::wstring_view b) {
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()),
                                b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

std::runtime_error windowsError(const char* message, DWORD error = GetLastError()) {
    return std::runtime_error(std::string(message) + " (Windows error " + std::to_string(error) + ")");
}

std::wstring widePath(std::string_view name) {
    if (name.empty() || name.size() > 32767) throw std::runtime_error("Invalid WebXR path length");
    const auto size = static_cast<int>(name.size());
    const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), size, nullptr, 0);
    if (!length) throw std::runtime_error("WebXR paths must be valid UTF-8");
    std::wstring result(length, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), size, result.data(), length) ||
        result.find(L'\0') != std::wstring::npos)
        throw std::runtime_error("Invalid WebXR path");
    return result;
}

void validateName(std::wstring_view name) {
    if (name.empty() || name.front() == L' ' || name.back() == L'.' || name.back() == L' ' ||
        name.find_first_of(L"<>:\"/\\|?*") != std::wstring_view::npos)
        throw std::runtime_error("Invalid WebXR path component; parent paths (..) are not allowed");
    for (wchar_t c : name)
        if (c < 32) throw std::runtime_error("Invalid character in WebXR path");
    auto device = name.substr(0, name.find(L'.'));
    while (!device.empty() && device.back() == L' ') device.remove_suffix(1);
    for (const auto reserved : {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$",
                                L"COM1", L"COM2", L"COM3", L"COM4", L"COM5", L"COM6", L"COM7", L"COM8", L"COM9",
                                L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5", L"LPT6", L"LPT7", L"LPT8", L"LPT9",
                                L"COM\u00B9", L"COM\u00B2", L"COM\u00B3", L"LPT\u00B9", L"LPT\u00B2", L"LPT\u00B3"}) {
        if (equalWindows(device, reserved)) throw std::runtime_error("Reserved Windows filename");
    }
}

DWORD attributes(const fs::path& file) {
    const auto result = GetFileAttributesW(file.c_str());
    if (result == INVALID_FILE_ATTRIBUTES) {
        const auto error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
            throw windowsError("Cannot check WebXR path", error);
    }
    return result;
}

struct Handle {
    explicit Handle(HANDLE handle) noexcept : value(handle) {}
    Handle(Handle&& other) noexcept : value(std::exchange(other.value, INVALID_HANDLE_VALUE)) {}
    Handle(const Handle&) = delete;
    ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    HANDLE value;
};

class LockedDirectory {
public:
    LockedDirectory(const fs::path& root, const fs::path& children, bool create) : path_(root) {
        if (!root.is_absolute() || children.has_root_path())
            throw std::runtime_error("Invalid WebXR output folder or relative path");
        // Pin each directory while walking the path, and never follow a reparse point.
        std::vector<fs::path> ancestors;
        for (auto part = root; part.has_relative_path(); part = part.parent_path()) ancestors.push_back(part);
        if (ancestors.empty()) lock(root, false);
        for (auto at = ancestors.rbegin(); at != ancestors.rend(); ++at) lock(*at, false);
        for (const auto& part : children) {
            if (part.empty()) continue;
            validateName(part.native());
            path_ /= part;
            lock(path_, create);
        }
    }

    const fs::path& path() const { return path_; }

private:
    void lock(const fs::path& path, bool create) {
        if (create && !CreateDirectoryW(path.c_str(), nullptr)) {
            const auto error = GetLastError();
            if (error != ERROR_ALREADY_EXISTS) throw windowsError("Cannot create WebXR directory", error);
        }
        Handle handle(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                                  nullptr));
        if (handle.value == INVALID_HANDLE_VALUE) throw windowsError("Cannot open WebXR directory");
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle.value, &info)) throw windowsError("Cannot check WebXR directory");
        if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("WebXR path contains a file, symbolic link or junction where a directory is required");
        handles_.push_back(std::move(handle));
    }

    fs::path path_;
    std::vector<Handle> handles_;
};

std::wstring urlSegment(std::string_view name) {
    constexpr wchar_t hex[] = L"0123456789ABCDEF";
    std::wstring result;
    for (unsigned char c : name) {
        const bool unreserved = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                                c == '.' || c == '~';
        if (unreserved) result.push_back(static_cast<wchar_t>(c));
        else {
            result.push_back(L'%');
            result.push_back(hex[c >> 4]);
            result.push_back(hex[c & 15]);
        }
    }
    return result;
}
}

std::optional<Action> command(std::string_view line) {
    if (line.find_first_of("\r\n") != std::string_view::npos) return std::nullopt;
    for (const auto& [prefix, kind] : {std::pair{runPrefix, Action::Kind::Open},
                                      std::pair{mkdirPrefix, Action::Kind::MakeDirectory}}) {
        if (line.substr(0, prefix.size()) == prefix)
            return Action{kind, std::string(line.substr(prefix.size())), {}};
    }
    return std::nullopt;
}

Reply::Reply(Display display) : display_(std::move(display)) {}

void Reply::line(std::string_view text) {
    auto tag = text;
    if (!tag.empty() && tag.back() == '\n') tag.remove_suffix(1);
    if (!tag.empty() && tag.back() == '\r') tag.remove_suffix(1);

    if (!filename_.empty()) {
        if (tag == closing) {
            actions_.push_back({Action::Kind::Save, std::move(filename_), std::move(body_)});
            filename_.clear();
            body_.clear();
        } else body_.append(text);
        return;
    }
    const auto first = tag.empty() ? '\0' : tag.front();
    const auto endFence = first == '`' || first == '~' ? tag.find_first_not_of(first) : 0;
    const auto fence = endFence == std::string_view::npos ? tag.size() : endFence;
    if (fenceLength_) {
        if (first == fenceChar_ && fence >= fenceLength_ &&
            tag.substr(fence).find_first_not_of(" \t") == std::string_view::npos)
            fenceLength_ = 0;
        display_(std::string(text));
        return;
    }
    if (fence >= 3) {
        fenceLength_ = fence;
        fenceChar_ = first;
        display_(std::string(text));
        return;
    }
    if (tag.size() > opening.size() + endOpening.size() && tag.substr(0, opening.size()) == opening &&
        tag.substr(tag.size() - endOpening.size()) == endOpening) {
        filename_ = tag.substr(opening.size(), tag.size() - opening.size() - endOpening.size());
    } else if (auto cmd = command(tag)) actions_.push_back(std::move(*cmd));
    else display_(std::string(text));
}

void Reply::append(std::string_view chunk) {
    pending_.append(chunk);
    size_t start = 0;
    for (auto end = pending_.find('\n', start); end != std::string::npos;
         end = pending_.find('\n', start)) {
        line(std::string_view(pending_).substr(start, end - start + 1));
        start = end + 1;
    }
    pending_.erase(0, start);
}

std::vector<Action> Reply::finish(bool completed) {
    if (!pending_.empty()) line(pending_);
    if (!completed) return {};
    if (!filename_.empty()) {
        display_("\n[WebXR file output: missing closing tag; incomplete file skipped]\n");
    }
    return std::move(actions_);
}

fs::path relativePath(const fs::path& root, std::string_view name) {
    auto native = widePath(name);
    std::replace(native.begin(), native.end(), L'/', L'\\');
    const fs::path input(native);
    if (native.compare(0, 4, L"\\\\?\\") == 0 || native.compare(0, 4, L"\\\\.\\") == 0 ||
        (input.has_root_path() && !input.is_absolute()))
        throw std::runtime_error("Use a relative path or a full path within the WebXR output folder");

    auto at = input.begin();
    if (input.is_absolute()) {
        for (const auto& part : root) {
            if (part.empty()) continue;
            while (at != input.end() && *at == L".") ++at;
            if (at == input.end() || !equalWindows(at->native(), part.native()))
                throw std::runtime_error("The path is outside the WebXR output folder");
            ++at;
        }
    }
    fs::path result;
    for (; at != input.end(); ++at) {
        if (at->empty() || *at == L".") continue;
        validateName(at->native());
        result /= *at;
    }
    if (result.empty()) throw std::runtime_error("Specify a file or subfolder within the WebXR output folder");
    // A trailing separator is meaningful to mkdir, and an empty filename is rejected by file operations.
    if (native.back() == L'\\' || input.filename() == L".") result /= L"";
    return result;
}

fs::path filename(std::string_view name) {
    auto native = widePath(name);
    validateName(native);
    return fs::path(std::move(native));
}

void makeDirectories(const fs::path& root, const fs::path& relative) {
    const LockedDirectory directory(root, relative, true);
}

bool entryExists(const fs::path& root, const fs::path& file) {
    validateName(file.filename().native());
    const LockedDirectory parent(root, file.parent_path(), false);
    return attributes(parent.path() / file.filename()) != INVALID_FILE_ATTRIBUTES;
}

fs::path availableName(const fs::path& root, const fs::path& file) {
    validateName(file.filename().native());
    const LockedDirectory parent(root, file.parent_path(), false);
    const auto stem = file.stem().wstring();
    const auto extension = file.extension().wstring();
    for (unsigned index = 1;; ++index) {
        const auto name = fs::path(stem + L"(" + std::to_wstring(index) + L")" + extension);
        if (attributes(parent.path() / name) == INVALID_FILE_ATTRIBUTES) return name;
    }
}

bool save(const fs::path& root, const fs::path& file, std::string_view text, bool overwrite) {
    validateName(file.filename().native());
    const LockedDirectory parent(root, file.parent_path(), true);
    const auto destination = parent.path() / file.filename();
    const auto existing = attributes(destination);
    if (existing != INVALID_FILE_ATTRIBUTES) {
        if (existing & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Only an ordinary file can be overwritten");
        if (!overwrite) return false;
    }

    GUID id{};
    wchar_t suffix[40]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, suffix, 40))
        throw std::runtime_error("Cannot create WebXR temporary filename");
    const auto temp = parent.path() / (std::wstring(L".webxr-") + suffix + L".tmp");
    struct Cleanup {
        const fs::path& file;
        bool active = false;
        ~Cleanup() { if (active) DeleteFileW(file.c_str()); }
    } cleanup{temp};
    {
        const Handle output(CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));
        if (output.value == INVALID_HANDLE_VALUE) throw windowsError("Cannot create WebXR temporary file");
        cleanup.active = true;
        while (!text.empty()) {
            const auto chunk = static_cast<DWORD>(std::min<size_t>(text.size(), 1024 * 1024));
            DWORD written = 0;
            if (!WriteFile(output.value, text.data(), chunk, &written, nullptr) || written != chunk)
                throw windowsError("Cannot write WebXR file");
            text.remove_prefix(written);
        }
    }
    if (MoveFileExW(temp.c_str(), destination.c_str(), overwrite ? MOVEFILE_REPLACE_EXISTING : 0)) {
        cleanup.active = false;
        return true;
    }
    const auto error = GetLastError();
    if (!overwrite && (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS ||
                       attributes(destination) != INVALID_FILE_ATTRIBUTES))
        return false;
    throw windowsError("Cannot save WebXR file", error);
}

std::wstring htmlUrlPath(const fs::path& root, const fs::path& relative) {
    validateName(relative.filename().native());
    const auto extension = relative.extension().wstring();
    if (!equalWindows(extension, L".html") && !equalWindows(extension, L".htm"))
        throw std::runtime_error("Only .html and .htm files can be opened");
    const LockedDirectory parent(root, relative.parent_path(), false);
    const auto file = attributes(parent.path() / relative.filename());
    if (file == INVALID_FILE_ATTRIBUTES || (file & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        throw std::runtime_error("HTML file not found in the WebXR folder");
    std::wstring result;
    for (const auto& part : relative) {
        if (!result.empty()) result += L'/';
        result += urlSegment(part.u8string());
    }
    return result;
}
}
