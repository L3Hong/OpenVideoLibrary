#include "util.h"

#include <shlobj.h>
#include <wininet.h>

#include <algorithm>
#include <vector>

namespace ovl {

std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

std::string WideToUtf8(const std::wstring& s) {
  if (s.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
  return out;
}

std::wstring ExeDir() {
  std::vector<wchar_t> buf(MAX_PATH);
  for (;;) {
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n < buf.size()) break;
    buf.resize(buf.size() * 2);
  }
  std::wstring path(buf.data());
  auto slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? path : path.substr(0, slash);
}

std::wstring AppDataDir() {
  PWSTR base = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) {
    dir = std::wstring(base) + L"\\OpenVideoLibraryCpp";
    CoTaskMemFree(base);
  } else {
    dir = ExeDir() + L"\\userdata";
  }
  SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
  return dir;
}

std::wstring FileUrl(const std::wstring& path) {
  std::wstring p = path;
  std::replace(p.begin(), p.end(), L'\\', L'/');
  std::wstring out = L"file:///";
  for (wchar_t c : p) {
    if (c == L' ') out += L"%20";
    else if (c == L'#') out += L"%23";
    else out += c;
  }
  return out;
}

std::wstring GetWindowTextString(HWND hwnd) {
  int len = GetWindowTextLengthW(hwnd);
  std::wstring s(len + 1, L'\0');
  GetWindowTextW(hwnd, s.data(), len + 1);
  s.resize(len);
  return s;
}

int Scale(HWND hwnd, int px) {
  UINT dpi = hwnd ? GetDpiForWindow(hwnd) : 96;
  if (dpi == 0) dpi = 96;
  return MulDiv(px, static_cast<int>(dpi), 96);
}

std::wstring UrlHost(const std::wstring& url) {
  URL_COMPONENTSW parts{};
  parts.dwStructSize = sizeof(parts);
  wchar_t host[256] = {};
  parts.lpszHostName = host;
  parts.dwHostNameLength = 256;
  if (!InternetCrackUrlW(url.c_str(), 0, 0, &parts)) return {};
  std::wstring h(host);
  std::transform(h.begin(), h.end(), h.begin(), ::towlower);
  return h;
}

bool HostMatches(const std::wstring& host, const std::wstring& domain) {
  if (host == domain) return true;
  return host.size() > domain.size() &&
         host.compare(host.size() - domain.size(), domain.size(), domain) == 0 &&
         host[host.size() - domain.size() - 1] == L'.';
}

}  // namespace ovl
