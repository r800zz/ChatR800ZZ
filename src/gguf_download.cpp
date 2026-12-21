#define NOMINMAX
#include "gguf_download.hpp"
#include "gguf_catalog.hpp"

#include <bcrypt.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <winhttp.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cwchar>
#include <exception>
#include <iomanip>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
namespace fs = std::filesystem;

struct Model {
    const wchar_t* title;
    const wchar_t* publisher;
    const wchar_t* parameters;
    const wchar_t* purpose;
    const wchar_t* filename;
    const wchar_t* downloadPath;
    std::uint64_t bytes;
    const char* sha256;
};

constexpr Model models[] = {
    {L"Qwen2.5 1.5B Instruct - Q4_K_M", L"Qwen", L"1.54B", L"General chat",
     L"qwen2.5-1.5b-instruct-q4_k_m.gguf",
     L"/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/main/qwen2.5-1.5b-instruct-q4_k_m.gguf",
     1117320736ULL, "6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e"},
    {L"Qwen3 4B Instruct 2507 - Q4_K_M", L"unsloth", L"4.0B", L"General chat, non-thinking",
     L"Qwen3-4B-Instruct-2507-Q4_K_M.gguf",
     L"/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/a06e946bb6b655725eafa393f4a9745d460374c9/Qwen3-4B-Instruct-2507-Q4_K_M.gguf",
     2497281120ULL, "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597"},
    {L"Qwen2.5 7B Instruct - Q4_K_M", L"bartowski", L"7.61B", L"General chat",
     L"Qwen2.5-7B-Instruct-Q4_K_M.gguf",
     L"/bartowski/Qwen2.5-7B-Instruct-GGUF/resolve/main/Qwen2.5-7B-Instruct-Q4_K_M.gguf",
     4683074240ULL, "65b8fcd92af6b4fefa935c625d1ac27ea29dcb6ee14589c55a8f115ceaaa1423"},
    {L"Qwen2.5 Coder 7B Instruct - Q4_K_M", L"bartowski", L"7.61B", L"Coding",
     L"Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf",
     L"/bartowski/Qwen2.5-Coder-7B-Instruct-GGUF/resolve/main/Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf",
     4683074336ULL, "1664fccab734674a50763490a8c6931b70e3f2f8ec10031b54806d30e5f956b6"},
    {L"Qwen3 8B - Q4_K_M", L"lm-kit", L"8.2B", L"General chat and thinking",
     L"Qwen3-8B-Q4_K_M.gguf",
     L"/lm-kit/qwen-3-8b-instruct-gguf/resolve/main/Qwen3-8B-Q4_K_M.gguf",
     5027783968ULL, "b9059e3978453f50a8e9e45a825243abdb8739b2f4623e541fd5a392d9672c0f"},
    {L"Qwen3 14B - Q4_K_M", L"Qwen", L"14.8B", L"General chat and thinking",
     L"Qwen3-14B-Q4_K_M.gguf",
     L"/Qwen/Qwen3-14B-GGUF/resolve/main/Qwen3-14B-Q4_K_M.gguf",
     9001752960ULL, "500a8806e85ee9c83f3ae08420295592451379b4f8cf2d0f41c15dffeb6b81f0"},
    {L"Qwen3 14B - Q5_K_M", L"Qwen", L"14.8B", L"General chat and thinking",
     L"Qwen3-14B-Q5_K_M.gguf",
     L"/Qwen/Qwen3-14B-GGUF/resolve/main/Qwen3-14B-Q5_K_M.gguf",
     10514569568ULL, "e7c9aba1129ca2936be9eca01419d9f86af40e08caa01230d5574b34d08e3e31"},
    {L"Qwen3 14B - Q6_K", L"Qwen", L"14.8B", L"General chat and thinking",
     L"Qwen3-14B-Q6_K.gguf",
     L"/Qwen/Qwen3-14B-GGUF/resolve/main/Qwen3-14B-Q6_K.gguf",
     12121937248ULL, "ec1f1d1421d7636a23e17645cac6fda39ee4b5f1f11e42eb09238089705ef699"},
};

std::runtime_error winError(const char* operation) {
    return std::runtime_error(std::string(operation) + " (Windows error " + std::to_string(GetLastError()) + ")");
}

struct HttpHandle {
    HINTERNET value;
    ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
};

struct FileHandle {
    HANDLE value;
    ~FileHandle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

class Sha256 {
    BCRYPT_ALG_HANDLE algorithm_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
public:
    Sha256() = default;
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    ~Sha256() {
        if (hash_) BCryptDestroyHash(hash_);
        if (algorithm_) BCryptCloseAlgorithmProvider(algorithm_, 0);
    }
    void start() {
        if (BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
            BCryptCreateHash(algorithm_, &hash_, nullptr, 0, nullptr, 0, 0) < 0)
            throw std::runtime_error("Cannot initialize SHA-256 verification");
    }
    void add(BYTE* data, DWORD size) {
        if (BCryptHashData(hash_, data, size, 0) < 0)
            throw std::runtime_error("Cannot calculate model SHA-256");
    }
    bool matches(const char* expected) {
        std::array<BYTE, 32> digest{};
        if (BCryptFinishHash(hash_, digest.data(), static_cast<ULONG>(digest.size()), 0) < 0)
            throw std::runtime_error("Cannot finish model SHA-256");
        constexpr char hex[] = "0123456789abcdef";
        std::string actual;
        for (BYTE value : digest) {
            actual += hex[value >> 4];
            actual += hex[value & 15];
        }
        return actual == expected;
    }
};

struct Transfer {
    const Model& model;
    fs::path destination;
    std::atomic<bool> cancel{false};
    std::atomic<bool> done{false};
    std::atomic<bool> checkingExisting{false};
    std::atomic<std::uint64_t> bytesRead{0};
    std::exception_ptr error;
};

void countBytes(Transfer& transfer, DWORD bytes) {
    const auto total = transfer.bytesRead.load() + bytes;
    if (total > transfer.model.bytes) throw std::runtime_error("GGUF file is larger than expected");
    transfer.bytesRead.store(total);
}

void verifyExisting(Transfer& transfer) {
    transfer.checkingExisting = true;
    if (!fs::is_regular_file(transfer.destination) || fs::file_size(transfer.destination) != transfer.model.bytes)
        throw std::runtime_error("A different file already exists with this name. Choose another folder.");
    FileHandle file{CreateFileW(transfer.destination.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
    if (file.value == INVALID_HANDLE_VALUE) throw winError("Cannot open the existing GGUF");
    Sha256 sha;
    sha.start();
    std::vector<BYTE> buffer(1024 * 1024);
    while (!transfer.cancel) {
        DWORD count = 0;
        if (!ReadFile(file.value, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
            throw winError("Cannot read the existing GGUF");
        if (!count) break;
        countBytes(transfer, count);
        sha.add(buffer.data(), count);
    }
    if (!transfer.cancel && (transfer.bytesRead != transfer.model.bytes || !sha.matches(transfer.model.sha256)))
        throw std::runtime_error("The existing GGUF does not match this download. Choose another folder.");
}

void download(Transfer& transfer) {
    if (transfer.cancel) return;
    if (fs::exists(transfer.destination)) {
        verifyExisting(transfer);
        return;
    }
    fs::create_directories(transfer.destination.parent_path());
    if (fs::space(transfer.destination.parent_path()).available < transfer.model.bytes)
        throw std::runtime_error("There is not enough free space for this GGUF");

    HttpHandle session{WinHttpOpen(L"ChatR800ZZ", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 5000, 5000, 15000, 10000))
        throw winError("Cannot initialize GGUF download");
    HttpHandle connection{WinHttpConnect(session.value, L"huggingface.co", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value) throw winError("Cannot connect to Hugging Face");
    HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", transfer.model.downloadPath, nullptr,
                                          WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE)};
    if (!request.value) throw winError("Cannot open GGUF download request");
    DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
        !WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.value, nullptr)) throw winError("GGUF download failed");
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
        throw winError("Cannot read the GGUF download status");
    if (status != 200) throw std::runtime_error("GGUF download returned HTTP " + std::to_string(status));
    if (transfer.cancel) return;

    GUID id{};
    wchar_t suffix[40]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, suffix, static_cast<int>(std::size(suffix))))
        throw std::runtime_error("Cannot create a temporary GGUF filename");
    auto temporary = transfer.destination;
    temporary += std::wstring(L".part-") + suffix;
    struct Cleanup {
        const fs::path& path;
        bool active = false;
        ~Cleanup() { if (active) DeleteFileW(path.c_str()); }
    } cleanup{temporary};
    {
        FileHandle file{CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                   FILE_ATTRIBUTE_NORMAL, nullptr)};
        if (file.value == INVALID_HANDLE_VALUE) throw winError("Cannot create the GGUF file");
        cleanup.active = true;
        Sha256 sha;
        sha.start();
        std::vector<BYTE> buffer(1024 * 1024);
        while (!transfer.cancel) {
            DWORD count = 0, written = 0;
            if (!WinHttpReadData(request.value, buffer.data(), static_cast<DWORD>(buffer.size()), &count))
                throw winError("GGUF download was interrupted");
            if (!count) break;
            countBytes(transfer, count);
            sha.add(buffer.data(), count);
            if (!WriteFile(file.value, buffer.data(), count, &written, nullptr) || written != count)
                throw winError("Cannot write the GGUF file");
        }
        if (transfer.cancel) return;
        if (transfer.bytesRead != transfer.model.bytes || !sha.matches(transfer.model.sha256))
            throw std::runtime_error("Downloaded GGUF failed size or SHA-256 verification");
        if (!FlushFileBuffers(file.value)) throw winError("Cannot save the GGUF file");
    }
    if (transfer.cancel) return;
    if (!MoveFileExW(temporary.c_str(), transfer.destination.c_str(), MOVEFILE_WRITE_THROUGH))
        throw winError("Cannot publish the completed GGUF file");
    cleanup.active = false;
}

HRESULT CALLBACK transferDialog(HWND dialog, UINT message, WPARAM button, LPARAM, LONG_PTR state) {
    auto& transfer = *reinterpret_cast<Transfer*>(state);
    if (message == TDN_CREATED) {
        SendMessageW(dialog, TDM_SET_PROGRESS_BAR_RANGE, 0, MAKELPARAM(0, 1000));
    } else if (message == TDN_BUTTON_CLICKED && button == IDCANCEL && !transfer.done) {
        transfer.cancel = true;
        SendMessageW(dialog, TDM_ENABLE_BUTTON, IDCANCEL, FALSE);
        return S_FALSE;
    } else if (message == TDN_TIMER) {
        if (transfer.done) {
            SendMessageW(dialog, TDM_ENABLE_BUTTON, IDCANCEL, TRUE);
            SendMessageW(dialog, TDM_CLICK_BUTTON, IDCANCEL, 0);
        } else {
            const auto bytes = transfer.bytesRead.load();
            SendMessageW(dialog, TDM_SET_PROGRESS_BAR_POS, static_cast<WPARAM>(bytes * 1000 / transfer.model.bytes), 0);
            wchar_t detail[128]{};
            swprintf_s(detail, L"%ls  %.0f / %.0f MB",
                       transfer.cancel ? L"Canceling..." : (transfer.checkingExisting ? L"Verifying" : L"Downloading"),
                       static_cast<double>(bytes) / 1000000.0, static_cast<double>(transfer.model.bytes) / 1000000.0);
            SendMessageW(dialog, TDM_SET_ELEMENT_TEXT, TDE_CONTENT, reinterpret_cast<LPARAM>(detail));
        }
    }
    return S_OK;
}

bool showTransfer(HWND owner, Transfer& transfer) {
    TASKDIALOGCONFIG config{};
    config.cbSize = sizeof(config);
    config.hwndParent = owner;
    config.pszWindowTitle = L"Download GGUF";
    config.pszMainInstruction = transfer.model.title;
    config.pszContent = L"Preparing...";
    config.dwFlags = TDF_SHOW_PROGRESS_BAR | TDF_CALLBACK_TIMER | TDF_POSITION_RELATIVE_TO_WINDOW;
    config.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    config.pfCallback = transferDialog;
    config.lpCallbackData = reinterpret_cast<LONG_PTR>(&transfer);
    std::thread worker([&] {
        try { download(transfer); }
        catch (...) { transfer.error = std::current_exception(); }
        transfer.done = true;
    });
    const HRESULT result = TaskDialogIndirect(&config, nullptr, nullptr, nullptr);
    if (!transfer.done) transfer.cancel = true;
    worker.join();
    if (FAILED(result)) throw std::runtime_error("Cannot open the GGUF download progress window");
    if (transfer.cancel) return false;
    if (transfer.error) std::rethrow_exception(transfer.error);
    return true;
}

std::optional<fs::path> chooseFolder(HWND owner, const fs::path& folder) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(init)) throw std::runtime_error("Cannot initialize the folder picker");
    struct ComScope { ~ComScope() { CoUninitialize(); } } com;
    Microsoft::WRL::ComPtr<IFileDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        throw std::runtime_error("Cannot open the folder picker");
    if (FAILED(dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST)))
        throw std::runtime_error("Cannot configure the folder picker");
    dialog->SetTitle(L"Choose a GGUF folder");
    Microsoft::WRL::ComPtr<IShellItem> initial;
    if (SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&initial))))
        dialog->SetFolder(initial.Get());
    const HRESULT result = dialog->Show(owner);
    if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    Microsoft::WRL::ComPtr<IShellItem> selected;
    if (FAILED(result) || FAILED(dialog->GetResult(&selected)))
        throw std::runtime_error("Cannot get the selected GGUF folder");
    PWSTR name = nullptr;
    if (FAILED(selected->GetDisplayName(SIGDN_FILESYSPATH, &name)))
        throw std::runtime_error("Cannot get the GGUF folder path");
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(name, CoTaskMemFree);
    return fs::path(path.get());
}
}

std::optional<std::filesystem::path> selectGgufDownload(HWND owner, std::filesystem::path folder) {
    constexpr int firstModel = 100;
    constexpr int folderButton = 200;
    constexpr int catalogButton = 201;
    for (;;) {
        std::array<std::wstring, std::size(models)> labels;
        std::array<TASKDIALOG_BUTTON, std::size(models) + 2> buttons{};
        buttons.front() = {catalogButton, L"Search Hugging Face...\nFind public GGUF models by keyword or repository"};
        for (size_t index = 0; index < std::size(models); ++index) {
            const auto& model = models[index];
            std::wostringstream label;
            label << model.title << L" (" << std::fixed << std::setprecision(2)
                  << static_cast<double>(model.bytes) / 1000000000.0 << L" GB)";
            if (fs::exists(folder / model.filename)) label << L" - Verify and use";
            label << L'\n' << L"Publisher: " << model.publisher << L" | "
                  << model.parameters << L" parameters | " << model.purpose;
            labels[index] = label.str();
            buttons[index + 1] = {firstModel + static_cast<int>(index), labels[index].c_str()};
        }
        buttons.back() = {folderButton, L"Choose folder..."};
        const auto destination = L"Save to: " + folder.wstring();
        TASKDIALOGCONFIG config{};
        config.cbSize = sizeof(config);
        config.hwndParent = owner;
        config.pszWindowTitle = L"Download GGUF";
        config.pszMainInstruction = L"Choose a recommended GGUF model or search";
        config.pszContent = destination.c_str();
        config.dwFlags = TDF_USE_COMMAND_LINKS | TDF_POSITION_RELATIVE_TO_WINDOW;
        config.dwCommonButtons = TDCBF_CANCEL_BUTTON;
        config.cButtons = static_cast<UINT>(buttons.size());
        config.pButtons = buttons.data();
        config.nDefaultButton = IDCANCEL;
        int selected = IDCANCEL;
        if (FAILED(TaskDialogIndirect(&config, &selected, nullptr, nullptr)))
            throw std::runtime_error("Cannot open the GGUF download list");
        if (selected == catalogButton) {
            if (auto file = chooseHubGguf(owner,folder)) {
                const Model model{file->filename.c_str(), L"", L"", L"", file->filename.c_str(),
                                  file->downloadPath.c_str(), file->bytes, file->sha256.c_str()};
                Transfer transfer{model,folder / model.filename};
                if (showTransfer(owner,transfer)) return transfer.destination;
            }
        } else if (selected == folderButton) {
            if (auto chosen = chooseFolder(owner, folder)) folder = std::move(*chosen);
        } else if (selected >= firstModel && selected < firstModel + static_cast<int>(std::size(models))) {
            const auto& model = models[selected - firstModel];
            Transfer transfer{model, folder / model.filename};
            if (showTransfer(owner, transfer)) return transfer.destination;
        } else {
            return std::nullopt;
        }
    }
}
