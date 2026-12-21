#pragma once

#include <windows.h>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace browser_preview {

inline WORD previewKeyCode(std::string_view key) {
    if (key == "Enter") return VK_RETURN;
    if (key == "Backspace") return VK_BACK;
    if (key == "Escape") return VK_ESCAPE;
    if (key == "Delete") return VK_DELETE;
    if (key == "ArrowLeft") return VK_LEFT;
    if (key == "ArrowRight") return VK_RIGHT;
    if (key == "ArrowUp") return VK_UP;
    if (key == "ArrowDown") return VK_DOWN;
    return 0;
}

HWND selectAppWindow(HWND owner);
struct AppPopupState;

class AppWindow {
public:
    AppWindow();
    ~AppWindow();
    void start(HWND target, std::function<void(std::string)> publish,
               std::function<void(const wchar_t*)> failed);
    void stop();
    void maintainPointer();
    void input(std::string_view type, std::string_view value, double x, double y, double delta);

private:
    HWND target_{};
    DWORD process_{};
    std::shared_ptr<void> stopEvent_;
    const std::shared_ptr<AppPopupState> popupState_;
    std::thread thread_;
    bool buttonDown_ = false;
    ULONGLONG lastPointerInput_{};
    ULONGLONG nativeMenuClickUntil_{};
    ULONGLONG menuOpeningUntil_{};
    std::vector<HWND> raisedPopups_;
    struct WindowLayer {
        HWND previousNeighbor{};
        HWND previousForeground{};
        ULONGLONG restoreAt{};
        bool wasTopmost{};
    } layer_;
    void releaseButton();
    void rememberLayer();
    void restoreLayer();
    void restorePopupLayer(HWND popup) const;
};

}
