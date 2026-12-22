#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace chat_attachments {
inline constexpr std::size_t maxFiles = 8;

struct Message {
    std::string text;
    std::vector<std::string> images;
};

bool isImage(const std::filesystem::path& path);
Message read(std::string prompt, const std::vector<std::filesystem::path>& paths);
}
