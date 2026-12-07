#define NOMINMAX
#include "browser_preview.hpp"
#include "browser_audio.hpp"
#include "app_window_preview.hpp"
#include "resource.h"
#include <WebView2.h>
#include <wrl.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <commctrl.h>
#include <urlmon.h>
#include <algorithm>
#include <array>
#include <utility>
#include <vector>
#include <chrono>
#include <cmath>
#include <deque>
#include <condition_variable>

namespace browser_preview {
namespace {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
using ovapi::Error;
using ovapi::Json;
constexpr wchar_t windowClass[] = L"ChatR800ZZBrowserPreview";
constexpr int goButton = 1;
constexpr int backButton = 2;
constexpr int forwardButton = 3;
constexpr UINT inputMessage = WM_APP + 1;
constexpr UINT appStatusMessage = WM_APP + 2;
constexpr int browserChromeHeight = 65;

struct Input {
    std::string type, value;
    double x = 0, y = 0, delta = 0;
    int width = 0, height = 0;
};

struct MenuRow {
    std::wstring label;
    INT32 command = -1;
    bool enabled = false;
    ComPtr<ICoreWebView2ContextMenuItemCollection> children;
};

struct MenuLevel {
    ComPtr<ICoreWebView2ContextMenuItemCollection> items;
    size_t page = 0;
};

struct Window : std::enable_shared_from_this<Window> {
    HWND hwnd{}, address{}, viewer{}, status{};
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> webview;
    BrowserAudio audio;
    HWND targetApp{};
    AppWindow app;
    std::wstring appError;
    RECT bounds{};
    std::wstring profile, viewerUrl;
    std::string token;
    ComPtr<IUri> navigationTarget;
    std::wstring fallbackUrl;
    UINT64 navigationId = 0;
    std::shared_ptr<const std::string> jpeg;
    std::condition_variable updated;
    unsigned viewers = 0;
    unsigned audioViewers = 0;
    std::deque<Input> input;
    Clock::time_point requested{};
    std::mutex mutex;
    unsigned capturesPending = 0;
    uint64_t captureSequence = 0, publishedSequence = 0;
    Clock::time_point lastClick{}, menuDeadline{};
    double lastClickX = 0, lastClickY = 0, pressX = 0, pressY = 0;
    int lastClickCount = 0, pressCount = 0;
    bool dragged = false, swallowMenuRelease = false;
    ComPtr<ICoreWebView2ContextMenuRequestedEventArgs> menu;
    ComPtr<ICoreWebView2Deferral> menuDeferral;
    std::vector<MenuLevel> menuLevels;
    std::vector<MenuRow> menuRows;
    double menuX = 0, menuY = 0, menuWidth = 0, menuAnchorX = 0, menuAnchorY = 0;
    double menuViewportWidth = 0, menuViewportHeight = 0;

    void start();
    void layout();
    void resizeViewport(int width, int height);
    void requestMenu(ICoreWebView2ContextMenuRequestedEventArgs* args);
    void drawMenu();
    void closeMenu(INT32 selection = -1);
    bool menuInput(const Input& input, double x, double y);
    void navigate();
    void navigateHistory(bool forward);
    void updateHistoryButtons();
    void beginNavigation(const std::wstring& target);
    void navigationStarting(ICoreWebView2NavigationStartingEventArgs* args, LPCWSTR uri);
    void navigationCompleted(ICoreWebView2NavigationCompletedEventArgs* args);
    void capture();
    void publish(const Json& screenshot);
    void publishImage(std::string image);
    void sendInput();
    void stop();
};

std::mutex activeMutex;
std::shared_ptr<Window> active;

std::shared_ptr<Window> current() {
    std::lock_guard lock(activeMutex);
    return active;
}

std::string newToken() {
    std::array<unsigned char, 16> random{};
    if (BCryptGenRandom(nullptr, random.data(), static_cast<ULONG>(random.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw std::runtime_error("Cannot start a browser preview session");
    constexpr char hex[] = "0123456789abcdef";
    std::string token;
    for (auto byte : random) {
        token += hex[byte >> 4];
        token += hex[byte & 15];
    }
    return token;
}

HWND control(HWND parent, const wchar_t* type, const wchar_t* label, DWORD style, int id = 0) {
    const DWORD extended = lstrcmpW(type, L"EDIT") == 0 ? WS_EX_CLIENTEDGE : 0;
    const auto h = CreateWindowExW(extended, type, label, WS_VISIBLE | WS_CHILD | style,
        0, 0, 0, 0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    if (h) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return h;
}

void Window::layout() {
    RECT area{};
    GetClientRect(hwnd, &area);
    const auto width = area.right;
    MoveWindow(viewer, 84, 4, std::max(1L, width - 90), 20, TRUE);
    if (targetApp) {
        MoveWindow(status, 6, 26, std::max(1L, width - 12), 30, TRUE);
        return;
    }
    MoveWindow(GetDlgItem(hwnd, backButton), 6, 26, 26, 20, TRUE);
    MoveWindow(GetDlgItem(hwnd, forwardButton), 36, 26, 26, 20, TRUE);
    MoveWindow(address, 66, 26, std::max(1L, width - 130), 20, TRUE);
    MoveWindow(GetDlgItem(hwnd, goButton), width - 60, 26, 54, 20, TRUE);
    MoveWindow(status, 6, 48, std::max(1L, width - 12), 16, TRUE);
    bounds = {0, browserChromeHeight, width, std::max<LONG>(browserChromeHeight + 1, area.bottom)};
    if (controller) {
        controller->put_Bounds(bounds);
        controller->NotifyParentWindowPositionChanged();
    }
}

void Window::resizeViewport(int width, int height) {
    if (IsIconic(hwnd) || IsZoomed(hwnd)) return;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    RECT chrome{0, 0, 0, browserChromeHeight};
    if (!AdjustWindowRectEx(&chrome, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)), FALSE,
                            static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)))) return;
    const auto availableWidth = monitor.rcWork.right - monitor.rcWork.left - (chrome.right - chrome.left);
    const auto availableHeight = monitor.rcWork.bottom - monitor.rcWork.top - (chrome.bottom - chrome.top);
    if (availableWidth < 1 || availableHeight < 1) return;
    const double scale = std::min({1.0, double(availableWidth) / width, double(availableHeight) / height});
    const auto windowWidth = static_cast<LONG>(std::round(width * scale)) + chrome.right - chrome.left;
    const auto windowHeight = static_cast<LONG>(std::round(height * scale)) + chrome.bottom - chrome.top;
    RECT current{};
    if (!GetWindowRect(hwnd, &current)) return;
    if (current.right - current.left == windowWidth && current.bottom - current.top == windowHeight) return;
    const auto x = std::clamp(current.left, monitor.rcWork.left, monitor.rcWork.right - windowWidth);
    const auto y = std::clamp(current.top, monitor.rcWork.top, monitor.rcWork.bottom - windowHeight);
    SetWindowPos(hwnd, nullptr, x, y, windowWidth, windowHeight, SWP_NOACTIVATE | SWP_NOZORDER);
}

bool webAddress(const std::wstring& uri) {
    return _wcsnicmp(uri.c_str(), L"http://", 7) == 0 || _wcsnicmp(uri.c_str(), L"https://", 8) == 0;
}

ComPtr<IUri> parseAddress(LPCWSTR value) {
    ComPtr<IUri> uri;
    if (FAILED(CreateUri(value, Uri_CREATE_CANONICALIZE | Uri_CREATE_NO_IE_SETTINGS, 0, &uri)))
        uri.Reset();
    return uri;
}

bool validAddress(const std::wstring& value, bool inferred) {
    const auto uri = parseAddress(value.c_str());
    if (!uri) return false;
    BSTR host = nullptr;
    if (FAILED(uri->GetHost(&host)) || !host) return false;
    const std::wstring name(host, SysStringLen(host));
    SysFreeString(host);
    return !name.empty() && (!inferred || name.find_first_of(L".:") != std::wstring::npos ||
                            _wcsicmp(name.c_str(), L"localhost") == 0);
}

void Window::navigate() {
    if (!webview) return;
    navigationTarget.Reset();
    fallbackUrl.clear();
    navigationId = 0;
    const auto length = GetWindowTextLengthW(address);
    std::wstring url(static_cast<size_t>(length) + 1, L'\0');
    url.resize(GetWindowTextW(address, url.data(), length + 1));
    const auto first = url.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) {
        SetWindowTextW(status, L"Enter a website address.");
        return;
    }
    url = url.substr(first, url.find_last_not_of(L" \t\r\n") - first + 1);
    const bool inferred = !webAddress(url);
    const auto target = inferred ? L"https://" + url : url;
    if ((inferred && url.find(L"://") != std::wstring::npos) || !validAddress(target, inferred)) {
        SetWindowTextW(status, L"Enter a valid website address.");
        return;
    }
    fallbackUrl = inferred ? L"http://" + url : std::wstring{};
    beginNavigation(target);
}

void Window::navigateHistory(bool forward) {
    if (!webview) return;
    BOOL available = FALSE;
    const auto result = forward ? webview->get_CanGoForward(&available) : webview->get_CanGoBack(&available);
    if (FAILED(result) || !available) return;
    navigationTarget.Reset();
    fallbackUrl.clear();
    navigationId = 0;
    if (forward) webview->GoForward();
    else webview->GoBack();
}

void Window::updateHistoryButtons() {
    BOOL canGoBack = FALSE, canGoForward = FALSE;
    webview->get_CanGoBack(&canGoBack);
    webview->get_CanGoForward(&canGoForward);
    EnableWindow(GetDlgItem(hwnd, backButton), canGoBack);
    EnableWindow(GetDlgItem(hwnd, forwardButton), canGoForward);
}

void Window::beginNavigation(const std::wstring& target) {
    navigationTarget = parseAddress(target.c_str());
    navigationId = 0;
    SetWindowTextW(status, (L"Opening " + target).c_str());
    if (SUCCEEDED(webview->Navigate(target.c_str()))) return;
    const auto retry = std::exchange(fallbackUrl, {});
    navigationTarget.Reset();
    if (!retry.empty()) beginNavigation(retry);
    else SetWindowTextW(status, L"Could not open the website.");
}

void Window::navigationStarting(ICoreWebView2NavigationStartingEventArgs* args, LPCWSTR uri) {
    if (!navigationTarget) return;
    UINT64 id = 0;
    if (FAILED(args->get_NavigationId(&id))) return;
    if (!navigationId) {
        const auto current = parseAddress(uri);
        BOOL equal = FALSE;
        if (current && SUCCEEDED(navigationTarget->IsEqual(current.Get(), &equal)) && equal) {
            navigationId = id;
            return;
        }
    }
    BOOL userInitiated = FALSE;
    if (id != navigationId && SUCCEEDED(args->get_IsUserInitiated(&userInitiated)) && userInitiated) {
        navigationTarget.Reset();
        fallbackUrl.clear();
        navigationId = 0;
    }
}

void Window::navigationCompleted(ICoreWebView2NavigationCompletedEventArgs* args) {
    UINT64 id = 0;
    if (!navigationId || FAILED(args->get_NavigationId(&id)) || id != navigationId) return;
    navigationTarget.Reset();
    navigationId = 0;
    const auto retry = std::exchange(fallbackUrl, {});
    BOOL success = FALSE;
    if (FAILED(args->get_IsSuccess(&success))) return;
    COREWEBVIEW2_WEB_ERROR_STATUS error{};
    if (!success && SUCCEEDED(args->get_WebErrorStatus(&error)) &&
        error == COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) return;
    ComPtr<ICoreWebView2NavigationCompletedEventArgs2> details;
    int httpStatus = 0;
    if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&details)))) details->get_HttpStatusCode(&httpStatus);
    if (success && httpStatus < 400) {
        SetWindowTextW(status, L"Enter the viewer URL on the headset. Keep this window open.");
    } else if (!retry.empty()) {
        beginNavigation(retry);
    } else {
        SetWindowTextW(status, L"Could not open the website.");
    }
}
constexpr wchar_t samplePage[] = LR"HTML(
<!doctype html><meta charset="utf-8"><title>Browser preview test</title>
<style>
body{font:20px system-ui,sans-serif;background:#f3f6f9;color:#182437;margin:3em}
section{margin-top:60vh;padding:2em;background:white;border-radius:12px}
button{font:inherit;padding:.5em 1em}
</style>
<h1>ChatR800ZZ PC Browser Server</h1>
<p><button onclick="this.textContent='Click received'">Test click</button>
<a href="#scroll">Jump to the scroll test</a></p>
<p>On Windows, enter a website URL above and click Go.</p>
<section id="scroll"><h2>Scroll test</h2><p>You reached the bottom of the test page.</p></section>
)HTML";

void Window::start() {
    if (targetApp) {
        DWORD process{};
        GetWindowThreadProcessId(targetApp, &process);
        const auto weak = weak_from_this();
        app.start(targetApp, [weak](std::string frame) {
            if (const auto window = weak.lock()) window->publishImage(std::move(frame));
        }, [weak](const wchar_t* error) {
            if (const auto window = weak.lock()) {
                std::lock_guard lock(window->mutex);
                if (!window->hwnd) return;
                window->appError = error;
                window->jpeg.reset();
                window->input.clear();
                PostMessageW(window->hwnd, appStatusMessage, 0, 0);
                window->updated.notify_all();
            }
        });
        if (process) audio.start(process);
        return;
    }
    const auto self = shared_from_this();
    const auto result = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [self](HRESULT result, ICoreWebView2Environment* environment) -> HRESULT {
                if (!self->hwnd) return S_OK;
                if (FAILED(result) || !environment) {
                    SetWindowTextW(self->status, L"Cannot start WebView2. Check that Microsoft Edge WebView2 Runtime is installed.");
                    return S_OK;
                }
                const auto loading = environment->CreateCoreWebView2Controller(self->hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [self](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                            if (!self->hwnd) return S_OK;
                            if (FAILED(result) || !controller) {
                                SetWindowTextW(self->status, L"Cannot create the WebView2 browser window.");
                                return S_OK;
                            }
                            self->controller = controller;
                            controller->get_CoreWebView2(&self->webview);
                            if (!self->webview) {
                                SetWindowTextW(self->status, L"Cannot initialize the WebView2 browser window.");
                                return S_OK;
                            }
                            self->layout();
                            controller->put_IsVisible(TRUE);
                            UINT32 browserProcess = 0;
                            if (SUCCEEDED(self->webview->get_BrowserProcessId(&browserProcess)))
                                self->audio.start(browserProcess);
                            ComPtr<ICoreWebView2Settings> settings;
                            if (SUCCEEDED(self->webview->get_Settings(&settings))) {
                                settings->put_IsZoomControlEnabled(FALSE);
                                settings->put_AreDefaultContextMenusEnabled(TRUE);
                            }
                            EventRegistrationToken eventToken{};
                            std::weak_ptr<Window> weak = self;
                            ComPtr<ICoreWebView2_11> menus;
                            if (SUCCEEDED(self->webview.As(&menus))) {
                                menus->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(
                                    [weak](ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* args) -> HRESULT {
                                        if (const auto window = weak.lock(); window && window->hwnd)
                                            window->requestMenu(args);
                                        return S_OK;
                                    }).Get(), &eventToken);
                            }
                            self->webview->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
                                [weak](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                                    COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
                                    if (FAILED(args->get_ProcessFailedKind(&kind)) ||
                                        (kind != COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED &&
                                         kind != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)) return S_OK;
                                    if (const auto window = weak.lock(); window && window->hwnd) {
                                        {
                                            std::lock_guard lock(window->mutex);
                                            window->jpeg.reset();
                                        }
                                        SetWindowTextW(window->status, L"The browser stopped. Close and reopen PC Browser Server.");
                                    }
                                    return S_OK;
                                }).Get(), &eventToken);
                            self->webview->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                                [weak](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                                    LPWSTR uri = nullptr;
                                    if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                                        const bool allowed = webAddress(uri) || wcscmp(uri, L"about:blank") == 0;
                                        if (const auto window = weak.lock()) window->navigationStarting(args, uri);
                                        CoTaskMemFree(uri);
                                        if (!allowed) args->put_Cancel(TRUE);
                                    }
                                    return S_OK;
                                }).Get(), &eventToken);
                            self->webview->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                [weak](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                                    if (const auto window = weak.lock(); window && window->hwnd)
                                        window->navigationCompleted(args);
                                    return S_OK;
                                }).Get(), &eventToken);
                            self->webview->add_HistoryChanged(Callback<ICoreWebView2HistoryChangedEventHandler>(
                                [weak](ICoreWebView2*, IUnknown*) -> HRESULT {
                                    if (const auto window = weak.lock(); window && window->hwnd)
                                        window->updateHistoryButtons();
                                    return S_OK;
                                }).Get(), &eventToken);
                            self->webview->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                [](ICoreWebView2* webview, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                                    args->put_Handled(TRUE);
                                    LPWSTR uri = nullptr;
                                    if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                                        if (webAddress(uri)) webview->Navigate(uri);
                                        CoTaskMemFree(uri);
                                    }
                                    return S_OK;
                                }).Get(), &eventToken);
                            ComPtr<ICoreWebView2_4> webviewWithDownload;
                            if (SUCCEEDED(self->webview.As(&webviewWithDownload))) {
                                webviewWithDownload->add_DownloadStarting(
                                    Callback<ICoreWebView2DownloadStartingEventHandler>(
                                        [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT {
                                            args->put_Cancel(TRUE);
                                            args->put_Handled(TRUE);
                                            return S_OK;
                                        }).Get(), &eventToken);
                            }
                            self->webview->NavigateToString(samplePage);
                            SetWindowTextW(self->status, L"Enter the viewer URL on the headset. Keep this window open.");
                            return S_OK;
                        }).Get());
                if (FAILED(loading)) SetWindowTextW(self->status, L"Cannot create the WebView2 browser window.");
                return S_OK;
            }).Get());
    if (FAILED(result))
        SetWindowTextW(status, L"Cannot start WebView2. Check that Microsoft Edge WebView2 Runtime is installed.");
}

HRESULT callCdp(ICoreWebView2* webview, LPCWSTR method, LPCWSTR params,
                ICoreWebView2CallDevToolsProtocolMethodCompletedHandler* completed = nullptr) {
    const auto ignore = Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
        [](HRESULT, LPCWSTR) -> HRESULT { return S_OK; });
    return webview->CallDevToolsProtocolMethod(method, params, completed ? completed : ignore.Get());
}

constexpr double menuRowHeight = 25;
constexpr INT32 menuParent = -1, menuPrevious = -2, menuNext = -3;

void Window::requestMenu(ICoreWebView2ContextMenuRequestedEventArgs* args) {
    args->put_Handled(TRUE);
    if (menuDeferral || menuDeadline < Clock::now()) return;
    ComPtr<ICoreWebView2ContextMenuItemCollection> items;
    if (FAILED(args->get_MenuItems(&items)) || !items || FAILED(args->GetDeferral(&menuDeferral)) || !menuDeferral)
        return;
    menu = args;
    menuLevels = {{std::move(items), 0}};
    menuDeadline = Clock::now() + std::chrono::seconds(30);
    drawMenu();
}

void Window::drawMenu() {
    menuRows.clear();
    const bool hasParent = menuLevels.size() > 1;
    auto& level = menuLevels.back();
    const auto& items = level.items;
    std::vector<MenuRow> rows;
    UINT32 count = 0;
    items->get_Count(&count);
    const auto visible = static_cast<size_t>(std::max(4.0, std::floor(menuViewportHeight / menuRowHeight)));
    for (UINT32 i = 0; i < count; ++i) {
        ComPtr<ICoreWebView2ContextMenuItem> item;
        if (FAILED(items->GetValueAtIndex(i, &item)) || !item) continue;
        COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND kind{};
        item->get_Kind(&kind);
        if (kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SEPARATOR) continue;
        LPWSTR label = nullptr;
        if (FAILED(item->get_Label(&label)) || !label) continue;
        MenuRow row;
        for (const wchar_t* p = label; *p; ++p) {
            if (*p != L'&' || p[1] == L'&') row.label += *p;
            if (*p == L'&' && p[1] == L'&') ++p;
        }
        CoTaskMemFree(label);
        item->get_CommandId(&row.command);
        BOOL enabled = FALSE;
        item->get_IsEnabled(&enabled);
        row.enabled = enabled != FALSE;
        if (kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SUBMENU) item->get_Children(&row.children);
        rows.push_back(std::move(row));
    }
    if (rows.size() + static_cast<size_t>(hasParent) <= visible) {
        if (hasParent) menuRows.push_back({L"Back", menuParent, true, {}});
        for (auto& row : rows) menuRows.push_back(std::move(row));
    } else {
        const size_t pageSize = visible - 2 - static_cast<size_t>(hasParent);
        const size_t start = std::min(level.page * pageSize, rows.size() - 1);
        const size_t end = std::min(start + pageSize, rows.size());
        if (hasParent) menuRows.push_back({L"Back", menuParent, true, {}});
        if (level.page) menuRows.push_back({L"Previous", menuPrevious, true, {}});
        for (size_t i = start; i < end; ++i) menuRows.push_back(std::move(rows[i]));
        if (end < rows.size()) menuRows.push_back({L"More", menuNext, true, {}});
    }
    if (menuRows.empty()) {
        closeMenu();
        return;
    }
    menuWidth = std::min(270.0, menuViewportWidth);
    menuX = std::clamp(menuAnchorX, 0.0, std::max(0.0, menuViewportWidth - menuWidth));
    menuY = std::clamp(menuAnchorY, 0.0, std::max(0.0, menuViewportHeight - menuRows.size() * menuRowHeight));
    Json labels = Json::array();
    for (const auto& row : menuRows) {
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, row.label.data(), static_cast<int>(row.label.size()),
            nullptr, 0, nullptr, nullptr);
        std::string label(static_cast<size_t>(bytes), '\0');
        if (bytes) WideCharToMultiByte(CP_UTF8, 0, row.label.data(), static_cast<int>(row.label.size()),
            label.data(), bytes, nullptr, nullptr);
        labels.push_back({std::move(label), row.enabled, static_cast<bool>(row.children)});
    }
    const auto data = Json{{"x", menuX}, {"y", menuY}, {"width", menuWidth},
        {"height", menuRowHeight}, {"rows", std::move(labels)}}.dump(-1, ' ', true);
    const auto command = "(()=>{const d=" + data + R"(;
        document.getElementById('__chatr800zz_menu')?.remove();
        const host=document.createElement('div');host.id='__chatr800zz_menu';
        host.style.cssText='all:initial!important;position:fixed!important;z-index:2147483647!important;pointer-events:none!important;';
        host.style.setProperty('left',d.x+'px','important');host.style.setProperty('top',d.y+'px','important');
        const box=document.createElement('div');host.attachShadow({mode:'closed'}).append(box);
        box.style.cssText='background:#263647;color:white;font:13px system-ui;box-shadow:0 2px 8px #0009;';
        box.style.width=d.width+'px';
        for (const [label,enabled,children] of d.rows) {
            const row=document.createElement('div');
            row.style.cssText='box-sizing:border-box;padding:0 8px;overflow:hidden;white-space:nowrap;text-overflow:ellipsis;border-bottom:1px solid #425366;';
            row.style.height=row.style.lineHeight=d.height+'px';
            if(!enabled)row.style.color='#aab4bc';
            row.textContent=label+(children?'  ›':'');box.append(row);
        }
        document.documentElement.append(host);
    })())";
    const auto params = Json{{"expression", command}}.dump(-1, ' ', true);
    callCdp(webview.Get(), L"Runtime.evaluate", std::wstring(params.begin(), params.end()).c_str());
}

void Window::closeMenu(INT32 selection) {
    if (!menuDeferral) return;
    const auto pending = std::move(menuDeferral);
    const auto args = std::move(menu);
    menuLevels.clear();
    menuRows.clear();
    menuDeadline = {};
    if (webview) callCdp(webview.Get(), L"Runtime.evaluate",
        LR"cdp({"expression":"document.getElementById('__chatr800zz_menu')?.remove()"})cdp");
    if (selection >= 0 && args) args->put_SelectedCommandId(selection);
    pending->Complete();
}

bool Window::menuInput(const Input& command, double x, double y) {
    if (swallowMenuRelease) {
        if (command.type == "move") return true;
        if (command.type == "up") {
            swallowMenuRelease = false;
            return true;
        }
    }
    if (!menuDeferral) return false;
    if (command.type == "key" && command.value == "Escape") {
        closeMenu();
        return true;
    }
    if (command.type == "hover" || command.type == "move" || command.type == "up" || command.type == "leave")
        return true;
    if (command.type != "down" && command.type != "click") {
        closeMenu();
        return false;
    }
    swallowMenuRelease = command.type == "down";
    if (x < menuX || x >= menuX + menuWidth || y < menuY || y >= menuY + menuRows.size() * menuRowHeight) {
        closeMenu();
        return true;
    }
    const auto& row = menuRows[static_cast<size_t>((y - menuY) / menuRowHeight)];
    if (!row.enabled) return true;
    if (row.children) {
        menuLevels.push_back({row.children, 0});
        drawMenu();
    } else if (row.command >= 0) {
        closeMenu(row.command);
    } else if (row.command == menuNext || row.command == menuPrevious) {
        if (row.command == menuNext) ++menuLevels.back().page;
        else --menuLevels.back().page;
        drawMenu();
    } else if (row.command == menuParent && menuLevels.size() > 1) {
        menuLevels.pop_back();
        drawMenu();
    }
    return true;
}

void Window::publish(const Json& screenshot) {
    if (!screenshot.is_object() || !screenshot.contains("data") || !screenshot["data"].is_string()) return;
    const auto& encoded = screenshot["data"].get_ref<const std::string&>();
    DWORD size = 0;
    if (encoded.size() > 12 * 1024 * 1024 || !CryptStringToBinaryA(encoded.c_str(),
        static_cast<DWORD>(encoded.size()), CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr))
        return;
    std::string image(size, '\0');
    if (!CryptStringToBinaryA(encoded.c_str(), static_cast<DWORD>(encoded.size()), CRYPT_STRING_BASE64,
        reinterpret_cast<BYTE*>(image.data()), &size, nullptr, nullptr)) return;
    image.resize(size);
    publishImage(std::move(image));
}

void Window::publishImage(std::string image) {
    {
        std::lock_guard lock(mutex);
        if (!hwnd) return;
        jpeg = std::make_shared<const std::string>(std::move(image));
    }
    updated.notify_all();
}

void Window::capture() {
    if (menuDeferral && Clock::now() >= menuDeadline) closeMenu();
    if (!webview || IsIconic(hwnd) || capturesPending >= 3) return;
    {
        std::lock_guard lock(mutex);
        if (!viewers && Clock::now() - requested > std::chrono::seconds(2)) return;
    }
    ++capturesPending;
    const auto sequence = ++captureSequence;
    const auto self = shared_from_this();
    const auto result = callCdp(webview.Get(), L"Page.captureScreenshot",
        LR"({"format":"jpeg","quality":72,"fromSurface":true,"captureBeyondViewport":false})",
        Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
            [self, sequence](HRESULT result, LPCWSTR payload) -> HRESULT {
                --self->capturesPending;
                if (FAILED(result) || !self->hwnd || !payload || sequence <= self->publishedSequence) return S_OK;
                const std::wstring_view json(payload);
                self->publish(Json::parse(json.begin(), json.end(), nullptr, false));
                self->publishedSequence = sequence;
                return S_OK;
            }).Get());
    if (FAILED(result)) --capturesPending;
}

void mouseEvent(ICoreWebView2* webview, const Json& event,
                ICoreWebView2CallDevToolsProtocolMethodCompletedHandler* completed = nullptr) {
    const auto encoded = event.dump();
    const std::wstring params(encoded.begin(), encoded.end());
    callCdp(webview, L"Input.dispatchMouseEvent", params.c_str(), completed);
}

void Window::sendInput() {
    std::deque<Input> pending;
    {
        std::lock_guard lock(mutex);
        input.swap(pending);
    }
    if (targetApp) {
        for (const auto& command : pending)
            app.input(command.type, command.value, command.x, command.y, command.delta);
        return;
    }
    if (!webview || !controller || IsIconic(hwnd)) return;
    double scale = 1.0;
    ComPtr<ICoreWebView2Controller3> scaledController;
    if (SUCCEEDED(controller.As(&scaledController))) scaledController->get_RasterizationScale(&scale);
    const double doubleClickX = GetSystemMetrics(SM_CXDOUBLECLK) / (2.0 * scale);
    const double doubleClickY = GetSystemMetrics(SM_CYDOUBLECLK) / (2.0 * scale);
    for (const auto& command : pending) {
        if (command.type == "back" || command.type == "forward") {
            navigateHistory(command.type == "forward");
            continue;
        }
        const double x = command.x * (bounds.right - bounds.left - 1) / scale;
        const double y = command.y * (bounds.bottom - bounds.top - 1) / scale;
        if (menuInput(command, x, y)) continue;
        if (command.type == "navigate") {
            const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, command.value.data(),
                static_cast<int>(command.value.size()), nullptr, 0);
            if (!length) continue;
            std::wstring addressText(static_cast<size_t>(length), L'\0');
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, command.value.data(),
                static_cast<int>(command.value.size()), addressText.data(), length);
            SetWindowTextW(address, addressText.c_str());
            navigate();
            continue;
        }
        if (command.type == "resize") {
            resizeViewport(command.width, command.height);
            continue;
        }
        if (command.type == "scrollbar") {
            const auto expression = "(()=>{const root=document.scrollingElement;if(root)"
                "root.scrollBy({top:root.scrollHeight*(" + Json(command.delta).dump() +
                "),behavior:'instant'});})()";
            const auto ascii = Json{{"expression", expression}}.dump();
            const std::wstring params(ascii.begin(), ascii.end());
            callCdp(webview.Get(), L"Runtime.evaluate", params.c_str());
            continue;
        }
        if (command.type == "text") {
            const auto ascii = Json{{"text", command.value}}.dump(-1, ' ', true);
            const std::wstring params(ascii.begin(), ascii.end());
            callCdp(webview.Get(), L"Input.insertText", params.c_str());
            continue;
        }
        if (command.type == "key") {
            const bool enter = command.value == "Enter";
            const std::wstring key(command.value.begin(), command.value.end());
            const auto base = L"\"key\":\"" + key + L"\",\"code\":\"" + key +
                L"\",\"windowsVirtualKeyCode\":" + std::to_wstring(previewKeyCode(command.value));
            const auto down = std::wstring(enter ? L"{\"type\":\"keyDown\",\"text\":\"\\r\"," :
                L"{\"type\":\"rawKeyDown\",") + base + L"}";
            const auto up = L"{\"type\":\"keyUp\"," + base + L"}";
            const auto weak = weak_from_this();
            callCdp(webview.Get(), L"Input.dispatchKeyEvent", down.c_str(),
                Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
                    [weak, up](HRESULT result, LPCWSTR) -> HRESULT {
                        if (const auto window = weak.lock(); SUCCEEDED(result) && window && window->webview)
                            callCdp(window->webview.Get(), L"Input.dispatchKeyEvent", up.c_str());
                        return S_OK;
                    }).Get());
            continue;
        }
        Json event{{"x", x}, {"y", y}};
        if (command.type == "hover" || command.type == "leave") {
            if (command.type == "leave") {
                event["x"] = -1;
                event["y"] = -1;
            }
            event.update(Json{{"type", "mouseMoved"}, {"button", "none"}, {"buttons", 0}});
            mouseEvent(webview.Get(), event);
        } else if (command.type == "wheel") {
            event.update(Json{{"type", "mouseWheel"}, {"deltaX", 0}, {"deltaY", command.delta}});
            mouseEvent(webview.Get(), event);
        } else {
            const bool right = command.type == "rightClick";
            const bool down = command.type == "down";
            const bool up = command.type == "up";
            const bool move = command.type == "move";
            const auto now = Clock::now();
            if (right) {
                lastClickCount = 0;
                menuAnchorX = x;
                menuAnchorY = y;
                menuViewportWidth = (bounds.right - bounds.left) / scale;
                menuViewportHeight = (bounds.bottom - bounds.top) / scale;
                menuDeadline = now + std::chrono::seconds(2);
            } else if (down || command.type == "click") {
                const bool second = lastClickCount == 1 && now - lastClick <=
                    std::chrono::milliseconds(GetDoubleClickTime()) &&
                    std::abs(x - lastClickX) <= doubleClickX && std::abs(y - lastClickY) <= doubleClickY;
                pressCount = second ? 2 : 1;
                pressX = x;
                pressY = y;
                dragged = false;
            }
            if (move || up) dragged = dragged || std::abs(x - pressX) > doubleClickX ||
                std::abs(y - pressY) > doubleClickY;
            if (up || command.type == "click") {
                lastClickCount = dragged ? 0 : pressCount;
                lastClick = now;
                lastClickX = x;
                lastClickY = y;
            }
            event.update(Json{{"type", move ? "mouseMoved" : up ? "mouseReleased" : "mousePressed"},
                {"button", move ? "none" : right ? "right" : "left"},
                {"buttons", up ? 0 : right ? 2 : 1}, {"clickCount", move ? 0 : right ? 1 : pressCount}});
            mouseEvent(webview.Get(), event);
            if (command.type == "click" || right) {
                event["type"] = "mouseReleased";
                event["buttons"] = 0;
                mouseEvent(webview.Get(), event);
            }
        }
    }
}

void Window::stop() {
    closeMenu();
    {
        std::lock_guard lock(mutex);
        hwnd = nullptr;
        input.clear();
        jpeg.reset();
    }
    updated.notify_all();
    app.stop();
    audio.stop();
    if (controller) controller->Close();
    webview.Reset();
    controller.Reset();
    std::lock_guard lock(activeMutex);
    if (active.get() == this) active.reset();
}

LRESULT CALLBACK addressProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id, DWORD_PTR) {
    if (message == WM_CHAR && wparam == VK_RETURN) {
        SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(goButton, BN_CLICKED), 0);
        return 0;
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, addressProc, id);
    return DefSubclassProc(hwnd, message, wparam, lparam);
}

void drawHistoryButton(const DRAWITEMSTRUCT& item) {
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    RECT rect = item.rcItem;
    DrawFrameControl(item.hDC, &rect, DFC_BUTTON,
        DFCS_BUTTONPUSH | (pressed ? DFCS_PUSHED : 0) | (disabled ? DFCS_INACTIVE : 0));

    // The viewer's history buttons use the same 16-by-16 silhouette.
    std::array<POINT, 9> arrow{{{2, 8}, {7, 3}, {8, 4}, {5, 7}, {14, 7},
        {14, 9}, {5, 9}, {8, 12}, {7, 13}}};
    const LONG x = rect.left + (rect.right - rect.left - 16) / 2 + pressed;
    const LONG y = rect.top + (rect.bottom - rect.top - 16) / 2 + pressed;
    for (auto& point : arrow) {
        point.x = x + (item.CtlID == forwardButton ? 16 - point.x : point.x);
        point.y += y;
    }
    const auto brush = SelectObject(item.hDC, GetSysColorBrush(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
    const auto pen = SelectObject(item.hDC, GetStockObject(NULL_PEN));
    Polygon(item.hDC, arrow.data(), static_cast<int>(arrow.size()));
    SelectObject(item.hDC, pen);
    SelectObject(item.hDC, brush);

    if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
        InflateRect(&rect, -3, -3);
        DrawFocusRect(item.hDC, &rect);
    }
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    const auto window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!window) return DefWindowProcW(hwnd, message, wparam, lparam);
    const auto keepAlive = window->shared_from_this();
    switch (message) {
    case WM_CREATE: {
        window->hwnd = hwnd;
        const auto viewerLabel = control(hwnd, L"STATIC", L"Viewer URL", 0);
        MoveWindow(viewerLabel, 6, 6, 76, 18, TRUE);
        window->viewer = control(hwnd, L"EDIT", window->viewerUrl.c_str(), ES_READONLY | ES_AUTOHSCROLL);
        if (window->targetApp) {
            window->status = control(hwnd, L"STATIC",
                L"Keep the selected app visible. Close this preview to stop sharing.", SS_LEFT);
            window->layout();
            SetTimer(hwnd, 1, 250, nullptr);
            return 0;
        }
        window->address = control(hwnd, L"EDIT", L"", ES_AUTOHSCROLL);
        SetWindowSubclass(window->address, addressProc, 1, 0);
        control(hwnd, L"BUTTON", L"Back", BS_OWNERDRAW | WS_DISABLED | WS_TABSTOP, backButton);
        control(hwnd, L"BUTTON", L"Forward", BS_OWNERDRAW | WS_DISABLED | WS_TABSTOP, forwardButton);
        control(hwnd, L"BUTTON", L"Go", BS_PUSHBUTTON, goButton);
        window->status = control(hwnd, L"STATIC", L"Starting WebView2...", SS_LEFT);
        window->layout();
        SetTimer(hwnd, 1, 33, nullptr);
        return 0;
    }
    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED) window->layout();
        return 0;
    case WM_MOVE:
        if (window->controller) window->controller->NotifyParentWindowPositionChanged();
        return 0;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(lparam);
        if (item.CtlID != backButton && item.CtlID != forwardButton) break;
        drawHistoryButton(item);
        return TRUE;
    }
    case WM_COMMAND:
        if (HIWORD(wparam) == BN_CLICKED) {
            const auto id = LOWORD(wparam);
            if (id == goButton) window->navigate();
            else if (id == backButton || id == forwardButton) window->navigateHistory(id == forwardButton);
        }
        return 0;
    case WM_TIMER:
        if (window->targetApp) window->app.maintainPointer();
        else window->capture();
        return 0;
    case inputMessage:
        window->sendInput();
        return 0;
    case appStatusMessage: {
        window->app.stop();
        window->audio.stop();
        std::lock_guard lock(window->mutex);
        SetWindowTextW(window->status, window->appError.c_str());
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        window->stop();
        return 0;
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

std::string previewResource(int id) {
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
    const auto data = resource ? LoadResource(module, resource) : nullptr;
    if (!data) throw Error(500, "Browser viewer is missing");
    return {static_cast<const char*>(LockResource(data)), SizeofResource(module, resource)};
}

bool sendPreviewFrame(ovapi::Response& response, const std::string* frame) {
    // A big-endian length precedes the payload. Zero marks an idle stream.
    const auto size = htonl(frame ? static_cast<unsigned long>(frame->size()) : 0);
    try {
        response.fileChunk(std::string(reinterpret_cast<const char*>(&size), sizeof(size)));
        if (frame) response.fileChunk(*frame);
        return true;
    } catch (const std::runtime_error&) {
        return false;
    }
}

void stream(Window& window, ovapi::Response& response, const std::atomic<bool>& stopping, bool audio = false) {
    if (audio && !window.audio.ready()) throw Error(503, "Windows browser audio is unavailable");
    struct Viewer {
        Window& window;
        unsigned& count;
        Viewer(Window& value, unsigned& viewers) : window(value), count(viewers) {
            std::lock_guard lock(window.mutex);
            if (!window.hwnd) throw Error(503, "Browser preview is closed");
            if (count >= 3) throw Error(429, "3 viewer connections are open. Close unused viewer tabs to continue.");
            ++count;
        }
        ~Viewer() {
            std::lock_guard lock(window.mutex);
            --count;
        }
    } viewer(window, audio ? window.audioViewers : window.viewers);
    response.beginBinary("application/octet-stream");
    if (audio) {
        uint64_t cursor = 0;
        std::string pcm;
        while (window.audio.read(cursor, pcm, stopping))
            if (!sendPreviewFrame(response, pcm.empty() ? nullptr : &pcm)) return;
        return;
    }
    std::shared_ptr<const std::string> sent;
    while (!stopping) {
        std::shared_ptr<const std::string> frame;
        {
            std::unique_lock lock(window.mutex);
            window.updated.wait_for(lock, std::chrono::seconds(1), [&]{
                return !window.hwnd || !window.appError.empty() || stopping || (window.jpeg && window.jpeg != sent);
            });
            if (!window.hwnd || !window.appError.empty() || stopping) return;
            if (window.jpeg != sent) frame = window.jpeg;
        }
        if (!sendPreviewFrame(response, frame.get())) return;
        if (frame) sent = std::move(frame);
    }
}
}

static void openPreview(HWND parent, const std::wstring& webXrUrl, const std::filesystem::path& profile,
                        HWND target) {
    if (const auto window = current()) {
        if (window->targetApp != target)
            throw std::runtime_error("Close the active server window before starting another server");
        ShowWindow(window->hwnd, SW_RESTORE);
        SetForegroundWindow(window->hwnd);
        return;
    }
    WNDCLASSW cls{};
    cls.lpfnWndProc = windowProc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    cls.lpszClassName = windowClass;
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Cannot register the browser preview window");
    auto window = std::make_shared<Window>();
    window->token = newToken();
    window->profile = profile.wstring();
    window->targetApp = target;
    const std::wstring path(std::begin(route) + 1, std::end(route) - 1);
    window->viewerUrl = webXrUrl + path;
    const auto hwnd = CreateWindowExW(0, windowClass,
        target ? L"ChatR800ZZ PC Window Server" : L"ChatR800ZZ PC Browser Server", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, target ? 635 : 1100, target ? 106 : 760,
        parent, nullptr, cls.hInstance, window.get());
    if (!hwnd) throw std::runtime_error("Cannot open the browser preview window");
    {
        std::lock_guard lock(activeMutex);
        active = window;
    }
    ShowWindow(hwnd, SW_SHOWNORMAL);
    try {
        window->start();
    } catch (...) {
        DestroyWindow(hwnd);
        throw;
    }
}

void open(HWND parent, const std::wstring& webXrUrl, const std::filesystem::path& profile) {
    openPreview(parent, webXrUrl, profile, nullptr);
}

void openSelectedWindow(HWND parent, const std::wstring& webXrUrl, HWND selected) {
    if (selected) openPreview(parent, webXrUrl, {}, selected);
}

void openAppWindow(HWND parent, const std::wstring& webXrUrl) {
    if (current()) throw std::runtime_error("Close the active server window before starting PC Window Server");
    openSelectedWindow(parent, webXrUrl, selectAppWindow(parent));
}

void close() {
    if (const auto window = current()) DestroyWindow(window->hwnd);
}

void serve(const std::string& method, const std::string& path, const std::string& authorization,
           const Json& body, ovapi::Response& response, const std::atomic<bool>& stopping, bool samePc) {
    if (path == shortRoute) {
        if (method != "GET" && method != "HEAD") throw Error(405, "Unsupported browser preview method");
        response.redirect(route);
        return;
    }
    const auto endpoint = path.substr(sizeof(route) - 1);
    if ((method == "GET" || method == "HEAD") && endpoint == "check") {
        response.bytes("text/html; charset=utf-8", R"HTML(<!doctype html>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ChatR800ZZ HTTPS check</title>
<h1>Windows page opened</h1>
<p>Close this tab, return to the viewer, and select Connect.</p>)HTML");
        return;
    }
    if ((method == "GET" || method == "HEAD") && (endpoint.empty() || endpoint == "frames.js")) {
        if (endpoint.empty()) {
            constexpr char frameMarker[] = "/* preview-frame-stream */";
            constexpr char audioMarker[] = "/* preview-audio-player */";
            auto document = previewResource(IDR_BROWSER_PREVIEW);
            document.replace(document.find(frameMarker), sizeof(frameMarker) - 1, previewResource(IDR_BROWSER_PREVIEW_STREAM));
            document.replace(document.find(audioMarker), sizeof(audioMarker) - 1, previewResource(IDR_BROWSER_PREVIEW_AUDIO));
            response.bytes("text/html; charset=utf-8", document);
        } else response.bytes("text/javascript; charset=utf-8", previewResource(IDR_BROWSER_PREVIEW_STREAM));
        return;
    }
    if (endpoint != "frame" && endpoint != "stream" && endpoint != "audio" &&
        endpoint != "input" && endpoint != "connect")
        throw Error(404, "Browser preview endpoint not found");
    const auto window = current();
    if (!window) throw Error(503, "Start PC Browser Server or PC Window Server in ChatR800ZZ");
    if (endpoint == "connect") {
        if (method != "POST") throw Error(405, "Unsupported browser preview method");
        {
            std::lock_guard lock(window->mutex);
            if (!window->hwnd || !window->appError.empty())
                throw Error(503, "Preview source is unavailable");
        }
        response.json(200, {{"token", window->token}, {"samePc", samePc},
            {"source", window->targetApp ? "window" : "browser"},
            {"rightClick", true}});
        return;
    }
    if (authorization != "Bearer " + window->token) throw Error(401, "Connect to PC Browser Server or PC Window Server");
    if ((endpoint == "stream" || endpoint == "audio") && method == "GET") {
        stream(*window, response, stopping, endpoint == "audio");
        return;
    }
    if (endpoint == "frame" && method == "GET") {
        std::shared_ptr<const std::string> jpeg;
        {
            std::lock_guard lock(window->mutex);
            if (!window->hwnd) throw Error(503, "Browser preview is closed");
            window->requested = Clock::now();
            jpeg = window->jpeg;
        }
        if (!jpeg) response.empty();
        else response.bytes("image/jpeg", *jpeg);
        return;
    }
    if (endpoint != "input" || method != "POST") throw Error(405, "Unsupported browser preview method");
    Input command;
    command.type = body.at("type").get<std::string>();
    const bool history = command.type == "back" || command.type == "forward";
    if (window->targetApp && (command.type == "navigate" || command.type == "resize" ||
                              command.type == "scrollbar" || history))
        throw Error(400, "This command is unavailable when sharing an app window");
    if (command.type == "text" || command.type == "navigate") {
        command.value = body.at(command.type == "text" ? "text" : "url").get<std::string>();
        if (command.value.empty() || command.value.size() > 4096 || command.value.find('\0') != std::string::npos)
            throw Error(400, "Invalid browser preview text or URL");
    } else if (command.type == "resize") {
        command.width = body.at("width").get<int>();
        command.height = body.at("height").get<int>();
        if (command.width < 320 || command.width > 4096 || command.height < 200 || command.height > 2160)
            throw Error(400, "Invalid browser preview size");
    } else if (command.type == "scrollbar") {
        command.delta = body.at("delta").get<double>();
        if (!std::isfinite(command.delta) || std::abs(command.delta) > 1)
            throw Error(400, "Invalid browser preview scrollbar movement");
    } else if (command.type == "key") {
        command.value = body.at("key").get<std::string>();
        if (!previewKeyCode(command.value))
            throw Error(400, "Unsupported browser preview key");
    } else if (command.type != "leave" && !history) {
        if (command.type != "click" && command.type != "rightClick" && command.type != "wheel" && command.type != "down" &&
            command.type != "move" && command.type != "up" && command.type != "hover")
            throw Error(400, "Invalid browser preview input");
        command.x = body.at("x").get<double>();
        command.y = body.at("y").get<double>();
        if (command.type == "wheel") command.delta = body.at("delta").get<double>();
        if (!std::isfinite(command.x) || !std::isfinite(command.y) ||
            command.x < 0 || command.x > 1 || command.y < 0 || command.y > 1 ||
            !std::isfinite(command.delta) || std::abs(command.delta) > 1000)
            throw Error(400, "Invalid browser preview coordinates");
    }
    {
        std::lock_guard lock(window->mutex);
        if (!window->hwnd || (!window->jpeg && !history)) throw Error(503, "Browser preview is not ready");
        if (window->input.size() == 32) throw Error(429, "Browser input queue is full");
        const bool notify = window->input.empty();
        window->input.push_back(std::move(command));
        if (notify && !PostMessageW(window->hwnd, inputMessage, 0, 0)) {
            window->input.clear();
            throw Error(503, "Browser preview window is unavailable");
        }
    }
    response.empty();
}
}
