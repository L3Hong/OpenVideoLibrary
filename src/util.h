#pragma once

#include <windows.h>

#include <string>

namespace ovl {

std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& s);

// Directory that contains the running executable (no trailing slash).
std::wstring ExeDir();

// %LOCALAPPDATA%\OpenVideoLibraryCpp, created on demand.
std::wstring AppDataDir();

// Builds a file:/// URL for a local path.
std::wstring FileUrl(const std::wstring& path);

std::wstring GetWindowTextString(HWND hwnd);

// Scales a 96-DPI pixel value to the DPI of the given window.
int Scale(HWND hwnd, int px);

// Lowercase host of an http(s) URL, or empty.
std::wstring UrlHost(const std::wstring& url);

// True if host equals domain or is a subdomain of it.
bool HostMatches(const std::wstring& host, const std::wstring& domain);

}  // namespace ovl
