#pragma once
// 20261129 - Resident local llama.cpp OpenVINO worker; no Python or remote API.
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <utility>
class LlamaBackend {
    struct Impl;
    std::unique_ptr<Impl> p;
public:
    struct Turn {
        std::string user;
        std::string assistant;
        std::vector<std::string> images;
    };
    using Turns = std::vector<Turn>;
    using Publish = std::function<void(std::string)>;
    struct Generation {
        std::string text;
        bool outputLimitReached = false;
        std::optional<std::size_t> outputTokens;
    };
    LlamaBackend(const std::filesystem::path& model, const std::wstring& device,
                 int context, int reserve, const std::atomic<bool>& stop);
    ~LlamaBackend();
    bool alive() const;
    bool supportsImages() const;
    bool supportsThinkingToggle() const;
    // 20261129 - Discover optional GPU runtimes without loading their DLLs into OVChat.
    using DeviceList = std::vector<std::pair<std::wstring,std::wstring>>;
    static DeviceList gpuDevices(const std::wstring& backend);
    // 20261129 - Independent external API request on the resident server.
    std::string apiChat(const std::string& requestJson, int promptLimit, bool thinking, const std::atomic<bool>& stop,
                        const Publish& event, const Publish& log);
    Generation generate(const std::string& system, Turns& turns, const std::string& prompt,
                        const std::vector<std::string>& images, int promptLimit, int tokens,
                        bool thinking, const std::atomic<bool>& stop,
                        const Publish& publish, const Publish& publishAnswer,
                        const std::function<void()>& onOutput);
};
