#pragma once
// 20261129 - Resident local llama.cpp OpenVINO worker; no Python or remote API.
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <utility>
class LlamaBackend {
    struct Impl;
    std::unique_ptr<Impl> p;
public:
    using Turns = std::vector<std::pair<std::string,std::string>>;
    using Publish = std::function<void(std::string)>;
    LlamaBackend(const std::filesystem::path& model, const std::wstring& device,
                 int context, int reserve, const std::atomic<bool>& stop);
    ~LlamaBackend();
    bool alive() const;
    // 20261129 - Discover optional GPU runtimes without loading their DLLs into OVChat.
    using DeviceList = std::vector<std::pair<std::wstring,std::wstring>>;
    static DeviceList gpuDevices(const std::wstring& backend);
    // 20261129 - Independent external API request on the resident server.
    std::string apiChat(const std::string& requestJson, int promptLimit, const std::atomic<bool>& stop,
                        const Publish& event, const Publish& log);
    std::string generate(const std::string& system, Turns& turns, const std::string& prompt,
                         int promptLimit, int tokens, const std::atomic<bool>& stop, const Publish& publish);
};
