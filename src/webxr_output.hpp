#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace webxr_output {
inline constexpr std::string_view runPrefix = "!z_https_run ";
inline constexpr std::string_view mkdirPrefix = "!z_mkdi_ad ";

struct Action {
    enum class Kind { Save, Open, MakeDirectory } kind;
    std::string name;
    std::string text;
};

class Reply {
public:
    using Display = std::function<void(std::string)>;
    explicit Reply(Display display);
    void append(std::string_view chunk);
    std::vector<Action> finish(bool completed);

private:
    void line(std::string_view text);

    Display display_;
    std::string pending_;
    std::size_t fenceLength_ = 0;
    char fenceChar_ = 0;
    std::string filename_;
    std::string body_;
    std::vector<Action> actions_;
};

std::optional<Action> command(std::string_view line);
std::filesystem::path relativePath(const std::filesystem::path& root, std::string_view name);
std::filesystem::path filename(std::string_view name);
void makeDirectories(const std::filesystem::path& root, const std::filesystem::path& relative);
bool entryExists(const std::filesystem::path& root, const std::filesystem::path& file);
std::filesystem::path availableName(const std::filesystem::path& root, const std::filesystem::path& file);
bool save(const std::filesystem::path& root, const std::filesystem::path& file,
          std::string_view text, bool overwrite = false);
std::wstring htmlUrlPath(const std::filesystem::path& root, const std::filesystem::path& relative);
}
