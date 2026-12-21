#define NOMINMAX
#include "app_window_preview.hpp"
#include "resource.h"
#include <d3d11.h>
#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <wincodec.h>
#include <winver.h>
#include <cwchar>
#include <cstring>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <optional>
#include <chrono>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace browser_preview {

struct MenuPopup {
    HWND handle;
    RECT screen;
    RECT fitted;
    bool nativeMenu;
};

struct MenuHit {
    HWND handle;
    POINT offset;
};

struct AppPopupState {
    std::atomic<ULONGLONG> watchOwnedUntil{0};
    std::mutex mutex;
    std::vector<MenuPopup> shown;
    SIZE displayedSize{};
    HWND failed{};
    ULONGLONG failedSince = 0;
    bool failedPopupCancelled = false;
    std::optional<POINT> menuAnchor;
    ULONGLONG anchorDeadline = 0;
    HWND anchoredMenu{};

    void setMenuAnchor(std::optional<POINT> point) {
        std::lock_guard lock(mutex);
        menuAnchor = point;
        anchorDeadline = GetTickCount64() + 1500;
        anchoredMenu = nullptr;
    }

    std::optional<POINT> anchorFor(HWND menu) {
        std::lock_guard lock(mutex);
        if (!menuAnchor) return {};
        if ((anchoredMenu && anchoredMenu != menu) || (!anchoredMenu && GetTickCount64() >= anchorDeadline)) {
            menuAnchor.reset();
            anchoredMenu = nullptr;
            return {};
        }
        if (menu) anchoredMenu = menu;
        return menu ? menuAnchor : std::nullopt;
    }

    bool watchingOwned() const { return GetTickCount64() < watchOwnedUntil.load(); }

    bool isShown(HWND popup) {
        std::lock_guard lock(mutex);
        return std::any_of(shown.begin(), shown.end(), [popup](const auto& window) { return window.handle == popup; });
    }

    std::optional<MenuHit> displayedMenuAt(double x, double y) {
        std::lock_guard lock(mutex);
        if (shown.empty()) return {};
        const POINT pixel{static_cast<LONG>(std::lround(x * (displayedSize.cx - 1))),
                          static_cast<LONG>(std::lround(y * (displayedSize.cy - 1)))};
        for (const auto& menu : shown) {
            if (PtInRect(&menu.fitted, pixel))
                return MenuHit{menu.handle, {pixel.x - menu.fitted.left, pixel.y - menu.fitted.top}};
        }
        return {};
    }

    void publish(std::vector<MenuPopup> windows, SIZE size, HWND failedPopup, HWND target) {
        {
            std::lock_guard lock(mutex);
            shown = std::move(windows);
            displayedSize = size;
        }
        const auto now = GetTickCount64();
        if (failedPopup != failed) {
            failed = failedPopup;
            failedSince = now;
            failedPopupCancelled = false;
        }
        if (failed && !failedPopupCancelled && now - failedSince >= 650) {
            failedPopupCancelled = true;
            PostMessageW(failedPopup, WM_CANCELMODE, 0, 0);
            PostMessageW(target, WM_CANCELMODE, 0, 0);
        }
    }
};

namespace {
using namespace winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
using winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;
using ::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess;

bool available(HWND window, DWORD process) {
    DWORD actual{}, affinity{};
    return IsWindowVisible(window) && GetWindowThreadProcessId(window, &actual) && actual == process &&
        (!GetWindowDisplayAffinity(window, &affinity) || affinity == WDA_NONE);
}

std::wstring appName(DWORD pid) {
    const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return L"Unknown app";
    std::wstring executable(32768, L'\0');
    auto length = static_cast<DWORD>(executable.size());
    const auto found = QueryFullProcessImageNameW(process, 0, executable.data(), &length);
    CloseHandle(process);
    if (!found || !length) return L"Unknown app";
    executable.resize(length);

    DWORD unused{};
    const auto size = GetFileVersionInfoSizeW(executable.c_str(), &unused);
    std::vector<BYTE> version(size);
    if (size && GetFileVersionInfoW(executable.c_str(), 0, size, version.data())) {
        struct Translation { WORD language, codePage; };
        void* data{};
        UINT bytes{};
        if (VerQueryValueW(version.data(), L"\\VarFileInfo\\Translation", &data, &bytes)) {
            const auto translations = static_cast<const Translation*>(data);
            for (UINT i = 0; i < bytes / sizeof(Translation); ++i) {
                wchar_t key[64]{};
                swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription",
                    static_cast<unsigned>(translations[i].language), static_cast<unsigned>(translations[i].codePage));
                void* description{};
                UINT characters{};
                if (VerQueryValueW(version.data(), key, &description, &characters) && characters > 1)
                    return static_cast<const wchar_t*>(description);
            }
        }
    }

    auto filename = executable.substr(executable.find_last_of(L'\\') + 1);
    if (filename.size() > 4 && _wcsicmp(filename.c_str() + filename.size() - 4, L".exe") == 0)
        filename.resize(filename.size() - 4);
    return filename;
}

struct PickerList {
    HWND handle;
    HDC dc;
    int contentWidth{};
};

BOOL CALLBACK addWindow(HWND window, LPARAM listContext) {
    DWORD pid{}, cloaked{};
    GetWindowThreadProcessId(window, &pid);
    if (!IsWindowVisible(window) || pid == GetCurrentProcessId() ||
        (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ||
        (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked))
        return TRUE;
    const auto capacity = GetWindowTextLengthW(window) + 1;
    if (capacity <= 1) return TRUE;
    std::wstring title(static_cast<size_t>(capacity), L'\0');
    const auto length = GetWindowTextW(window, title.data(), capacity);
    if (!length) return TRUE;
    title.resize(length);
    const auto label = appName(pid) + L" - " + title;
    auto& list = *reinterpret_cast<PickerList*>(listContext);
    const auto index = SendMessageW(list.handle, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    if (index >= 0) {
        SendMessageW(list.handle, LB_SETITEMDATA, index, reinterpret_cast<LPARAM>(window));
        SIZE text{};
        if (list.dc && GetTextExtentPoint32W(list.dc, label.c_str(), static_cast<int>(label.size()), &text))
            list.contentWidth = std::max(list.contentWidth, static_cast<int>(text.cx) + 8);
    }
    return TRUE;
}

void layoutPicker(HWND dialog) {
    RECT client{}, units{6, 19, 51, 12}, footer{6, 4, 0, 0};
    GetClientRect(dialog, &client);
    MapDialogRect(dialog, &units);
    MapDialogRect(dialog, &footer);
    const auto margin = units.left;
    const auto listTop = units.top;
    const auto buttonWidth = units.right;
    const auto buttonHeight = units.bottom;
    const auto buttonY = client.bottom - footer.top - buttonHeight;
    const auto cancelX = client.right - margin - buttonWidth;
    MoveWindow(GetDlgItem(dialog, IDC_APP_WINDOW_HINT), margin, footer.top, client.right - 2 * margin,
        listTop - 2 * footer.top, TRUE);
    MoveWindow(GetDlgItem(dialog, IDC_APP_WINDOWS), margin, listTop, client.right - 2 * margin,
        buttonY - listTop - footer.top, TRUE);
    MoveWindow(GetDlgItem(dialog, IDOK), cancelX - margin - buttonWidth, buttonY, buttonWidth, buttonHeight, TRUE);
    MoveWindow(GetDlgItem(dialog, IDCANCEL), cancelX, buttonY, buttonWidth, buttonHeight, TRUE);
}

INT_PTR CALLBACK picker(HWND dialog, UINT message, WPARAM command, LPARAM parameter) {
    const auto list = GetDlgItem(dialog, IDC_APP_WINDOWS);
    if (message == WM_INITDIALOG) {
        const auto dc = GetDC(list);
        const auto font = reinterpret_cast<HFONT>(SendMessageW(list, WM_GETFONT, 0, 0));
        const auto previous = dc && font ? SelectObject(dc, font) : nullptr;
        PickerList items{list, dc};
        EnumWindows(addWindow, reinterpret_cast<LPARAM>(&items));
        if (previous) SelectObject(dc, previous);
        if (dc) ReleaseDC(list, dc);
        SendMessageW(list, LB_SETHORIZONTALEXTENT, items.contentWidth, 0);
        EnableWindow(GetDlgItem(dialog, IDOK), SendMessageW(list, LB_GETCOUNT, 0, 0) > 0);
        SendMessageW(list, LB_SETCURSEL, 0, 0);
        layoutPicker(dialog);
        return TRUE;
    }
    if (message == WM_GETMINMAXINFO) {
        RECT minimum{0, 0, 235, 112};
        if (!MapDialogRect(dialog, &minimum)) return FALSE;
        AdjustWindowRectEx(&minimum, static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_STYLE)), FALSE,
            static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_EXSTYLE)));
        const auto limits = reinterpret_cast<MINMAXINFO*>(parameter);
        limits->ptMinTrackSize = {minimum.right - minimum.left, minimum.bottom - minimum.top};
        return TRUE;
    }
    if (message == WM_SIZE && list && command != SIZE_MINIMIZED) {
        layoutPicker(dialog);
        return TRUE;
    }
    if (message == WM_COMMAND) {
        if (LOWORD(command) == IDCANCEL) {
            EndDialog(dialog, 0);
            return TRUE;
        }
        if (LOWORD(command) == IDOK ||
            (LOWORD(command) == IDC_APP_WINDOWS && HIWORD(command) == LBN_DBLCLK)) {
            const auto index = SendMessageW(list, LB_GETCURSEL, 0, 0);
            if (index != LB_ERR) EndDialog(dialog, SendMessageW(list, LB_GETITEMDATA, index, 0));
            return TRUE;
        }
    }
    return FALSE;
}

std::string encodeJpeg(IWICImagingFactory* wic, UINT width, UINT height, const D3D11_MAPPED_SUBRESOURCE& pixels, const WICRect* crop = nullptr) {
    winrt::com_ptr<IWICBitmap> bitmap;
    winrt::check_hresult(wic->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppBGRA,
        pixels.RowPitch, pixels.RowPitch * height, static_cast<BYTE*>(pixels.pData), bitmap.put()));
    winrt::com_ptr<IWICBitmapClipper> clipper;
    IWICBitmapSource* source = bitmap.get();
    if (crop) {
        winrt::check_hresult(wic->CreateBitmapClipper(clipper.put()));
        winrt::check_hresult(clipper->Initialize(bitmap.get(), crop));
        source = clipper.get();
    }
    winrt::com_ptr<IWICFormatConverter> converter;
    winrt::check_hresult(wic->CreateFormatConverter(converter.put()));
    winrt::check_hresult(converter->Initialize(source, GUID_WICPixelFormat24bppBGR,
        WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));

    winrt::com_ptr<IStream> stream;
    winrt::check_hresult(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()));
    winrt::com_ptr<IWICBitmapEncoder> encoder;
    winrt::check_hresult(wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, encoder.put()));
    winrt::check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
    winrt::com_ptr<IWICBitmapFrameEncode> frame;
    winrt::check_hresult(encoder->CreateNewFrame(frame.put(), nullptr));
    winrt::check_hresult(frame->Initialize(nullptr));
    winrt::check_hresult(frame->WriteSource(converter.get(), nullptr));
    winrt::check_hresult(frame->Commit());
    winrt::check_hresult(encoder->Commit());

    STATSTG size{};
    winrt::check_hresult(stream->Stat(&size, STATFLAG_NONAME));
    std::string jpeg(static_cast<size_t>(size.cbSize.QuadPart), '\0');
    winrt::check_hresult(stream->Seek({}, STREAM_SEEK_SET, nullptr));
    winrt::check_hresult(stream->Read(jpeg.data(), static_cast<ULONG>(jpeg.size()), nullptr));
    return jpeg;
}

struct GdiFrame {
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap{};
    HGDIOBJ original{};
    void* pixels{};
    LONG width{}, height{};

    ~GdiFrame() {
        releaseBitmap();
        if (dc) DeleteDC(dc);
    }

    void releaseBitmap() {
        if (!bitmap) return;
        SelectObject(dc, original);
        DeleteObject(bitmap);
        bitmap = nullptr;
    }

    void resize(LONG newWidth, LONG newHeight) {
        if (bitmap && width == newWidth && height == newHeight) return;
        releaseBitmap();
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = newWidth;
        info.bmiHeader.biHeight = -newHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!bitmap) winrt::throw_last_error();
        original = SelectObject(dc, bitmap);
        width = newWidth;
        height = newHeight;
    }
};


bool viewBounds(HWND target, RECT& bounds) {
    return SUCCEEDED(DwmGetWindowAttribute(target, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof bounds)) ||
        GetWindowRect(target, &bounds);
}

std::vector<MenuPopup> menuPopups(HWND target, const RECT& view, bool includeOwned = false,
                                  AppPopupState* state = nullptr) {
    std::vector<MenuPopup> popups;
    DWORD process{};
    const auto thread = GetWindowThreadProcessId(target, &process);
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    const bool nativeMenu = thread && GetGUIThreadInfo(thread, &info) && (info.flags & GUI_INMENUMODE) &&
        GetAncestor(info.hwndMenuOwner, GA_ROOT) == target;
    if (!nativeMenu && state) state->anchorFor(nullptr);
    if (!nativeMenu && !includeOwned) return popups;
    struct Enumeration {
        HWND target;
        DWORD thread;
        DWORD process;
        const RECT& view;
        std::vector<MenuPopup>& popups;
        bool nativeMenu, includeOwned;
    } enumeration{target, thread, process, view, popups, nativeMenu, includeOwned};
    EnumWindows([](HWND window, LPARAM data) -> BOOL {
        auto& state = *reinterpret_cast<Enumeration*>(data);
        DWORD process{}, affinity{};
        const auto thread = GetWindowThreadProcessId(window, &process);
        if (process != state.process || window == state.target || !IsWindowVisible(window) ||
            (GetWindowDisplayAffinity(window, &affinity) && affinity != WDA_NONE)) return TRUE;
        wchar_t name[32]{};
        GetClassNameW(window, name, ARRAYSIZE(name));
        const bool native = state.nativeMenu && thread == state.thread && !wcscmp(name, L"#32768");
        if (!native) {
            auto style = GetWindowLongPtrW(window, GWL_STYLE);
            if (!state.includeOwned || !(style & WS_POPUP) || (style & (WS_CAPTION | WS_THICKFRAME))) return TRUE;
            auto owner = GetWindow(window, GW_OWNER);
            while (owner && owner != state.target) owner = GetWindow(owner, GW_OWNER);
            if (!owner) return TRUE;
        }
        RECT screen{};
        if (!GetWindowRect(window, &screen)) return TRUE;
        const auto& bounds = state.view;
        const LONG width = std::min(screen.right - screen.left, bounds.right - bounds.left);
        const LONG height = std::min(screen.bottom - screen.top, bounds.bottom - bounds.top);
        if (width <= 0 || height <= 0) return TRUE;
        const LONG left = std::clamp(screen.left, bounds.left, bounds.right - width);
        const LONG top = std::clamp(screen.top, bounds.top, bounds.bottom - height);
        state.popups.push_back({window, screen, {left, top, left + width, top + height}, native});
        return TRUE;
    }, reinterpret_cast<LPARAM>(&enumeration));

    if (state && nativeMenu) {
        const auto root = std::find_if(popups.rbegin(), popups.rend(), [](const MenuPopup& popup) {
            return popup.nativeMenu;
        });
        const auto anchor = state->anchorFor(root == popups.rend() ? nullptr : root->handle);
        if (anchor) {
            const LONG offsetX = anchor->x - root->screen.left;
            const LONG offsetY = anchor->y - root->screen.top;
            for (auto& popup : popups) {
                if (!popup.nativeMenu) continue;
                const LONG width = popup.fitted.right - popup.fitted.left;
                const LONG height = popup.fitted.bottom - popup.fitted.top;
                const LONG x = std::clamp(popup.screen.left + offsetX, view.left, view.right - width);
                const LONG y = std::clamp(popup.screen.top + offsetY, view.top, view.bottom - height);
                popup.fitted = {x, y, x + width, y + height};
            }
        }
    }
    return popups;
}

bool popupHasPixels(const GdiFrame& menu) {
    const auto* pixels = static_cast<const uint32_t*>(menu.pixels);
    const LONG dx = std::max(1L, menu.width / 24), dy = std::max(1L, menu.height / 24);
    for (LONG y = 0; y < menu.height; y += dy) {
        for (LONG x = 0; x < menu.width; x += dx) {
            if (pixels[static_cast<size_t>(y) * menu.width + x] & 0xffffff) return true;
        }
    }
    return false;
}

bool drawPopups(const std::vector<MenuPopup>& popups, GdiFrame& destination, GdiFrame& menu, LONG left, LONG top,
                const RECT& displayed, AppPopupState& state, HWND target) {
    std::vector<MenuPopup> shown;
    HWND failed = nullptr;
    for (auto it = popups.rbegin(); it != popups.rend(); ++it) {
        const auto& popup = *it;
        if (!popup.nativeMenu) state.watchOwnedUntil = GetTickCount64() + 2000;
        if (!destination.dc || !menu.dc || IsHungAppWindow(popup.handle)) {
            failed = popup.handle;
            continue;
        }
        menu.resize(popup.screen.right - popup.screen.left, popup.screen.bottom - popup.screen.top);
        const auto print = [&](UINT flags) {
            PatBlt(menu.dc, 0, 0, menu.width, menu.height, BLACKNESS);
            const bool drawn = PrintWindow(popup.handle, menu.dc, flags) != FALSE;
            GdiFlush();
            return drawn && popupHasPixels(menu);
        };
        if ((!print(0) && !print(PW_RENDERFULLCONTENT)) ||
            !BitBlt(destination.dc, popup.fitted.left - left, popup.fitted.top - top,
            popup.fitted.right - popup.fitted.left, popup.fitted.bottom - popup.fitted.top, menu.dc, 0, 0, SRCCOPY)) {
            if (IsWindowVisible(popup.handle)) failed = popup.handle;
            continue;
        }
        auto paintedPopup = popup;
        OffsetRect(&paintedPopup.fitted, -displayed.left, -displayed.top);
        shown.push_back(paintedPopup);
    }
    const bool painted = !shown.empty();
    if (painted) GdiFlush();
    std::reverse(shown.begin(), shown.end());
    state.publish(std::move(shown), {displayed.right - displayed.left, displayed.bottom - displayed.top},
        failed, target);
    return painted;
}

void capture(HWND target, DWORD process, HANDLE stop, AppPopupState& popups, const std::function<void(std::string)>& publish,
             const std::function<void(const wchar_t*)>& failed) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!GraphicsCaptureSession::IsSupported()) winrt::throw_hresult(E_NOTIMPL);
    GraphicsCaptureItem item{nullptr};
    const auto interop = winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    winrt::check_hresult(interop->CreateForWindow(target, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(item)));

    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    auto result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr, 0, D3D11_SDK_VERSION, device.put(), nullptr, context.put());
    if (FAILED(result)) {
        device = nullptr;
        context = nullptr;
        winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, device.put(), nullptr, context.put()));
    }
    const auto dxgi = device.as<IDXGIDevice>();
    winrt::com_ptr<::IInspectable> inspectable;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.get(), inspectable.put()));
    const auto direct = inspectable.as<IDirect3DDevice>();
    winrt::com_ptr<IWICImagingFactory> wic;
    winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(wic.put())));

    auto size = item.Size();
    constexpr auto format = DirectXPixelFormat::B8G8R8A8UIntNormalized;
    auto pool = Direct3D11CaptureFramePool::CreateFreeThreaded(direct, format, 2, size);
    auto session = pool.CreateCaptureSession(item);
    session.IsCursorCaptureEnabled(false);
    session.StartCapture();

    winrt::com_ptr<ID3D11Texture2D> staging;
    GdiFrame composite, menu;
    bool menuWasPainted = false;
    while (WaitForSingleObject(stop, 33) == WAIT_TIMEOUT) {
        if (!available(target, process)) {
            failed(L"The selected window was closed or hidden.");
            break;
        }
        if (IsIconic(target)) continue;
        RECT view{};
        const auto menus = viewBounds(target, view) ? menuPopups(target, view, popups.watchingOwned(), &popups) : std::vector<MenuPopup>{};
        auto frame = pool.TryGetNextFrame();
        if (!frame && (!staging || (menus.empty() && !menuWasPainted))) continue;
        const auto width = static_cast<UINT>(size.Width), height = static_cast<UINT>(size.Height);
        if (frame) {
            if (auto newer = pool.TryGetNextFrame()) frame = std::move(newer);
            const auto content = frame.ContentSize();
            if (content.Width < 1 || content.Height < 1) continue;
            if (content.Width != size.Width || content.Height != size.Height) {
                frame.Close();
                size = content;
                staging = nullptr;
                pool.Recreate(direct, format, 2, size);
                continue;
            }
            winrt::com_ptr<ID3D11Texture2D> source;
            winrt::check_hresult(frame.Surface().as<IDirect3DDxgiInterfaceAccess>()->GetInterface(
                __uuidof(ID3D11Texture2D), source.put_void()));
            if (!staging) {
                D3D11_TEXTURE2D_DESC description{};
                source->GetDesc(&description);
                description.Width = width;
                description.Height = height;
                description.Usage = D3D11_USAGE_STAGING;
                description.BindFlags = 0;
                description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                description.MiscFlags = 0;
                winrt::check_hresult(device->CreateTexture2D(&description, nullptr, staging.put()));
            }
            const D3D11_BOX crop{0, 0, 0, width, height, 1};
            context->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, source.get(), 0, &crop);
        }
        D3D11_MAPPED_SUBRESOURCE pixels{};
        winrt::check_hresult(context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &pixels));
        std::string jpeg;
        try {
            menuWasPainted = false;
            if (!menus.empty() && composite.dc) {
                composite.resize(size.Width, size.Height);
                auto* destination = static_cast<BYTE*>(composite.pixels);
                const auto* source = static_cast<const BYTE*>(pixels.pData);
                for (UINT row = 0; row < height; ++row)
                    std::memcpy(destination + static_cast<size_t>(row) * width * 4,
                        source + static_cast<size_t>(row) * pixels.RowPitch, static_cast<size_t>(width) * 4);

                const RECT displayed{view.left, view.top, view.left + size.Width, view.top + size.Height};
                menuWasPainted = drawPopups(menus, composite, menu, view.left, view.top, displayed, popups, target);
                if (menuWasPainted) {
                    const D3D11_MAPPED_SUBRESOURCE combined{composite.pixels, width * 4, 0};
                    jpeg = encodeJpeg(wic.get(), width, height, combined);
                }
            }
            if (menus.empty()) popups.publish({}, {}, nullptr, target);
            if (!menuWasPainted) jpeg = encodeJpeg(wic.get(), width, height, pixels);
        } catch (...) {
            context->Unmap(staging.get(), 0);
            throw;
        }
        context->Unmap(staging.get(), 0);
        publish(std::move(jpeg));
    }
    session.Close();
    pool.Close();
}

void captureGdiWindow(HWND target, DWORD process, HANDLE stop, AppPopupState& popups, const std::function<void(std::string)>& publish,
                      const std::function<void(const wchar_t*)>& failed) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GdiFrame frame, menu;
    if (!frame.dc) winrt::throw_last_error();
    winrt::com_ptr<IWICImagingFactory> wic;
    winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(wic.put())));
    auto lastFrame = std::chrono::steady_clock::now();
    while (WaitForSingleObject(stop, 66) == WAIT_TIMEOUT) {
        if (!available(target, process)) {
            failed(L"The selected window was closed or hidden.");
            return;
        }
        if (IsIconic(target)) {
            lastFrame = std::chrono::steady_clock::now();
            continue;
        }
        RECT full{}, visible{};
        if (!GetWindowRect(target, &full)) continue;
        const LONG width = full.right - full.left, height = full.bottom - full.top;
        if (width <= 0 || height <= 0) continue;
        if (FAILED(DwmGetWindowAttribute(target, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof visible)) ||
            !IntersectRect(&visible, &visible, &full))
            visible = full;

        frame.resize(width, height);
        PatBlt(frame.dc, 0, 0, width, height, BLACKNESS);
        if (IsHungAppWindow(target)) continue;
        if (!PrintWindow(target, frame.dc, 0)) {
            if (std::chrono::steady_clock::now() - lastFrame > std::chrono::seconds(3))
                winrt::throw_hresult(E_FAIL);
            continue;
        }
        if (WaitForSingleObject(stop, 0) != WAIT_TIMEOUT) return;
        GdiFlush();
        drawPopups(menuPopups(target, visible, popups.watchingOwned(), &popups), frame, menu, full.left, full.top,
            visible, popups, target);
        const WICRect crop{visible.left - full.left, visible.top - full.top,
            visible.right - visible.left, visible.bottom - visible.top};
        const D3D11_MAPPED_SUBRESOURCE pixels{frame.pixels, static_cast<UINT>(width * 4), 0};
        publish(encodeJpeg(wic.get(), static_cast<UINT>(width), static_cast<UINT>(height), pixels, &crop));
        lastFrame = std::chrono::steady_clock::now();
    }
}

INPUT mouse(DWORD flags, LONG x = 0, LONG y = 0, DWORD data = 0) {
    INPUT event{};
    event.type = INPUT_MOUSE;
    event.mi.dx = x;
    event.mi.dy = y;
    event.mi.mouseData = data;
    event.mi.dwFlags = flags;
    return event;
}
INPUT key(WORD virtualKey, WORD scan, DWORD flags) {
    INPUT event{};
    event.type = INPUT_KEYBOARD;
    event.ki.wVk = virtualKey;
    event.ki.wScan = scan;
    event.ki.dwFlags = flags;
    return event;
}

}

HWND selectAppWindow(HWND owner) {
    const auto selected = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_APP_WINDOW_PREVIEW),
        owner, picker, 0);
    if (selected == -1) throw std::runtime_error("Cannot open the app window picker");
    return reinterpret_cast<HWND>(selected);
}

AppWindow::AppWindow() : popupState_(std::make_shared<AppPopupState>()) {}
AppWindow::~AppWindow() { stop(); }

void AppWindow::start(HWND target, std::function<void(std::string)> publish,
                      std::function<void(const wchar_t*)> failed) {
    target_ = target;
    GetWindowThreadProcessId(target, &process_);
    if (!process_ || !available(target_, process_)) throw std::runtime_error("The selected window is unavailable");
    if (IsIconic(target_)) ShowWindowAsync(target_, SW_SHOWNOACTIVATE);
    stopEvent_ = {CreateEventW(nullptr, TRUE, FALSE, nullptr), CloseHandle};
    if (!stopEvent_) throw std::runtime_error("Cannot start app window capture");
    thread_ = std::thread([target, process = process_, stop = stopEvent_, popups = popupState_,
                           publish = std::move(publish), failed = std::move(failed)] {
        try {
            winrt::init_apartment();
            try {
                try {
                    capture(target, process, stop.get(), *popups, publish, failed);
                } catch (const winrt::hresult_error& error) {
                    if (error.code() == E_ACCESSDENIED) throw;
                    if (WaitForSingleObject(stop.get(), 0) == WAIT_TIMEOUT)
                        captureGdiWindow(target, process, stop.get(), *popups, publish, failed);
                }
            } catch (...) {
                winrt::uninit_apartment();
                throw;
            }
            winrt::uninit_apartment();
        } catch (const winrt::hresult_error& e) {
            const auto message = L"Cannot capture the selected window. " + std::wstring(e.message());
            failed(message.c_str());
        } catch (...) {
            failed(L"Cannot capture the selected window.");
        }
    });
}

void AppWindow::releaseButton() {
    if (!buttonDown_) return;
    auto event = mouse(MOUSEEVENTF_LEFTUP);
    SendInput(1, &event, sizeof(INPUT));
    buttonDown_ = false;
}

namespace {

constexpr ULONGLONG hoverHold = 1500;
constexpr ULONGLONG actionHold = 500;
constexpr UINT layerFlags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING;

bool topmost(HWND window) {
    return (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}

HWND foregroundRoot() {
    return GetAncestor(GetForegroundWindow(), GA_ROOT);
}

bool selectNativePopupItem(HWND popup, POINT screen) {
    MENUBARINFO bar{};
    bar.cbSize = sizeof(bar);
    if (!GetMenuBarInfo(popup, OBJID_CLIENT, 0, &bar) || !bar.hMenu) return false;
    const int count = GetMenuItemCount(bar.hMenu);
    for (int index = 0; index < count; ++index) {
        RECT item{};
        if (!GetMenuItemRect(nullptr, bar.hMenu, index, &item) || !PtInRect(&item, screen)) continue;
        MENUITEMINFOW entry{};
        entry.cbSize = sizeof(entry);
        entry.fMask = MIIM_FTYPE | MIIM_STATE;
        if (!GetMenuItemInfoW(bar.hMenu, index, TRUE, &entry)) return false;
        if ((entry.fType & MFT_SEPARATOR) || (entry.fState & MFS_DISABLED)) return true;

        // The Win32 popup selects an item by position, then handles Enter in its own menu loop.
        constexpr UINT mnSelectItem = 0x01e5;
        DWORD_PTR result{};
        if (!SendMessageTimeoutW(popup, mnSelectItem, index, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 200, &result))
            return false;
        const auto state = GetMenuState(bar.hMenu, index, MF_BYPOSITION);
        if (state == static_cast<UINT>(-1) || !(state & MF_HILITE)) return false;
        return PostMessageW(popup, WM_KEYDOWN, VK_RETURN, 1) != FALSE;
    }
    return false;
}

bool postClientClick(HWND root, POINT screen, bool right, bool allowCovered = false) {
    auto child = WindowFromPoint(screen);
    if (!child || GetAncestor(child, GA_ROOT) != root) {
        if (!allowCovered) return false;
        child = root;
        while (true) {
            POINT local = screen;
            if (!ScreenToClient(child, &local)) return false;
            const auto next = ChildWindowFromPointEx(child, local, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
            if (!next || next == child) break;
            child = next;
        }
    }
    if (!IsWindowEnabled(child)) return false;
    RECT client{};
    if (!ScreenToClient(child, &screen) || !GetClientRect(child, &client) || !PtInRect(&client, screen)) return false;
    const auto position = MAKELPARAM(screen.x, screen.y);
    const UINT down = right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN;
    const UINT up = right ? WM_RBUTTONUP : WM_LBUTTONUP;
    return PostMessageW(child, down, right ? MK_RBUTTON : MK_LBUTTON, position) &&
        PostMessageW(child, up, 0, position);
}

}

void AppWindow::rememberLayer() {
    if (layer_.restoreAt) return;
    const auto neighbor = GetWindow(target_, GW_HWNDPREV);
    const bool wasTopmost = topmost(target_);
    const auto sameBand = neighbor && topmost(neighbor) == wasTopmost ? neighbor : nullptr;
    layer_ = {sameBand, foregroundRoot(), GetTickCount64() + actionHold, wasTopmost};
}

void AppWindow::restoreLayer() {
    const auto original = std::exchange(layer_, {});
    DWORD process{};
    if (!original.restoreAt || !GetWindowThreadProcessId(target_, &process) || process != process_) return;
    if (foregroundRoot() == target_ && original.previousForeground != target_ &&
        IsWindowVisible(original.previousForeground) && !IsIconic(original.previousForeground))
        SetForegroundWindow(original.previousForeground);
    const UINT flags = layerFlags | (IsHungAppWindow(target_) ? SWP_ASYNCWINDOWPOS : 0);
    if (!original.wasTopmost && topmost(target_))
        SetWindowPos(target_, HWND_NOTOPMOST, 0, 0, 0, 0, flags);
    if (IsWindow(original.previousNeighbor) && topmost(original.previousNeighbor) == original.wasTopmost &&
        GetWindow(target_, GW_HWNDPREV) != original.previousNeighbor)
        SetWindowPos(target_, original.previousNeighbor, 0, 0, 0, 0, flags);
}

void AppWindow::restorePopupLayer(HWND popup) const {
    DWORD process{};
    if (GetWindowThreadProcessId(popup, &process) && process == process_)
        SetWindowPos(popup, HWND_NOTOPMOST, 0, 0, 0, 0, layerFlags | SWP_ASYNCWINDOWPOS);
}

void AppWindow::maintainPointer() {
    const auto now = GetTickCount64();
    if (buttonDown_ && (now - lastPointerInput_ > 10000 || foregroundRoot() != target_)) releaseButton();
    RECT rect{};
    const auto menus = viewBounds(target_, rect)
        ? menuPopups(target_, rect, popupState_->watchingOwned(), popupState_.get()) : std::vector<MenuPopup>{};

    // A shared window can be temporarily topmost. Raise its menu without changing focus.
    std::vector<HWND> behind;
    for (HWND window = GetWindow(target_, GW_HWNDNEXT); window && behind.size() < menus.size();
         window = GetWindow(window, GW_HWNDNEXT)) {
        if (std::any_of(menus.begin(), menus.end(), [window](const auto& menu) { return menu.handle == window; }))
            behind.push_back(window);
    }
    for (auto it = behind.rbegin(); it != behind.rend(); ++it) {
        const auto popup = *it;
        if (IsHungAppWindow(popup)) continue;
        const bool promote = topmost(target_) && !topmost(popup);
        if (SetWindowPos(popup, promote ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0, layerFlags | SWP_ASYNCWINDOWPOS) &&
            promote && std::find(raisedPopups_.begin(), raisedPopups_.end(), popup) == raisedPopups_.end())
            raisedPopups_.push_back(popup);
    }

    auto keep = std::remove_if(raisedPopups_.begin(), raisedPopups_.end(), [&](HWND popup) {
        if (std::any_of(menus.begin(), menus.end(), [popup](const auto& menu) { return menu.handle == popup; }))
            return false;
        restorePopupLayer(popup);
        return true;
    });
    raisedPopups_.erase(keep, raisedPopups_.end());
    if (!buttonDown_ && layer_.restoreAt && now >= layer_.restoreAt && menus.empty()) restoreLayer();
}

void AppWindow::stop() {
    if (stopEvent_) SetEvent(stopEvent_.get());
    if (thread_.joinable()) {
        // PrintWindow can wait for the selected app. The worker owns its capture state.
        if (WaitForSingleObject(thread_.native_handle(), 250) == WAIT_OBJECT_0) thread_.join();
        else thread_.detach();
    }
    stopEvent_.reset();
    releaseButton();
    for (const auto popup : raisedPopups_) restorePopupLayer(popup);
    raisedPopups_.clear();
    restoreLayer();
    target_ = nullptr;
    menuOpeningUntil_ = 0;
    nativeMenuClickUntil_ = 0;
}

void AppWindow::input(std::string_view type, std::string_view value, double x, double y, double delta) {
    const auto now = GetTickCount64();
    if ((type == "hover" || type == "move") && now < nativeMenuClickUntil_) return;
    if (type == "hover" && now < menuOpeningUntil_) return;
    if (type == "leave") {
        if (layer_.restoreAt && !buttonDown_)
            layer_.restoreAt = std::min(layer_.restoreAt, now + actionHold);
        return;
    }
    if ((type == "up" || type == "move") && !buttonDown_) return;
    if (!available(target_, process_) || IsIconic(target_)) {
        releaseButton();
        return;
    }
    if (type == "down" || type == "move") lastPointerInput_ = now;
    if (type == "text") {
        if (foregroundRoot() != target_) {
            releaseButton();
            rememberLayer();
            if (!SetForegroundWindow(target_) || foregroundRoot() != target_) return;
        }
        if (layer_.restoreAt) layer_.restoreAt = now + actionHold;
    }
    if (type == "key") {
        const WORD code = previewKeyCode(value);
        if (!code) return;
        HWND receiver = target_;
        const auto thread = GetWindowThreadProcessId(target_, nullptr);
        GUITHREADINFO gui{};
        gui.cbSize = sizeof(gui);
        if (GetGUIThreadInfo(thread, &gui) && GetAncestor(gui.hwndFocus, GA_ROOT) == target_)
            receiver = gui.hwndFocus;
        RECT rect{};
        if (viewBounds(target_, rect)) {
            const auto menus = menuPopups(target_, rect, popupState_->watchingOwned(), popupState_.get());
            if (!menus.empty() && popupState_->isShown(menus.front().handle)) receiver = menus.front().handle;
        }
        const DWORD extended = code == VK_DELETE || (code >= VK_LEFT && code <= VK_DOWN) ? KEYEVENTF_EXTENDEDKEY : 0;
        if (foregroundRoot() != target_ && receiver == target_) {
            rememberLayer();
            SetForegroundWindow(target_);
        }
        UINT sent = 0;
        if (foregroundRoot() == target_) {
            INPUT events[]{key(code, 0, extended), key(code, 0, extended | KEYEVENTF_KEYUP)};
            sent = SendInput(ARRAYSIZE(events), events, sizeof(INPUT));
        }
        if (!sent && IsWindowVisible(receiver)) {
            const auto scan = MapVirtualKeyW(code, MAPVK_VK_TO_VSC);
            const auto flags = static_cast<LPARAM>(1 | (scan << 16) | (extended ? (1u << 24) : 0));
            if (PostMessageW(receiver, WM_KEYDOWN, code, flags))
                PostMessageW(receiver, WM_KEYUP, code, flags | 0xc0000000u);
        } else if (sent == 1) {
            auto release = key(code, 0, extended | KEYEVENTF_KEYUP);
            SendInput(1, &release, sizeof(INPUT));
        }
        if (layer_.restoreAt) layer_.restoreAt = now + actionHold;
        return;
    }
    if (type == "text") {
        const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
            value.data(), static_cast<int>(value.size()), nullptr, 0);
        if (!length) return;
        std::wstring text(static_cast<size_t>(length), L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
            value.data(), static_cast<int>(value.size()), text.data(), length);
        for (const auto character : text) {
            if (foregroundRoot() != target_) break;
            INPUT events[]{key(0, character, KEYEVENTF_UNICODE), key(0, character, KEYEVENTF_UNICODE | KEYEVENTF_KEYUP)};
            SendInput(ARRAYSIZE(events), events, sizeof(INPUT));
        }
        return;
    }
    if (type == "resize" || type == "navigate" || type == "scrollbar") return;

    const auto oldDpi = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RECT bounds{};
    if (!viewBounds(target_, bounds) || bounds.right <= bounds.left || bounds.bottom <= bounds.top) {
        if (oldDpi) SetThreadDpiAwarenessContext(oldDpi);
        releaseButton();
        return;
    }
    POINT point{bounds.left + static_cast<LONG>(std::lround(x * (bounds.right - bounds.left - 1))),
                bounds.top + static_cast<LONG>(std::lround(y * (bounds.bottom - bounds.top - 1)))};
    const auto menus = menuPopups(target_, bounds, popupState_->watchingOwned(), popupState_.get());
    HWND expected = target_;
    bool nativePopup = false;
    if (const auto presented = popupState_->displayedMenuAt(x, y)) {
        const auto live = std::find_if(menus.begin(), menus.end(), [&](const auto& menu) {
            return menu.handle == presented->handle;
        });
        if (live == menus.end() || presented->offset.x >= live->screen.right - live->screen.left ||
            presented->offset.y >= live->screen.bottom - live->screen.top) {
            if (oldDpi) SetThreadDpiAwarenessContext(oldDpi);
            if (type == "up") releaseButton();
            return;
        }
        point = {live->screen.left + presented->offset.x, live->screen.top + presented->offset.y};
        expected = live->handle;
        nativePopup = live->nativeMenu;
    } else if (std::any_of(menus.begin(), menus.end(), [&](const auto& menu) { return PtInRect(&menu.fitted, point); })) {
        if (oldDpi) SetThreadDpiAwarenessContext(oldDpi);
        if (type == "up") releaseButton();
        return;
    }
    const bool leftPress = type == "down" || type == "click";
    if (nativePopup && leftPress && selectNativePopupItem(expected, point)) {
        if (oldDpi) SetThreadDpiAwarenessContext(oldDpi);
        nativeMenuClickUntil_ = now + 150;
        if (layer_.restoreAt) layer_.restoreAt = now + actionHold;
        return;
    }
    const auto hitTarget = [&] { return GetAncestor(WindowFromPoint(point), GA_ROOT) == expected; };
    const auto foreground = foregroundRoot();
    const bool startsClick = type == "click" || type == "rightClick" || type == "down";
    const auto foregroundOwner = GetAncestor(foreground, GA_ROOTOWNER);
    RECT foregroundBounds{}, overlap{};
    const bool coveredByForeground = !layer_.restoreAt && foreground != target_ && foregroundOwner != target_ &&
        GetWindowRect(foreground, &foregroundBounds) && IntersectRect(&overlap, &bounds, &foregroundBounds);
    if (type == "hover" && expected == target_ && !menus.empty()) {
        if (oldDpi) SetThreadDpiAwarenessContext(oldDpi);
        return;
    }
    if (menus.empty() && (!hitTarget() || coveredByForeground) && !IsHungAppWindow(target_)) {
        rememberLayer();
        SetWindowPos(target_, HWND_TOP, 0, 0, 0, 0, layerFlags);
        if (!hitTarget() || (coveredByForeground && topmost(foreground) && !topmost(target_)))
            SetWindowPos(target_, HWND_TOPMOST, 0, 0, 0, 0, layerFlags);
    } else if (startsClick && expected == target_ && foreground != target_) {
        rememberLayer();
    }
    if (type == "rightClick" && menus.empty() && foreground != target_ && hitTarget())
        SetForegroundWindow(target_);
    const bool overTarget = hitTarget();
    const auto left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const auto width = GetSystemMetrics(SM_CXVIRTUALSCREEN), height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (!overTarget && leftPress && expected != target_ && !nativePopup) {
        // The viewer received this popup above the app even if the desktop point is covered.
        releaseButton();
        if (postClientClick(expected, point, false, true) && layer_.restoreAt)
            layer_.restoreAt = now + actionHold;
        if (oldDpi) SetThreadDpiAwarenessContext(oldDpi);
        return;
    }
    if (oldDpi) SetThreadDpiAwarenessContext(oldDpi);
    if (!overTarget || width <= 1 || height <= 1) {
        if (type == "up") releaseButton();
        return;
    }

    const auto flags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    INPUT events[3]{mouse(flags, MulDiv(point.x - left, 65535, width - 1),
                          MulDiv(point.y - top, 65535, height - 1))};
    UINT count = 1;
    if (type == "click" || (type == "down" && !buttonDown_)) events[count++] = mouse(MOUSEEVENTF_LEFTDOWN);
    if (type == "click" || type == "up") events[count++] = mouse(MOUSEEVENTF_LEFTUP);
    if (type == "rightClick") {
        menuOpeningUntil_ = now + 200;
        popupState_->setMenuAnchor(std::nullopt);
        popupState_->watchOwnedUntil = now + 2000;
        events[count++] = mouse(MOUSEEVENTF_RIGHTDOWN);
        events[count++] = mouse(MOUSEEVENTF_RIGHTUP);
    }
    if (type == "wheel") events[count++] = mouse(MOUSEEVENTF_WHEEL, 0, 0,
        static_cast<DWORD>(-std::lround(delta)));
    const auto sent = SendInput(count, events, sizeof(INPUT));
    bool delivered = sent != 0;
    if (type == "rightClick" && sent == 0 && expected == target_) {
        // Some desktops reject injected mouse input even though the target still accepts window messages.
        const auto dpi = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        // A posted right click does not move the physical cursor. Keep its menu near the viewer's click.
        popupState_->setMenuAnchor(point);
        delivered = postClientClick(target_, point, true);
        if (!delivered) popupState_->setMenuAnchor(std::nullopt);
        if (dpi) SetThreadDpiAwarenessContext(dpi);
    } else if (sent == 0 && leftPress && expected != target_ && !nativePopup) {
        const auto dpi = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        delivered = postClientClick(expected, point, false);
        if (dpi) SetThreadDpiAwarenessContext(dpi);
    }
    if (delivered && layer_.restoreAt) layer_.restoreAt = now + (type == "hover" ? hoverHold : actionHold);
    if (type == "rightClick" && sent == 2) {
        auto release = mouse(MOUSEEVENTF_RIGHTUP);
        SendInput(1, &release, sizeof(INPUT));
    }
    if (type == "down" && sent == 2) buttonDown_ = true;
    if (type == "click" && sent == 2) buttonDown_ = true;
    if (type == "up" || type == "click") {
        if (sent == count) buttonDown_ = false;
        else releaseButton();
    }
}

}
