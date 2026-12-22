#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace webxr_output {
struct Action {
    enum class Kind { Save, Open, MakeDirectory } kind;
    std::string name;
    std::string text;
};

class Reply {
public:
    using Display = std::function<void(std::string)>;
    explicit Reply(Display display, bool showCode = false);
    void append(std::string_view chunk);
    std::vector<Action> finish(bool completed);
    bool hasIncompleteFile() const { return !filename_.empty(); }
    bool hasInvalidFileCommand() const { return invalidFileCommand_; }

private:
    void line(std::string_view text);

    Display display_;
    bool showCode_;
    bool invalidFileCommand_ = false;
    std::string pending_;
    std::size_t fenceLength_ = 0;
    char fenceChar_ = 0;
    std::string filename_;
    std::string body_;
    std::vector<Action> actions_;
};

std::optional<Action> command(std::string_view line);
std::string pathForLog(std::string_view path);
std::filesystem::path relativePath(const std::filesystem::path& root, std::string_view name);
std::filesystem::path filename(std::string_view name);
void makeDirectories(const std::filesystem::path& root, const std::filesystem::path& relative);
bool entryExists(const std::filesystem::path& root, const std::filesystem::path& file);
std::filesystem::path availableName(const std::filesystem::path& root, const std::filesystem::path& file);
bool save(const std::filesystem::path& root, const std::filesystem::path& file,
          std::string_view text, bool overwrite = false);
struct HtmlFileNotFound : std::runtime_error {
    HtmlFileNotFound() : std::runtime_error("HTML file not found in the WebXR folder") {}
};

std::wstring htmlUrlPath(const std::filesystem::path& root, const std::filesystem::path& relative);
}
