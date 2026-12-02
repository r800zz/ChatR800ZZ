#pragma once

#include <windows.h>
#include <filesystem>
#include <optional>

std::optional<std::filesystem::path> selectGgufDownload(HWND owner, std::filesystem::path folder);
