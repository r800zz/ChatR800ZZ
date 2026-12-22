#define NOMINMAX
#include "gguf_download.hpp"
#include "gguf_catalog.hpp"
#include "resource.h"

#include <bcrypt.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <winhttp.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cwchar>
#include <exception>
#include <iomanip>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
namespace fs = std::filesystem;

struct GgufFile {
    const wchar_t* filename;
    const wchar_t* downloadPath;
    std::uint64_t bytes;
    const char* sha256;
};

struct Model {
    const wchar_t* title;
    const wchar_t* publisher;
    const wchar_t* parameters;
    const wchar_t* purpose;
    GgufFile firstFile;
    std::initializer_list<GgufFile> companionFiles = std::initializer_list<GgufFile>();

    constexpr std::uint64_t totalBytes() const {
        auto bytes = firstFile.bytes;
        for (const auto& file : companionFiles) bytes += file.bytes;
        return bytes;
    }
};

constexpr std::initializer_list<GgufFile> qwen4CompanionFiles = {
    {L"Qwen4-35B-A3B-Q4_K_M-00002-of-00003.gguf",
     L"/ggml-org/Qwen4-35B-A3B-GGUF/resolve/3491e7cd686ae33d406931faf76db98fc6cb9c06/Qwen4-35B-A3B-Q4_K_M-00002-of-00003.gguf",
     27989660224ULL, "5adee87dac6970b651dae0221d822f8ffbe99f3dbd49b9f654c750ae091a0634"},
    {L"Qwen4-35B-A3B-Q4_K_M-00003-of-00003.gguf",
     L"/ggml-org/Qwen4-35B-A3B-GGUF/resolve/3491e7cd686ae33d406931faf76db98fc6cb9c06/Qwen4-35B-A3B-Q4_K_M-00003-of-00003.gguf",
     4897230240ULL, "70d8ede707bb6c36bdd91c3d728b76378e61a991177cdcc7b65bee70dde5f5e7"},
};

constexpr Model models[] = {
    {L"Qwen2.5 1.5B Instruct - Q4_K_M", L"Qwen", L"1.54B", L"General chat",
     {L"qwen2.5-1.5b-instruct-q4_k_m.gguf",
      L"/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/main/qwen2.5-1.5b-instruct-q4_k_m.gguf",
      1117320736ULL, "6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e"}},
    {L"Qwen3 4B Instruct 2507 - Q4_K_M", L"unsloth", L"4.0B", L"General chat, non-thinking",
     {L"Qwen3-4B-Instruct-2507-Q4_K_M.gguf",
      L"/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/a06e946bb6b655725eafa393f4a9745d460374c9/Qwen3-4B-Instruct-2507-Q4_K_M.gguf",
      2497281120ULL, "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597"}},
    {L"Qwen2.5 7B Instruct - Q4_K_M", L"bartowski", L"7.61B", L"General chat",
     {L"Qwen2.5-7B-Instruct-Q4_K_M.gguf",
      L"/bartowski/Qwen2.5-7B-Instruct-GGUF/resolve/main/Qwen2.5-7B-Instruct-Q4_K_M.gguf",
      4683074240ULL, "65b8fcd92af6b4fefa935c625d1ac27ea29dcb6ee14589c55a8f115ceaaa1423"}},
    {L"Qwen2.5 Coder 7B Instruct - Q4_K_M", L"bartowski", L"7.61B", L"Coding",
     {L"Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf",
      L"/bartowski/Qwen2.5-Coder-7B-Instruct-GGUF/resolve/main/Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf",
      4683074336ULL, "1664fccab734674a50763490a8c6931b70e3f2f8ec10031b54806d30e5f956b6"}},
    {L"Qwen3 8B - Q4_K_M", L"lm-kit", L"8.2B", L"General chat and thinking",
     {L"Qwen3-8B-Q4_K_M.gguf",
      L"/lm-kit/qwen-3-8b-instruct-gguf/resolve/main/Qwen3-8B-Q4_K_M.gguf",
      5027783968ULL, "b9059e3978453f50a8e9e45a825243abdb8739b2f4623e541fd5a392d9672c0f"}},
    {L"Qwen3 14B - Q4_K_M", L"Qwen", L"14.8B", L"General chat and thinking",
     {L"Qwen3-14B-Q4_K_M.gguf",
      L"/Qwen/Qwen3-14B-GGUF/resolve/main/Qwen3-14B-Q4_K_M.gguf",
      9001752960ULL, "500a8806e85ee9c83f3ae08420295592451379b4f8cf2d0f41c15dffeb6b81f0"}},
    {L"Qwen3 14B - Q5_K_M", L"Qwen", L"14.8B", L"General chat and thinking",
     {L"Qwen3-14B-Q5_K_M.gguf",
      L"/Qwen/Qwen3-14B-GGUF/resolve/main/Qwen3-14B-Q5_K_M.gguf",
      10514569568ULL, "e7c9aba1129ca2936be9eca01419d9f86af40e08caa01230d5574b34d08e3e31"}},
    {L"Qwen3 14B - Q6_K", L"Qwen", L"14.8B", L"General chat and thinking",
     {L"Qwen3-14B-Q6_K.gguf",
      L"/Qwen/Qwen3-14B-GGUF/resolve/main/Qwen3-14B-Q6_K.gguf",
      12121937248ULL, "ec1f1d1421d7636a23e17645cac6fda39ee4b5f1f11e42eb09238089705ef699"}},
    {L"Qwen3.8-27B - UD-Q4_K_M", L"unsloth", L"27B", L"General chat and thinking",
     {L"Qwen3.8-27B-UD-Q4_K_M.gguf",
      L"/unsloth/Qwen3.8-27B-GGUF/resolve/4af51b3542f775b0a8e4b310bfb3f17e01c306c9/Qwen3.8-27B-UD-Q4_K_M.gguf",
      16564259744ULL, "1bce504dfecd84153666928a41d8a66706f0158d3a317bc5196b72819d7dc529"}},
    {L"Qwen3.6-35B-A3B - Q4_K_M", L"ggml-org", L"35B (3B active)", L"General chat and thinking",
     {L"Qwen3.6-35B-A3B-Q4_K_M.gguf",
      L"/ggml-org/Qwen3.6-35B-A3B-GGUF/resolve/52f9f9b8052fb9c8b69bba4a95eda0f319ac3d2a/Qwen3.6-35B-A3B-Q4_K_M.gguf",
      20542732576ULL, "f4ffe03c9139e6a905a5d346f77d9fabdd179367c3280dfd005d1e75ca5ed8c8"}},
    {L"Qwen4-35B-A3B - Q4_K_M", L"ggml-org", L"35B (3B active)", L"General chat and thinking",
     {L"Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf",
      L"/ggml-org/Qwen4-35B-A3B-GGUF/resolve/3491e7cd686ae33d406931faf76db98fc6cb9c06/Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf",
      10948032ULL, "3541f3a49fa532033534566924d059f408365636fb0bb7e43743e3a1868e972c"}, qwen4CompanionFiles},
    {L"Qwen3-Coder-Next - Q4_K_M", L"lmstudio-community", L"80B (3B active)", L"Coding",
     {L"Qwen3-Coder-Next-Q4_K_M.gguf",
      L"/lmstudio-community/Qwen3-Coder-Next-GGUF/resolve/5da348a0eba5fb3744e6c6a336ebe2868737d9b3/Qwen3-Coder-Next-Q4_K_M.gguf",
      48487031968ULL, "45a41e10dcf61d287ebd6ce52e25be11e3e65aff40c6d6d758186eddea1a9e96"}},
};

constexpr bool recommendationsAreSorted() {
    for (size_t index = 1; index < std::size(models); ++index) {
        if (models[index - 1].totalBytes() > models[index].totalBytes()) return false;
    }
    return true;
}

static_assert(recommendationsAreSorted());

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
    fs::path folder;
    std::atomic<bool> cancel{false};
    std::atomic<bool> done{false};
    std::atomic<bool> checkingExisting{false};
    std::atomic<std::uint64_t> bytesRead{0};
    std::exception_ptr error;
};

void countBytes(Transfer& transfer, std::uint64_t fileEnd, DWORD bytes) {
    const auto total = transfer.bytesRead.load() + bytes;
    if (total > fileEnd) throw std::runtime_error("GGUF file is larger than expected");
    transfer.bytesRead.store(total);
}

void verifyExisting(Transfer& transfer, const GgufFile& gguf, const fs::path& destination,
                    std::uint64_t fileEnd) {
    if (!fs::is_regular_file(destination) || fs::file_size(destination) != gguf.bytes)
        throw std::runtime_error("A different file already exists with this name. Choose another folder.");
    FileHandle file{CreateFileW(destination.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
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
        countBytes(transfer, fileEnd, count);
        sha.add(buffer.data(), count);
    }
    if (!transfer.cancel && (transfer.bytesRead != fileEnd || !sha.matches(gguf.sha256)))
        throw std::runtime_error("The existing GGUF does not match this download. Choose another folder.");
}

void transferFile(Transfer& transfer, const GgufFile& gguf) {
    if (transfer.cancel) return;
    const auto destination = transfer.folder / gguf.filename;
    const auto fileEnd = transfer.bytesRead.load() + gguf.bytes;
    transfer.checkingExisting = fs::exists(destination);
    if (transfer.checkingExisting) {
        verifyExisting(transfer, gguf, destination, fileEnd);
        return;
    }
    if (fs::space(transfer.folder).available < gguf.bytes)
        throw std::runtime_error("There is not enough free space for this GGUF");

    HttpHandle session{WinHttpOpen(L"ChatR800ZZ", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 5000, 5000, 15000, 10000))
        throw winError("Cannot initialize GGUF download");
    HttpHandle connection{WinHttpConnect(session.value, L"huggingface.co", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value) throw winError("Cannot connect to Hugging Face");
    HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", gguf.downloadPath, nullptr,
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
    auto temporary = destination;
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
            countBytes(transfer, fileEnd, count);
            sha.add(buffer.data(), count);
            if (!WriteFile(file.value, buffer.data(), count, &written, nullptr) || written != count)
                throw winError("Cannot write the GGUF file");
        }
        if (transfer.cancel) return;
        if (transfer.bytesRead != fileEnd || !sha.matches(gguf.sha256))
            throw std::runtime_error("Downloaded GGUF failed size or SHA-256 verification");
        if (!FlushFileBuffers(file.value)) throw winError("Cannot save the GGUF file");
    }
    if (transfer.cancel) return;
    if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH))
        throw winError("Cannot publish the completed GGUF file");
    cleanup.active = false;
}

void download(Transfer& transfer) {
    if (transfer.cancel) return;
    auto missingBytes = std::uint64_t{0};
    if (!fs::exists(transfer.folder / transfer.model.firstFile.filename))
        missingBytes += transfer.model.firstFile.bytes;
    for (const auto& file : transfer.model.companionFiles) {
        if (!fs::exists(transfer.folder / file.filename)) missingBytes += file.bytes;
    }
    if (missingBytes != 0) {
        fs::create_directories(transfer.folder);
        if (fs::space(transfer.folder).available < missingBytes)
            throw std::runtime_error("There is not enough free space for this GGUF model");
    }
    transferFile(transfer, transfer.model.firstFile);
    for (const auto& file : transfer.model.companionFiles) transferFile(transfer, file);
}

HRESULT CALLBACK transferDialog(HWND dialog, UINT message, WPARAM button, LPARAM, LONG_PTR state) {
    auto& transfer = *reinterpret_cast<Transfer*>(state);
    const auto totalBytes = transfer.model.totalBytes();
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
            SendMessageW(dialog, TDM_SET_PROGRESS_BAR_POS, static_cast<WPARAM>(bytes * 1000 / totalBytes), 0);
            wchar_t detail[128]{};
            swprintf_s(detail, L"%ls  %.0f / %.0f MB",
                       transfer.cancel ? L"Canceling..." : (transfer.checkingExisting ? L"Verifying" : L"Downloading"),
                       static_cast<double>(bytes) / 1000000.0, static_cast<double>(totalBytes) / 1000000.0);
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
struct RecommendationDialog {
    fs::path folder;
    int selected = -1;
    RECT bounds{};
    std::optional<HubGgufFile> hubFile;
    std::exception_ptr error;
};

void updateRecommendationDetails(HWND dialog) {
    const auto row = SendDlgItemMessageW(dialog, IDC_GGUF_RECOMMENDATIONS, LB_GETCURSEL, 0, 0);
    const bool selected = row >= 0 && static_cast<size_t>(row) < std::size(models);
    EnableWindow(GetDlgItem(dialog, IDOK), selected);
    if (!selected) {
        SetDlgItemTextW(dialog, IDC_GGUF_DETAILS, L"");
        return;
    }
    const auto& model = models[row];
    const auto details = std::wstring(L"Publisher: ") + model.publisher + L" | " +
        model.parameters + L" parameters | " + model.purpose;
    SetDlgItemTextW(dialog, IDC_GGUF_DETAILS, details.c_str());
}

void fillRecommendations(HWND dialog, const RecommendationDialog& state) {
    const auto list = GetDlgItem(dialog, IDC_GGUF_RECOMMENDATIONS);
    const auto top = SendMessageW(list, LB_GETTOPINDEX, 0, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    std::vector<std::wstring> labels;
    for (const auto& model : models) {
        std::wostringstream label;
        label << model.title << L" (" << std::fixed << std::setprecision(2)
              << static_cast<double>(model.totalBytes()) / 1000000000.0 << L" GB)";
        if (model.companionFiles.size() != 0)
            label << L" - " << model.companionFiles.size() + 1 << L" files";
        const bool hasAllFiles = fs::exists(state.folder / model.firstFile.filename)
            && std::all_of(model.companionFiles.begin(), model.companionFiles.end(),
                           [&](const GgufFile& file) { return fs::exists(state.folder / file.filename); });
        if (hasAllFiles) label << L" - Verify and use";
        labels.push_back(label.str());
        if (SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(labels.back().c_str())) < 0)
            throw std::runtime_error("Cannot add GGUF recommendation to the list");
    }
    if (const auto dc = GetDC(list)) {
        const auto font = reinterpret_cast<HFONT>(SendMessageW(list, WM_GETFONT, 0, 0));
        const auto previous = font ? SelectObject(dc, font) : nullptr;
        LONG extent = 0;
        for (const auto& label : labels) {
            SIZE size{};
            if (GetTextExtentPoint32W(dc, label.c_str(), static_cast<int>(label.size()), &size))
                extent = std::max(extent, size.cx);
        }
        if (previous) SelectObject(dc, previous);
        ReleaseDC(list, dc);
        SendMessageW(list, LB_SETHORIZONTALEXTENT, extent + 8, 0);
    }
    SendMessageW(list, LB_SETCURSEL, state.selected, 0);
    if (state.selected < 0) SendMessageW(list, LB_SETTOPINDEX, top, 0);
    SetDlgItemTextW(dialog, IDC_GGUF_DESTINATION, state.folder.c_str());
    updateRecommendationDetails(dialog);
}

constexpr UINT redrawRecommendations = RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN;

void layoutRecommendations(HWND dialog) {
    RECT client{};
    GetClientRect(dialog, &client);
    const auto units = [&](int x, int y) {
        RECT size{0, 0, x, y};
        MapDialogRect(dialog, &size);
        return POINT{size.right, size.bottom};
    };
    const auto spacing = units(8, 5);
    const int margin = spacing.x;
    const int gap = spacing.y;
    const int row = units(0, 15).y;
    const int listTop = units(0, 22).y;
    const int labelWidth = units(42, 0).x;
    const int searchWidth = units(100, 0).x;
    const int folderWidth = units(83, 0).x;
    const int downloadWidth = units(56, 0).x;
    const int cancelWidth = units(50, 0).x;
    const int right = client.right - margin;
    const int footer = client.bottom - gap - row;
    const int cancel = right - cancelWidth;
    const int download = cancel - margin - downloadWidth;
    const int folder = margin * 2 + searchWidth;
    const bool compact = folder + folderWidth + margin > download;
    const int searchRow = compact ? footer - gap - row : footer;
    const int destination = searchRow - gap - row;
    const int detailsHeight = compact ? row * 2 : row;
    const int details = destination - gap - detailsHeight;
    const auto place = [&](int id, int x, int y, int width, int height) {
        MoveWindow(GetDlgItem(dialog, id), x, y, std::max(1, width), std::max(1, height), FALSE);
    };
    place(IDC_GGUF_RECOMMENDATIONS, margin, listTop, right - margin, details - listTop - gap);
    place(IDC_GGUF_DETAILS, margin, details, right - margin, detailsHeight);
    place(IDC_GGUF_DESTINATION_LABEL, margin, destination + gap / 2, labelWidth, row);
    place(IDC_GGUF_DESTINATION, margin + labelWidth, destination, right - margin - labelWidth, row);
    place(IDC_GGUF_SEARCH, margin, searchRow, searchWidth, row);
    place(IDC_GGUF_CHOOSE_FOLDER, folder, searchRow, folderWidth, row);
    place(IDOK, download, footer, downloadWidth, row);
    place(IDCANCEL, cancel, footer, cancelWidth, row);
    RedrawWindow(dialog, nullptr, nullptr, redrawRecommendations);
}

INT_PTR CALLBACK recommendationProc(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    auto* state = reinterpret_cast<RecommendationDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            state = reinterpret_cast<RecommendationDialog*>(lp);
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
            const auto& bounds = state->bounds;
            if (bounds.right > bounds.left)
                SetWindowPos(dialog, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                             bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOACTIVATE);
            fillRecommendations(dialog, *state);
            layoutRecommendations(dialog);
            return TRUE;
        }
        if (message == WM_GETMINMAXINFO) {
            RECT minimum{0, 0, 220, 139};
            MapDialogRect(dialog, &minimum);
            AdjustWindowRectEx(&minimum, static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_STYLE)),
                               FALSE, static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_EXSTYLE)));
            auto& info = *reinterpret_cast<MINMAXINFO*>(lp);
            info.ptMinTrackSize = {minimum.right - minimum.left, minimum.bottom - minimum.top};
            return TRUE;
        }
        if (!state) return FALSE;
        if (message == WM_SIZE && wp != SIZE_MINIMIZED) {
            layoutRecommendations(dialog);
            return TRUE;
        }
        if (message == WM_EXITSIZEMOVE) {
            RedrawWindow(dialog, nullptr, nullptr, redrawRecommendations | RDW_UPDATENOW);
            return TRUE;
        }
        if (message != WM_COMMAND) return FALSE;

        const auto id = LOWORD(wp);
        const auto notification = HIWORD(wp);
        const auto selection = [&] {
            return static_cast<int>(SendDlgItemMessageW(dialog, IDC_GGUF_RECOMMENDATIONS, LB_GETCURSEL, 0, 0));
        };
        if (id == IDCANCEL) {
            EndDialog(dialog, IDCANCEL);
        } else if (id == IDC_GGUF_RECOMMENDATIONS && notification == LBN_SELCHANGE) {
            updateRecommendationDetails(dialog);
        } else if (id == IDOK || (id == IDC_GGUF_RECOMMENDATIONS && notification == LBN_DBLCLK)) {
            const int row = selection();
            if (row >= 0 && static_cast<size_t>(row) < std::size(models)) {
                state->selected = row;
                GetWindowRect(dialog, &state->bounds);
                EndDialog(dialog, IDOK);
            }
        } else if (id == IDC_GGUF_CHOOSE_FOLDER) {
            if (auto chosen = chooseFolder(dialog, state->folder)) {
                state->folder = std::move(*chosen);
                state->selected = selection();
                fillRecommendations(dialog, *state);
            }
        } else if (id == IDC_GGUF_SEARCH) {
            state->hubFile = chooseHubGguf(dialog, state->folder);
            if (state->hubFile) {
                state->selected = selection();
                GetWindowRect(dialog, &state->bounds);
                EndDialog(dialog, IDC_GGUF_SEARCH);
            }
        } else return FALSE;
        return TRUE;
    } catch (...) {
        if (state) state->error = std::current_exception();
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
}
}

std::optional<std::filesystem::path> selectGgufDownload(HWND owner, std::filesystem::path folder) {
    RecommendationDialog state{};
    state.folder = std::move(folder);
    for (;;) {
        const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_GGUF_DOWNLOAD),
                                            owner, recommendationProc, reinterpret_cast<LPARAM>(&state));
        if (state.error) std::rethrow_exception(state.error);
        if (result == -1) throw std::runtime_error("Cannot open the GGUF download list");
        if (result == IDC_GGUF_SEARCH && state.hubFile) {
            const auto& file = *state.hubFile;
            const Model model{file.filename.c_str(), L"", L"", L"",
                              {file.filename.c_str(), file.downloadPath.c_str(),
                               file.bytes, file.sha256.c_str()}};
            Transfer transfer{model, state.folder};
            if (showTransfer(owner, transfer)) return state.folder / model.firstFile.filename;
            state.hubFile.reset();
        } else if (result == IDOK && state.selected >= 0) {
            const auto& model = models[state.selected];
            Transfer transfer{model, state.folder};
            if (showTransfer(owner, transfer)) return state.folder / model.firstFile.filename;
        } else {
            return std::nullopt;
        }
    }
}
