#define NOMINMAX
#include "gguf_catalog.hpp"
#include "resource.h"
#include <winhttp.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <cwchar>
#include <cwctype>
#include <memory>
#include <regex>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

namespace {
using Json = nlohmann::json;
constexpr std::wstring_view hubUrl = L"https://huggingface.co/";

struct HttpHandle {
    HINTERNET handle;
    ~HttpHandle() { if (handle) WinHttpCloseHandle(handle); }
};

struct Repository {
    std::wstring id;
    std::wstring label;
};

struct Result {
    std::vector<Repository> repositories;
    std::vector<HubGgufFile> files;
    std::wstring nextPage;
    std::wstring repoId;
    std::wstring error;
};

struct Job {
    Result result;
    std::atomic<bool> canceled{false};
    std::atomic<bool> done{false};
};

std::wstring wide(const std::string& value) {
    if (value.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), nullptr, 0);
    if (!size) throw std::runtime_error("Hugging Face returned invalid UTF-8");
    std::wstring output(size, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                        static_cast<int>(value.size()), output.data(), size);
    return output;
}

std::wstring urlEncode(const std::wstring& value, bool keepSlash = false) {
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (!size) throw std::runtime_error("The search text could not be encoded");
    std::string utf8(size, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                        static_cast<int>(value.size()), utf8.data(), size, nullptr, nullptr);
    constexpr wchar_t hex[] = L"0123456789ABCDEF";
    std::wstring encoded;
    for (unsigned char c : utf8) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            (keepSlash && c == '/')) {
            encoded += static_cast<wchar_t>(c);
        } else {
            encoded += L'%';
            encoded += hex[c >> 4];
            encoded += hex[c & 15];
        }
    }
    return encoded;
}

bool validRepoId(const std::wstring& id) {
    static const std::wregex format(LR"([A-Za-z0-9_][A-Za-z0-9_.-]{0,95}/[A-Za-z0-9_][A-Za-z0-9_.-]{0,95})");
    return std::regex_match(id, format) && id.find(L"..") == std::wstring::npos;
}

std::wstring repositoryFromInput(const std::wstring& input) {
    if (validRepoId(input)) return input;
    if (input.compare(0, hubUrl.size(), hubUrl) == 0) {
        const auto path = input.substr(hubUrl.size());
        const auto owner = path.find(L'/');
        if (owner != std::wstring::npos) {
            const auto end = path.find_first_of(L"/?#", owner + 1);
            const auto id = path.substr(0, end);
            if (validRepoId(id)) return id;
        }
        throw std::runtime_error("Enter a Hugging Face model repository URL");
    }
    if (input.find(L"://") != std::wstring::npos || input.find(L'/') != std::wstring::npos)
        throw std::runtime_error("Use a keyword, publisher/model, or a huggingface.co model URL");
    return {};
}

std::wstring nextLink(HINTERNET request, std::wstring_view allowedPath) {
    DWORD bytes = 0;
    WinHttpQueryHeaders(request, WINHTTP_QUERY_CUSTOM, L"Link", nullptr, &bytes, WINHTTP_NO_HEADER_INDEX);
    if (!bytes || bytes > 32768) return {};
    std::wstring value((bytes + sizeof(wchar_t) - 1) / sizeof(wchar_t), L'\0');
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_CUSTOM, L"Link", value.data(), &bytes, WINHTTP_NO_HEADER_INDEX))
        return {};
    value.resize(bytes / sizeof(wchar_t));
    const auto next = value.find(L"rel=\"next\"");
    if (next == std::wstring::npos) return {};
    const auto open = value.rfind(L'<', next);
    const auto close = value.rfind(L'>', next);
    if (open == std::wstring::npos || close == std::wstring::npos || open >= close) return {};
    const auto url = value.substr(open + 1, close - open - 1);
    if (url.compare(0, hubUrl.size(), hubUrl) != 0) return {};
    const auto path = url.substr(hubUrl.size() - 1);
    return path.compare(0, allowedPath.size(), allowedPath) == 0 ? path : std::wstring{};
}

struct ApiReply {
    Json data;
    std::wstring next;
};

ApiReply hubGet(const std::wstring& path, std::wstring_view pagingPath, const Job& job) {
    HttpHandle session{WinHttpOpen(L"ChatR800ZZ", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.handle || !WinHttpSetTimeouts(session.handle, 5000, 5000, 5000, 8000))
        throw std::runtime_error("Cannot initialize Hugging Face search");
    HttpHandle connection{WinHttpConnect(session.handle, L"huggingface.co", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.handle) throw std::runtime_error("Cannot connect to Hugging Face");
    HttpHandle request{WinHttpOpenRequest(connection.handle, L"GET", path.c_str(), nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                         WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE)};
    DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (!request.handle ||
        !WinHttpSetOption(request.handle, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
        !WinHttpSendRequest(request.handle, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.handle, nullptr))
        throw std::runtime_error("Hugging Face request failed (WinHTTP " +
                                 std::to_string(GetLastError()) + "). Check your internet connection.");
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
        throw std::runtime_error("Cannot read the Hugging Face response status");
    if (status == 401 || status == 403 || status == 404)
        throw std::runtime_error("Repository not found or requires sign-in on Hugging Face");
    if (status != 200) throw std::runtime_error("Hugging Face returned HTTP " + std::to_string(status));

    std::string content;
    char buffer[8192];
    for (;;) {
        if (job.canceled) return {};
        DWORD read = 0;
        if (!WinHttpReadData(request.handle, buffer, sizeof(buffer), &read))
            throw std::runtime_error("Cannot read the Hugging Face response");
        if (!read) break;
        if (content.size() + read > 4 * 1024 * 1024)
            throw std::runtime_error("The Hugging Face response is too large");
        content.append(buffer, read);
    }
    auto json = Json::parse(content, nullptr, false);
    if (json.is_discarded()) throw std::runtime_error("Hugging Face returned an invalid response");
    return {std::move(json), pagingPath.empty() ? std::wstring{} : nextLink(request.handle,pagingPath)};
}

std::wstring parametersLabel(const Json& model) {
    const auto gguf = model.find("gguf");
    if (gguf == model.end() || !gguf->is_object()) return {};
    const auto total = gguf->find("total");
    if (total == gguf->end() || !total->is_number() || total->get<double>() <= 0) return {};
    const auto count = total->get<double>();
    wchar_t label[48]{};
    if (count >= 1e9) swprintf_s(label, L"%.2fB parameters", count / 1e9);
    else swprintf_s(label, L"%.0fM parameters", count / 1e6);
    return label;
}

Result searchRepositories(const std::wstring& input, const std::wstring& more, const Job& job) {
    std::wstring path = more;
    if (path.empty()) {
        path = L"/api/models?filter=gguf&gated=false&sort=downloads&direction=-1&limit=30"
               L"&expand%5B%5D=gguf&expand%5B%5D=pipeline_tag";
        if (!input.empty()) path += L"&search=" + urlEncode(input);
    }
    auto reply = hubGet(path, L"/api/models?", job);
    Result result;
    if (job.canceled) return result;
    if (!reply.data.is_array()) throw std::runtime_error("Hugging Face did not return a model list");
    result.nextPage = std::move(reply.next);
    for (const auto& entry : reply.data) {
        if (!entry.is_object() || !entry.contains("id") || !entry["id"].is_string()) continue;
        const auto id = wide(entry["id"].get<std::string>());
        if (!validRepoId(id)) continue;
        auto label = id;
        const auto parameters = parametersLabel(entry);
        if (!parameters.empty()) label += L"  |  " + parameters;
        if (entry.contains("pipeline_tag") && entry["pipeline_tag"].is_string())
            label += L"  |  " + wide(entry["pipeline_tag"].get<std::string>());
        result.repositories.push_back({id, std::move(label)});
    }
    return result;
}

bool standaloneGguf(const std::wstring& name) {
    if (name.empty() || name.size() > 200 || name.find_first_of(L"<>:\"/\\|?*") != std::wstring::npos)
        return false;
    if (std::any_of(name.begin(), name.end(), [](wchar_t c){ return c < 32; })) return false;
    auto lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t c){ return std::towlower(c); });
    const auto dot = lower.find(L'.');
    const auto stem = lower.substr(0, dot);
    static const std::wregex reserved(LR"(con|aux|prn|nul|com[0-9¹²³]|lpt[0-9¹²³])");
    static const std::wregex part(LR"(-[0-9]{5}-of-[0-9]{5}\.gguf$)");
    return lower.size() > 5 && lower.compare(lower.size()-5,5,L".gguf") == 0 &&
           lower.find(L"mmproj") == std::wstring::npos && !std::regex_match(stem,reserved) &&
           !std::regex_search(lower,part);
}

Result repositoryFiles(const std::wstring& id, const Job& job) {
    const auto api = L"/api/models/" + id;
    const auto meta = hubGet(api + L"?expand%5B%5D=sha&expand%5B%5D=private&expand%5B%5D=gated", {}, job).data;
    Result result;
    if (job.canceled) return result;
    if (!meta.is_object() || !meta.contains("gated") || meta["gated"] != false ||
        (meta.contains("private") && meta["private"] != false))
        throw std::runtime_error("This repository requires sign-in on Hugging Face");
    const auto sha = meta.value("sha",std::string{});
    static const std::regex commitFormat("[0-9a-f]{40}"), hashFormat("[0-9a-f]{64}");
    if (!std::regex_match(sha,commitFormat)) throw std::runtime_error("Cannot identify the repository revision");
    const auto revision = wide(sha);
    const auto tree = api + L"/tree/" + revision + L"?";
    std::wstring page = tree + L"recursive=true&limit=100";
    for (unsigned index = 0; !page.empty() && !job.canceled; ++index) {
        if (index == 20) throw std::runtime_error("Repository contains too many files to list");
        auto reply = hubGet(page,tree,job);
        if (job.canceled) return result;
        if (!reply.data.is_array()) throw std::runtime_error("Hugging Face did not return a file list");
        for (const auto& entry : reply.data) {
            if (!entry.is_object() || entry.value("type",std::string{}) != "file" ||
                !entry.contains("path") || !entry["path"].is_string() ||
                !entry.contains("lfs") || !entry["lfs"].is_object()) continue;
            const auto relative = wide(entry["path"].get<std::string>());
            const auto slash = relative.find_last_of(L'/');
            const auto filename = slash == std::wstring::npos ? relative : relative.substr(slash + 1);
            if (!standaloneGguf(filename)) continue;
            const auto& lfs = entry["lfs"];
            const auto hash = lfs.value("oid",std::string{});
            if (!std::regex_match(hash,hashFormat) || !lfs.contains("size") ||
                !lfs["size"].is_number_unsigned() || lfs["size"] == 0) continue;
            result.files.push_back({filename, L"/" + id + L"/resolve/" + revision + L"/" +
                urlEncode(relative,true), lfs["size"].get<std::uint64_t>(), hash});
        }
        page = std::move(reply.next);
    }
    result.repoId = id;
    std::sort(result.files.begin(), result.files.end(), [](const auto& a, const auto& b){
        return a.bytes < b.bytes || (a.bytes == b.bytes && a.filename < b.filename);
    });
    return result;
}

enum class Operation { Search, More, Files };

struct CatalogDialog {
    const std::filesystem::path& folder;
    std::vector<Repository> repositories;
    std::vector<HubGgufFile> files;
    std::wstring nextPage;
    std::shared_ptr<Job> job;
    Operation pending = Operation::Search;
    std::optional<HubGgufFile> selected;
};

void updateControls(HWND dialog, const CatalogDialog& state) {
    const auto ready = !state.job;
    EnableWindow(GetDlgItem(dialog, IDOK), ready);
    EnableWindow(GetDlgItem(dialog, IDC_HUB_MORE), ready && !state.nextPage.empty());
    EnableWindow(GetDlgItem(dialog, IDC_HUB_OPEN), ready &&
        SendDlgItemMessageW(dialog,IDC_HUB_REPOS,LB_GETCURSEL,0,0) != LB_ERR);
    EnableWindow(GetDlgItem(dialog, IDC_HUB_DOWNLOAD), ready &&
        SendDlgItemMessageW(dialog,IDC_HUB_FILES,LB_GETCURSEL,0,0) != LB_ERR);
}

void clearList(HWND dialog, int id) {
    SendDlgItemMessageW(dialog,id,LB_RESETCONTENT,0,0);
    SendDlgItemMessageW(dialog,id,LB_SETHORIZONTALEXTENT,0,0);
}

void addListRow(HWND dialog, int id, const std::wstring& text) {
    const auto list = GetDlgItem(dialog,id);
    if (SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str())) < 0)
        throw std::runtime_error("Cannot display the Hugging Face results");
    if (const auto dc = GetDC(list)) {
        auto font = reinterpret_cast<HFONT>(SendMessageW(list,WM_GETFONT,0,0));
        auto previous = font ? SelectObject(dc,font) : nullptr;
        SIZE size{};
        if (GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(text.size()),&size) &&
            size.cx + 12 > SendMessageW(list,LB_GETHORIZONTALEXTENT,0,0))
            SendMessageW(list,LB_SETHORIZONTALEXTENT,size.cx + 12,0);
        if (previous) SelectObject(dc,previous);
        ReleaseDC(list,dc);
    }
}

void startRequest(HWND dialog, CatalogDialog& state, Operation op, std::wstring input) {
    state.pending = op;
    const auto job = std::make_shared<Job>();
    const auto next = op == Operation::More ? state.nextPage : std::wstring{};
    std::thread worker([job,op,input=std::move(input),next] {
        try {
            job->result = op == Operation::Files
                ? repositoryFiles(input,*job) : searchRepositories(input,next,*job);
        } catch (const std::exception& e) {
            const std::string error(e.what());
            job->result.error.assign(error.begin(),error.end());
        }
        job->done = true;
    });
    worker.detach();
    state.job = job;
    SetDlgItemTextW(dialog,IDC_HUB_STATUS,op == Operation::Files ? L"Reading the repository..." : L"Searching Hugging Face...");
    updateControls(dialog,state);
}

void beginSearch(HWND dialog, CatalogDialog& state) {
    wchar_t text[512]{};
    GetDlgItemTextW(dialog,IDC_HUB_QUERY,text,static_cast<int>(std::size(text)));
    std::wstring input(text);
    const auto first = input.find_first_not_of(L" \t\r\n");
    input = first == std::wstring::npos ? L"" : input.substr(first,input.find_last_not_of(L" \t\r\n") - first + 1);
    const auto id = repositoryFromInput(input);
    state.repositories.clear();
    state.files.clear();
    state.nextPage.clear();
    clearList(dialog,IDC_HUB_REPOS);
    clearList(dialog,IDC_HUB_FILES);
    SetDlgItemTextW(dialog,IDC_HUB_REPO_LABEL,L"GGUF files");
    if (id.empty()) {
        startRequest(dialog,state,Operation::Search,std::move(input));
    } else {
        addListRow(dialog,IDC_HUB_REPOS,id);
        state.repositories.push_back({id,id});
        SendDlgItemMessageW(dialog,IDC_HUB_REPOS,LB_SETCURSEL,0,0);
        startRequest(dialog,state,Operation::Files,id);
    }
}

void showResult(HWND dialog, CatalogDialog& state) {
    auto result = std::move(state.job->result);
    state.job.reset();
    if (!result.error.empty()) {
        SetDlgItemTextW(dialog,IDC_HUB_STATUS,result.error.c_str());
    } else if (state.pending == Operation::Files) {
        clearList(dialog,IDC_HUB_FILES);
        auto label = L"GGUF files in " + result.repoId;
        SetDlgItemTextW(dialog,IDC_HUB_REPO_LABEL,label.c_str());
        state.files = std::move(result.files);
        for (const auto& model : state.files) {
            wchar_t size[48]{};
            swprintf_s(size,L"%.2f GB",static_cast<double>(model.bytes) / 1e9);
            addListRow(dialog,IDC_HUB_FILES,model.filename + L"  |  " + size);
        }
        SetDlgItemTextW(dialog,IDC_HUB_STATUS,state.files.empty()
            ? L"No single-file GGUF downloads with a SHA-256 checksum were found."
            : L"Select a GGUF file to download. A listed file may require a different backend or more memory.");
    } else {
        for (auto& repo : result.repositories) {
            if (std::any_of(state.repositories.begin(),state.repositories.end(),
                           [&](const auto& existing){ return existing.id == repo.id; })) continue;
            addListRow(dialog,IDC_HUB_REPOS,repo.label);
            state.repositories.push_back(std::move(repo));
        }
        state.nextPage = std::move(result.nextPage);
        SetDlgItemTextW(dialog,IDC_HUB_STATUS,state.repositories.empty()
            ? L"No matching public GGUF repositories. Try a different keyword."
            : L"Select a repository and click List GGUF files, or double-click it.");
    }
    updateControls(dialog,state);
}

INT_PTR CALLBACK dialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        auto& state = *reinterpret_cast<CatalogDialog*>(lParam);
        SetWindowLongPtrW(dialog,DWLP_USER,lParam);
        SendDlgItemMessageW(dialog,IDC_HUB_QUERY,EM_SETLIMITTEXT,511,0);
        SetDlgItemTextW(dialog,IDC_HUB_DEST,(L"Save to: " + state.folder.wstring()).c_str());
        if (!SetTimer(dialog,1,100,nullptr)) {
            EndDialog(dialog,-1);
            return TRUE;
        }
        updateControls(dialog,state);
        PostMessageW(dialog,WM_COMMAND,IDOK,0);
        return TRUE;
    }
    const auto state = reinterpret_cast<CatalogDialog*>(GetWindowLongPtrW(dialog,DWLP_USER));
    if (!state) return FALSE;
    if (message == WM_DESTROY) {
        if (state->job) state->job->canceled = true;
        KillTimer(dialog,1);
        return FALSE;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wParam) == IDCANCEL)) {
        EndDialog(dialog,IDCANCEL);
        return TRUE;
    }
    try {
        if (message == WM_TIMER && state->job && state->job->done) {
            showResult(dialog,*state);
            return TRUE;
        }
        if (message != WM_COMMAND || state->job) return FALSE;
        const int id = LOWORD(wParam), notification = HIWORD(wParam);
        if (id == IDOK) {
            beginSearch(dialog,*state);
        } else if (id == IDC_HUB_MORE && !state->nextPage.empty()) {
            startRequest(dialog,*state,Operation::More,{});
        } else if (id == IDC_HUB_OPEN || (id == IDC_HUB_REPOS && notification == LBN_DBLCLK)) {
            const auto row = SendDlgItemMessageW(dialog,IDC_HUB_REPOS,LB_GETCURSEL,0,0);
            if (row >= 0 && static_cast<size_t>(row) < state->repositories.size()) {
                state->files.clear();
                clearList(dialog,IDC_HUB_FILES);
                SetDlgItemTextW(dialog,IDC_HUB_REPO_LABEL,L"GGUF files");
                startRequest(dialog,*state,Operation::Files,state->repositories[row].id);
            }
        } else if (id == IDC_HUB_DOWNLOAD || (id == IDC_HUB_FILES && notification == LBN_DBLCLK)) {
            const auto row = SendDlgItemMessageW(dialog,IDC_HUB_FILES,LB_GETCURSEL,0,0);
            if (row >= 0 && static_cast<size_t>(row) < state->files.size()) {
                state->selected = std::move(state->files[row]);
                EndDialog(dialog,IDC_HUB_DOWNLOAD);
            }
        } else if ((id == IDC_HUB_REPOS || id == IDC_HUB_FILES) && notification == LBN_SELCHANGE) {
            updateControls(dialog,*state);
        } else {
            return FALSE;
        }
        return TRUE;
    } catch (const std::exception& e) {
        const std::string error(e.what());
        SetDlgItemTextW(dialog,IDC_HUB_STATUS,std::wstring(error.begin(),error.end()).c_str());
        updateControls(dialog,*state);
        return TRUE;
    }
}
}

std::optional<HubGgufFile> chooseHubGguf(HWND owner, const std::filesystem::path& folder) {
    CatalogDialog state{folder};
    const auto result = DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_HUB_GGUF),
                                       owner,dialogProc,reinterpret_cast<LPARAM>(&state));
    if (result == -1) throw std::runtime_error("Cannot open the Hugging Face search window");
    return std::move(state.selected);
}
