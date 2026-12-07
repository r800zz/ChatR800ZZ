#pragma once

#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace browser_preview {

class BrowserAudio {
public:
    BrowserAudio() = default;
    ~BrowserAudio();
    BrowserAudio(const BrowserAudio&) = delete;
    BrowserAudio& operator=(const BrowserAudio&) = delete;

    void start(DWORD browserProcess);
    void stop();
    bool ready();
    bool read(uint64_t& cursor, std::string& pcm, const std::atomic<bool>& stopping);

private:
    bool capture(DWORD browserProcess);
    void publish(std::string chunk);

    HANDLE stopEvent_ = nullptr;
    std::thread captureThread_;
    std::mutex mutex_;
    std::condition_variable updated_;
    std::deque<std::string> audio_;
    uint64_t next_ = 1;
    bool ready_ = false;
    bool finished_ = false;
};

}
