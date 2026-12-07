#pragma once

#include "api_server.hpp"
#include <windows.h>

namespace browser_preview {
inline constexpr char route[] = "/b/";
inline constexpr char shortRoute[] = "/b";
void open(HWND parent, const std::wstring& webXrUrl, const std::filesystem::path& profile);
void openAppWindow(HWND parent, const std::wstring& webXrUrl);
void openSelectedWindow(HWND parent, const std::wstring& webXrUrl, HWND selected);
void close();
void serve(const std::string& method, const std::string& path, const std::string& authorization,
           const ovapi::Json& body, ovapi::Response& response, const std::atomic<bool>& stopping, bool samePc);
}
