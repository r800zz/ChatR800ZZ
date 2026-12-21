#define NOMINMAX
#include "browser_audio.hpp"
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl.h>
#include <algorithm>
#include <chrono>

namespace browser_preview {
namespace {
using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::FtmBase;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

constexpr DWORD sampleRate = 44100;
constexpr WORD blockSize = 4;
constexpr size_t chunkBytes = sampleRate / 50 * blockSize;

struct Event {
    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ~Event() { if (handle) CloseHandle(handle); }
};

class Activation final
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, FtmBase, IActivateAudioInterfaceCompletionHandler> {
public:
    Event completed;
    ComPtr<IAudioClient> client;
    HRESULT result = E_FAIL;

    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* operation) override {
        HRESULT status = E_FAIL;
        ComPtr<IUnknown> activated;
        result = operation->GetActivateResult(&status, &activated);
        if (SUCCEEDED(result)) result = status;
        if (SUCCEEDED(result)) result = activated.As(&client);
        SetEvent(completed.handle);
        return S_OK;
    }
};
}

BrowserAudio::~BrowserAudio() {
    stop();
    if (stopEvent_) CloseHandle(stopEvent_);
}

void BrowserAudio::start(DWORD browserProcess) {
    if (!browserProcess || stopEvent_) return;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stopEvent_) return;
    captureThread_ = std::thread([this, browserProcess] {
        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(apartment)) {
            try { capture(browserProcess); } catch (const std::exception&) {}
            CoUninitialize();
        }
        {
            std::lock_guard lock(mutex_);
            ready_ = false;
            finished_ = true;
        }
        updated_.notify_all();
    });
}

void BrowserAudio::stop() {
    if (stopEvent_) SetEvent(stopEvent_);
    {
        std::lock_guard lock(mutex_);
        ready_ = false;
        finished_ = true;
    }
    updated_.notify_all();
    if (captureThread_.joinable()) captureThread_.join();
}

bool BrowserAudio::ready() {
    std::lock_guard lock(mutex_);
    return ready_;
}

bool BrowserAudio::read(uint64_t& cursor, std::string& pcm, const std::atomic<bool>& stopping) {
    std::unique_lock lock(mutex_);
    if (!cursor) cursor = next_;
    updated_.wait_for(lock, std::chrono::seconds(1), [&] {
        return finished_ || stopping || cursor < next_;
    });
    if (finished_ || stopping) return false;
    if (cursor < next_) {
        const auto first = next_ - audio_.size();
        cursor = std::max(cursor, first);
        pcm = audio_[static_cast<size_t>(cursor++ - first)];
    } else pcm.clear();
    return true;
}

void BrowserAudio::publish(std::string chunk) {
    {
        std::lock_guard lock(mutex_);
        audio_.push_back(std::move(chunk));
        ++next_;
        if (audio_.size() > 6) audio_.pop_front();
    }
    updated_.notify_all();
}

bool BrowserAudio::capture(DWORD browserProcess) {
    const auto activation = Make<Activation>();
    if (!activation || !activation->completed.handle) return false;
    AUDIOCLIENT_ACTIVATION_PARAMS parameters{};
    parameters.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    parameters.ProcessLoopbackParams.TargetProcessId = browserProcess;
    parameters.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT property{};
    property.vt = VT_BLOB;
    property.blob.cbSize = sizeof(parameters);
    property.blob.pBlobData = reinterpret_cast<BYTE*>(&parameters);
    ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
    if (FAILED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient),
        &property, activation.Get(), &operation))) return false;
    HANDLE activationEvents[]{stopEvent_, activation->completed.handle};
    if (WaitForMultipleObjects(2, activationEvents, FALSE, 5000) != WAIT_OBJECT_0 + 1 ||
        FAILED(activation->result) || !activation->client) return false;

    const auto& client = activation->client;
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = sampleRate;
    format.nAvgBytesPerSec = sampleRate * blockSize;
    format.nBlockAlign = blockSize;
    format.wBitsPerSample = 16;
    const DWORD flags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                        AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr))) return false;
    Event samples;
    ComPtr<IAudioCaptureClient> input;
    if (!samples.handle || FAILED(client->SetEventHandle(samples.handle)) ||
        FAILED(client->GetService(IID_PPV_ARGS(&input))) || FAILED(client->Start())) return false;
    {
        std::lock_guard lock(mutex_);
        ready_ = !finished_;
    }

    // Each wire frame is 20 ms of little-endian, interleaved stereo PCM.
    std::string pending;
    HANDLE events[]{stopEvent_, samples.handle};
    while (WaitForMultipleObjects(2, events, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        UINT32 frames = 0;
        while (SUCCEEDED(input->GetNextPacketSize(&frames)) && frames) {
            BYTE* bytes = nullptr;
            DWORD status = 0;
            if (FAILED(input->GetBuffer(&bytes, &frames, &status, nullptr, nullptr))) break;
            const auto size = static_cast<size_t>(frames) * blockSize;
            if (status & AUDCLNT_BUFFERFLAGS_SILENT) pending.append(size, '\0');
            else pending.append(reinterpret_cast<const char*>(bytes), size);
            if (FAILED(input->ReleaseBuffer(frames))) break;
            while (pending.size() >= chunkBytes) {
                publish(pending.substr(0, chunkBytes));
                pending.erase(0, chunkBytes);
            }
        }
    }
    client->Stop();
    return true;
}
}
