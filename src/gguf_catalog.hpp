#pragma once
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

struct HubGgufFile {
    std::wstring filename;
    std::wstring downloadPath;
    std::uint64_t bytes;
    std::string sha256;
};

std::optional<HubGgufFile> chooseHubGguf(HWND owner, const std::filesystem::path& folder);
