#pragma once
#include <filesystem>
#include <string>

namespace ovapi {
class Response;
void serveWebXrFile(const std::filesystem::path& root, const std::string& target,
                    const std::string& range, Response& response);
}
