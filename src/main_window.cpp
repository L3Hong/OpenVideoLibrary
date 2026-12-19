#include "main_window.h"

#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <algorithm>
#include <cwctype>
#include <fstream>

#include "include/cef_app.h"
#include "resource.h"
#include "util.h"

namespace ovl {
namespace {

constexpr wchar_t kClassName[] = L"OpenVideoLibraryCppWindow";
constexpr wchar_t kAppName[] = L"Open Video Library";

// VS Code Dark+ palette.
constexpr COLORREF kToolbarColor = RGB(0x18, 0x18, 0x18);
constexpr COLORREF kPanelColor = RGB(0x1e, 0x1e, 0x1e);
constexpr COLORREF kInputColor = RGB(0x25, 0x25, 0x26);
constexpr COLORREF kButtonColor = RGB(0x2d, 0x2d, 0x30);
constexpr COLORREF kButtonHoverColor = RGB(0x3e, 0x3e, 0x42);
constexpr COLORREF kAccentColor = RGB(0x00, 0x7a, 0xcc);
constexpr COLORREF kAccentHoverColor = RGB(0x1c, 0x97, 0xea);
constexpr COLORREF kBorderColor = RGB(0x3c, 0x3c, 0x3c);
constexpr COLORREF kTextColor = RGB(0xcc, 0xcc, 0xcc);
constexpr COLORREF kActiveTextColor = RGB(0xff, 0xff, 0xff);
constexpr COLORREF kMutedColor = RGB(0x85, 0x85, 0x85);

enum ControlId : int {
  IDC_BACK = 100, IDC_FORWARD, IDC_RELOAD, IDC_HOME, IDC_ADDRESS, IDC_GO, IDC_TOOLBAR_DOWNLOAD,
  IDC_TAB_BROWSER, IDC_TAB_LIBRARY, IDC_TAB_DOWNLOADS, IDC_FOCUS,
  IDC_SEARCH = 200, IDC_IMPORT, IDC_PLAY, IDC_REMOVE, IDC_REVEAL, IDC_LIST, IDC_LIBSTATUS,
  IDC_URL_LABEL = 300, IDC_URL, IDC_USE_CURRENT, IDC_QUALITY_LABEL, IDC_QUALITY, IDC_FOLDER_LABEL,
  IDC_FOLDER, IDC_BROWSE, IDC_RIGHTS, IDC_DOWNLOAD, IDC_CANCEL, IDC_OPEN_FOLDER, IDC_UPDATE_YTDLP, IDC_PROGRESS, IDC_LOG, IDC_NOTE,
};

struct Quality {
  const wchar_t* label;
  int height;
};
constexpr Quality kQualities[] = {
    {L"Best available", 0}, {L"2160p", 2160}, {L"1440p", 1440}, {L"1080p", 1080},
    {L"720p", 720},         {L"480p", 480},   {L"360p", 360},
};

std::wstring FormatSize(uint64_t bytes) {
  const wchar_t* units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
  double v = static_cast<double>(bytes);
  int u = 0;
  while (v >= 1024.0 && u < 4) { v /= 1024.0; ++u; }
  wchar_t buf[64];
  swprintf_s(buf, u == 0 ? L"%.0f %s" : L"%.1f %s", v, units[u]);
  return buf;
}

std::wstring DefaultDownloadFolder() {
  PWSTR base = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &base))) {
    dir = std::wstring(base) + L"\\Open Video Library";
    CoTaskMemFree(base);
  } else {
    dir = ExeDir() + L"\\downloads";
  }
  return dir;
}

std::wstring Trim(const std::wstring& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::iswspace(s[a])) ++a;
  while (b > a && std::iswspace(s[b - 1])) --b;
  return s.substr(a, b - a);
}

}  // namespace

MainWindow::MainWindow() = default;

MainWindow::~MainWindow() {
  if (client_) client_->Detach();
  if (font_) DeleteObject(font_);
  if (darkBrush_) DeleteObject(darkBrush_);
  if (panelBrush_) DeleteObject(panelBrush_);
  if (inputBrush_) DeleteObject(inputBrush_);
  if (borderBrush_) DeleteObject(borderBrush_);
}

bool MainWindow::Create(HINSTANCE instance, int show, const std::wstring& initialUrl,
                        const std::wstring& mediaTestOut) {
  instance_ = instance;
  initialUrl_ = initialUrl;
  mediaTestOut_ = mediaTestOut;
  darkBrush_ = CreateSolidBrush(kToolbarColor);
  panelBrush_ = CreateSolidBrush(kPanelColor);
  inputBrush_ = CreateSolidBrush(kInputColor);
  borderBrush_ = CreateSolidBrush(kBorderColor);

  WNDCLASSEXW wc{sizeof(wc)};
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = instance;
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP));
  wc.hIconSm = wc.hIcon;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kClassName;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(0, kClassName, kAppName, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                          CW_USEDEFAULT, CW_USEDEFAULT, 1280, 800, nullptr, nullptr, instance, this);
  if (!hwnd_) return false;

  BOOL dark = TRUE;
  if (FAILED(DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark)))) {
    DwmSetWindowAttribute(hwnd_, 19, &dark, sizeof(dark));
  }
  if (HMODULE ux = GetModuleHandleW(L"uxtheme.dll")) {
    using SetPreferredAppModeFn = int(WINAPI*)(int);
    using AllowDarkModeForWindowFn = BOOL(WINAPI*)(HWND, BOOL);
    if (auto setApp = reinterpret_cast<SetPreferredAppModeFn>(GetProcAddress(ux, MAKEINTRESOURCEA(135)))) setApp(2);
    if (auto allowWin = reinterpret_cast<AllowDarkModeForWindowFn>(GetProcAddress(ux, MAKEINTRESOURCEA(133)))) allowWin(hwnd_, TRUE);
  }
  SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

  // Size the first window relative to the monitor it opens on.
  HMONITOR mon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{sizeof(mi)};
  if (GetMonitorInfoW(mon, &mi)) {
    RECT work = mi.rcWork;
    int w = std::min<int>(Scale(hwnd_, 1440), (work.right - work.left) * 9 / 10);
    int h = std::min<int>(Scale(hwnd_, 900), (work.bottom - work.top) * 9 / 10);
    SetWindowPos(hwnd_, nullptr, work.left + ((work.right - work.left) - w) / 2,
                 work.top + ((work.bottom - work.top) - h) / 2, w, h, SWP_NOZORDER);
  }

  library_ = std::make_unique<Library>(ExeDir() + L"\\library.json");
  downloader_ = std::make_unique<Downloader>(hwnd_);

  CreateControls();
  ApplyFont();

  std::wstring loadError;
  library_->Load(&loadError);
  RefreshLibraryList();
  if (!loadError.empty()) SetLibraryStatus(loadError);

  DragAcceptFiles(hwnd_, TRUE);
  SetView(View::Browser);
  ShowWindow(hwnd_, show);
  UpdateWindow(hwnd_);
  CreateBrowser();
  return true;
}

// ---------------------------------------------------------------------------
// Controls

void MainWindow::CreateControls() {
  auto button = [&](const wchar_t* text, int id, DWORD extra = 0) {
    HWND h = CreateWindowExW(0, WC_BUTTONW, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | extra,
                             0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    SetWindowSubclass(h, BtnProc, id, reinterpret_cast<DWORD_PTR>(this));
    return h;
  };
  auto edit = [&](int id, DWORD extra = 0) {
    HWND h = CreateWindowExW(0, WC_EDITW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | extra,
                             0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    SetWindowTheme(h, L"DarkMode_Explorer", nullptr);
    SetWindowSubclass(h, EditProc, id, reinterpret_cast<DWORD_PTR>(this));
    return h;
  };
  auto label = [&](const wchar_t* text, int id) {
    return CreateWindowExW(0, WC_STATICW, text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS,
                           0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
  };

  // Toolbar.
  back_ = button(L"\u25C0", IDC_BACK);
  forward_ = button(L"\u25B6", IDC_FORWARD);
  reload_ = button(L"\u27F3", IDC_RELOAD);
  home_ = button(L"\u2302", IDC_HOME);
  address_ = edit(IDC_ADDRESS);
  SendMessageW(address_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search or enter a web address"));
  go_ = button(L"Go", IDC_GO);
  toolbarDownload_ = button(L"Download", IDC_TOOLBAR_DOWNLOAD);
  tabBrowser_ = button(L"Browser", IDC_TAB_BROWSER);
  tabLibrary_ = button(L"Library", IDC_TAB_LIBRARY);
  tabDownloads_ = button(L"Downloads", IDC_TAB_DOWNLOADS);
  focus_ = button(L"\u26F6 Focus", IDC_FOCUS);
  toolbar_ = {back_, forward_, reload_, home_, address_, go_, toolbarDownload_, tabBrowser_, tabLibrary_, tabDownloads_, focus_};

  HWND tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                              CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance_, nullptr);
  auto tip = [&](HWND ctl, const wchar_t* text) {
    TOOLINFOW ti{sizeof(ti)};
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = hwnd_;
    ti.uId = reinterpret_cast<UINT_PTR>(ctl);
    ti.lpszText = const_cast<wchar_t*>(text);
    SendMessageW(tips, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
  };
  tip(back_, L"Back (Alt+Left)");
  tip(forward_, L"Forward (Alt+Right)");
  tip(reload_, L"Reload (F5)");
  tip(home_, L"Home (Alt+Home)");
  tip(toolbarDownload_, L"Download the video on the current page");
  tip(focus_, L"Focus mode: browser only, full screen (F11, Esc to leave)");

  // Library view.
  search_ = edit(IDC_SEARCH);
  SendMessageW(search_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search titles"));
  import_ = button(L"Import videos\u2026", IDC_IMPORT);
  play_ = button(L"Play", IDC_PLAY);
  remove_ = button(L"Remove from library", IDC_REMOVE);
  reveal_ = button(L"Show in folder", IDC_REVEAL);
  list_ = CreateWindowExW(0, WC_LISTVIEWW, L"",
                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                          0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LIST)), instance_, nullptr);
  SetWindowTheme(list_, L"DarkMode_Explorer", nullptr);
  SetWindowSubclass(list_, ListProc, IDC_LIST, reinterpret_cast<DWORD_PTR>(this));
  ListView_SetExtendedListViewStyle(list_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
  ListView_SetBkColor(list_, kPanelColor);
  ListView_SetTextBkColor(list_, kPanelColor);
  ListView_SetTextColor(list_, kTextColor);
  const wchar_t* cols[] = {L"Title", L"Size", L"Location"};
  for (int i = 0; i < 3; ++i) {
    LVCOLUMNW c{};
    c.mask = LVCF_TEXT | LVCF_WIDTH;
    c.pszText = const_cast<wchar_t*>(cols[i]);
    c.cx = 100;
    ListView_InsertColumn(list_, i, &c);
  }
  libStatus_ = label(L"Drop video files here or use Import. Files stay where they are.", IDC_LIBSTATUS);
  libraryGroup_ = {search_, import_, play_, remove_, reveal_, list_, libStatus_};

  // Downloads view.
  urlLabel_ = label(L"Video link", IDC_URL_LABEL);
  url_ = edit(IDC_URL);
  SendMessageW(url_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"https:// video link"));
  useCurrent_ = button(L"Use current page", IDC_USE_CURRENT);
  qualityLabel_ = label(L"Quality", IDC_QUALITY_LABEL);
  quality_ = CreateWindowExW(0, WC_COMBOBOXW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                             0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_QUALITY)), instance_, nullptr);
  SetWindowTheme(quality_, L"DarkMode_CFD", nullptr);
  for (const auto& q : kQualities) SendMessageW(quality_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(q.label));
  SendMessageW(quality_, CB_SETCURSEL, 3, 0);  // 1080p
  folderLabel_ = label(L"Save to", IDC_FOLDER_LABEL);
  folder_ = edit(IDC_FOLDER);
  SetWindowTextW(folder_, DefaultDownloadFolder().c_str());
  browse_ = button(L"Browse\u2026", IDC_BROWSE);
  rights_ = CreateWindowExW(0, WC_BUTTONW, L"I own this video or have the rights holder's permission to download it",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 0, 0, hwnd_,
                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_RIGHTS)), instance_, nullptr);
  // Unthemed so the label can use the dark panel's light text colour.
  SetWindowTheme(rights_, L"", L"");
  download_ = button(L"Download", IDC_DOWNLOAD);
  cancel_ = button(L"Cancel", IDC_CANCEL);
  EnableWindow(cancel_, FALSE);
  openFolder_ = button(L"Open folder", IDC_OPEN_FOLDER);
  updateYtDlp_ = button(L"Update yt-dlp", IDC_UPDATE_YTDLP);
  progress_ = label(L"", IDC_PROGRESS);
  log_ = CreateWindowExW(0, WC_EDITW, L"",
                         WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_BORDER | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                         0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LOG)), instance_, nullptr);
  SetWindowTheme(log_, L"DarkMode_Explorer", nullptr);
  SendMessageW(log_, EM_SETLIMITTEXT, 4 * 1024 * 1024, 0);
  std::wstring tools = Downloader::FindTool(L"yt-dlp.exe");
  std::wstring ff = Downloader::FindTool(L"ffmpeg.exe");
  std::wstring note = L"Downloads use yt-dlp" + std::wstring(tools.empty() ? L" (not found)" : L"") +
                      L" and FFmpeg" + std::wstring(ff.empty() ? L" (not found)" : L"") +
                      L". Netflix, Prime Video, Disney+ and other DRM services play in the Browser tab only.";
  note_ = label(note.c_str(), IDC_NOTE);
  downloadsGroup_ = {urlLabel_, url_, useCurrent_, qualityLabel_, quality_, folderLabel_, folder_, browse_,
                     rights_, download_, cancel_, openFolder_, updateYtDlp_, progress_, log_, note_};
}

void MainWindow::ApplyFont() {
  if (font_) DeleteObject(font_);
  NONCLIENTMETRICSW ncm{sizeof(ncm)};
  SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, GetDpiForWindow(hwnd_));
  LOGFONTW lf = ncm.lfMessageFont;
  lf.lfHeight = -MulDiv(10, static_cast<int>(GetDpiForWindow(hwnd_)), 72);
  font_ = CreateFontIndirectW(&lf);
  EnumChildWindows(hwnd_, [](HWND child, LPARAM font) -> BOOL {
    SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(font), TRUE);
    return TRUE;
  }, reinterpret_cast<LPARAM>(font_));
}

// ---------------------------------------------------------------------------
// Browser

std::wstring MainWindow::HomeUrl() const { return FileUrl(ExeDir() + L"\\resources\\home.html"); }

void MainWindow::CreateBrowser() {
  client_ = new BrowserClient(this);
  RECT r = ContentRect();
  CefWindowInfo info;
  info.SetAsChild(hwnd_, CefRect(r.left, r.top, r.right - r.left, r.bottom - r.top));
  CefBrowserSettings settings;
  std::wstring startUrl = initialUrl_.empty() ? HomeUrl() : initialUrl_;
  CefBrowserHost::CreateBrowser(info, client_, startUrl, settings, nullptr, nullptr);
}

HWND MainWindow::BrowserHwnd() const {
  return browser_ ? browser_->GetHost()->GetWindowHandle() : nullptr;
}

void MainWindow::OnBrowserCreated(CefRefPtr<CefBrowser> browser) {
  browser_ = browser;
  Layout();
  SetView(view_);
}

void MainWindow::OnBrowserClosed() {
  browser_ = nullptr;
  CefQuitMessageLoop();
}

void MainWindow::OnAddress(const std::wstring& url) {
  lastUrl_ = url;
  bool home = url.rfind(HomeUrl(), 0) == 0 || url.rfind(L"data:", 0) == 0;
  if (GetFocus() != address_) SetWindowTextW(address_, home ? L"" : url.c_str());
}

void MainWindow::OnTitle(const std::wstring& title) {
  if (!mediaTestOut_.empty() && title.rfind(L"OVLPROBE:", 0) == 0) {
    std::string json = WideToUtf8(title.substr(9));
    std::ofstream out(mediaTestOut_, std::ios::binary | std::ios::trunc);
    out.write(json.data(), static_cast<std::streamsize>(json.size()));
    PostMessageW(hwnd_, WM_CLOSE, 0, 0);
    return;
  }
  pageTitle_ = title;
  UpdateTitle();
}

void MainWindow::OnLoadDone(CefRefPtr<CefBrowser> browser, const std::wstring&) {
  if (!mediaTestOut_.empty() && !mediaTestStarted_) {
    mediaTestStarted_ = true;
    SetTimer(hwnd_, 1, 3500, nullptr);
  }
}

void MainWindow::UpdateTitle() {
  std::wstring t = kAppName;
  if (view_ == View::Browser && !pageTitle_.empty() && pageTitle_.rfind(L"file:", 0) != 0 &&
      pageTitle_ != L"Open Video Library")
    t = pageTitle_ + L" \u2014 " + kAppName;
  SetWindowTextW(hwnd_, t.c_str());
}

void MainWindow::OnNavState(bool loading, bool canBack, bool canForward) {
  EnableWindow(back_, canBack);
  EnableWindow(forward_, canForward);
  SetWindowTextW(reload_, loading ? L"\u2715" : L"\u27F3");
}

void MainWindow::OnPageFullscreen(bool fullscreen) {
  pageFullscreen_ = fullscreen;
  if (fullscreen && view_ != View::Browser) SetView(View::Browser);
  UpdateFullscreen();
}

bool MainWindow::OnShortcut(const CefKeyEvent& event) {
  bool alt = (event.modifiers & EVENTFLAG_ALT_DOWN) != 0;
  bool ctrl = (event.modifiers & EVENTFLAG_CONTROL_DOWN) != 0;
  switch (event.windows_key_code) {
    case VK_F11:
      ToggleFocusMode();
      return true;
    case VK_ESCAPE:
      // Leave app focus mode; page fullscreen handles Esc itself.
      if (userFocus_ && !pageFullscreen_) {
        ToggleFocusMode();
        return true;
      }
      return false;
    case VK_F5:
      if (browser_) ctrl ? browser_->ReloadIgnoreCache() : browser_->Reload();
      return true;
    case VK_LEFT:
      if (alt && browser_) { browser_->GoBack(); return true; }
      return false;
    case VK_RIGHT:
      if (alt && browser_) { browser_->GoForward(); return true; }
      return false;
    case VK_HOME:
      if (alt) { GoHome(); return true; }
      return false;
    case 'L':
      if (ctrl && !fullscreenApplied_) {
        SetFocus(address_);
        SendMessageW(address_, EM_SETSEL, 0, -1);
        return true;
      }
      return false;
    case '1': case '2': case '3':
      if (ctrl) {
        SetView(event.windows_key_code == '1' ? View::Browser
                : event.windows_key_code == '2' ? View::Library : View::Downloads);
        return true;
      }
      return false;
  }
  return false;
}

void MainWindow::FocusBrowser() {
  if (browser_ && view_ == View::Browser) browser_->GetHost()->SetFocus(true);
}

std::wstring MainWindow::CurrentUrl() const {
  if (browser_) return browser_->GetMainFrame()->GetURL().ToWString();
  return lastUrl_;
}

void MainWindow::Navigate(const std::wstring& raw) {
  std::wstring input = Trim(raw);
  if (input.empty() || !browser_) return;
  std::wstring url;
  bool hasScheme = input.find(L"://") != std::wstring::npos || input.rfind(L"about:", 0) == 0 ||
                   input.rfind(L"data:", 0) == 0;
  bool looksLikeHost = input.find(L' ') == std::wstring::npos &&
                       (input.find(L'.') != std::wstring::npos || input.rfind(L"localhost", 0) == 0);
  if (hasScheme) {
    url = input;
  } else if (looksLikeHost) {
    url = L"https://" + input;
  } else {
    std::string q = WideToUtf8(input);
    std::wstring enc;
    const char* hex = "0123456789ABCDEF";
    for (unsigned char c : q) {
      if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') enc += static_cast<wchar_t>(c);
      else if (c == ' ') enc += L'+';
      else { enc += L'%'; enc += static_cast<wchar_t>(hex[c >> 4]); enc += static_cast<wchar_t>(hex[c & 15]); }
    }
    url = L"https://www.google.com/search?q=" + enc;
  }
  SetView(View::Browser);
  browser_->GetMainFrame()->LoadURL(url);
  FocusBrowser();
}

void MainWindow::GoHome() {
  if (!browser_) return;
  SetView(View::Browser);
  browser_->GetMainFrame()->LoadURL(HomeUrl());
  FocusBrowser();
}

// ---------------------------------------------------------------------------
// Focus mode / fullscreen

void MainWindow::ToggleFocusMode() {
  if (pageFullscreen_ && browser_) {
    // Leaving focus while a video is fullscreen also exits the page fullscreen.
    browser_->GetHost()->ExitFullscreen(true);
    pageFullscreen_ = false;
    userFocus_ = false;
  } else {
    userFocus_ = !userFocus_;
  }
  if (userFocus_) SetView(View::Browser);
  UpdateFullscreen();
}

void MainWindow::UpdateFullscreen() {
  bool want = userFocus_ || pageFullscreen_;
  if (want == fullscreenApplied_) {
    Layout();
    return;
  }
  fullscreenApplied_ = want;
  if (want) {
    savedPlacement_.length = sizeof(savedPlacement_);
    GetWindowPlacement(hwnd_, &savedPlacement_);
    savedStyle_ = GetWindowLongPtrW(hwnd_, GWL_STYLE);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    SetWindowLongPtrW(hwnd_, GWL_STYLE, (savedStyle_ & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
    for (HWND h : toolbar_) ShowWindow(h, SW_HIDE);
    SetWindowPos(hwnd_, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                 mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
  } else {
    SetWindowLongPtrW(hwnd_, GWL_STYLE, savedStyle_);
    for (HWND h : toolbar_) ShowWindow(h, SW_SHOW);
    SetWindowPlacement(hwnd_, &savedPlacement_);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
  }
  SetWindowTextW(focus_, userFocus_ ? L"\u26F6 Exit focus" : L"\u26F6 Focus");
  Layout();
  FocusBrowser();
}

// ---------------------------------------------------------------------------
// Layout

RECT MainWindow::ContentRect() const {
  RECT r;
  GetClientRect(hwnd_, &r);
  if (!fullscreenApplied_) r.top += Scale(hwnd_, 44);
  return r;
}

void MainWindow::Layout() {
  RECT client;
  GetClientRect(hwnd_, &client);
  const int pad = Scale(hwnd_, 6);
  const int h = Scale(hwnd_, 32);
  const int y = pad;

  if (!fullscreenApplied_) {
    HDWP dwp = BeginDeferWindowPos(16);
    int x = pad;
    const int nav = Scale(hwnd_, 36);
    for (HWND b : {back_, forward_, reload_, home_}) {
      dwp = DeferWindowPos(dwp, b, nullptr, x, y, nav, h, SWP_NOZORDER);
      x += nav + Scale(hwnd_, 2);
    }
    x += pad;
    const int tab = Scale(hwnd_, 90);
    const int focusW = Scale(hwnd_, 104);
    const int dlW = Scale(hwnd_, 112);
    const int goW = Scale(hwnd_, 44);
    int right = client.right - pad;
    dwp = DeferWindowPos(dwp, focus_, nullptr, right - focusW, y, focusW, h, SWP_NOZORDER);
    right -= focusW + Scale(hwnd_, 4);
    dwp = DeferWindowPos(dwp, toolbarDownload_, nullptr, right - dlW, y, dlW, h, SWP_NOZORDER);
    right -= dlW + pad * 2;
    for (HWND t : {tabDownloads_, tabLibrary_, tabBrowser_}) {
      dwp = DeferWindowPos(dwp, t, nullptr, right - tab, y, tab, h, SWP_NOZORDER);
      right -= tab + Scale(hwnd_, 2);
    }
    right -= pad;
    dwp = DeferWindowPos(dwp, go_, nullptr, right - goW, y, goW, h, SWP_NOZORDER);
    right -= goW + Scale(hwnd_, 4);
    dwp = DeferWindowPos(dwp, address_, nullptr, x, y + Scale(hwnd_, 2), std::max(0, right - x), h - Scale(hwnd_, 4),
                         SWP_NOZORDER);
    EndDeferWindowPos(dwp);
  }

  RECT content = ContentRect();
  if (HWND b = BrowserHwnd()) {
    SetWindowPos(b, nullptr, content.left, content.top, content.right - content.left, content.bottom - content.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
  }
  LayoutLibrary(content);
  LayoutDownloads(content);
  InvalidateRect(hwnd_, nullptr, TRUE);
}

void MainWindow::LayoutLibrary(const RECT& r) {
  const int m = Scale(hwnd_, 14);
  const int h = Scale(hwnd_, 30);
  const int gap = Scale(hwnd_, 8);
  int x = r.left + m, y = r.top + m;
  int searchW = Scale(hwnd_, 280);
  SetWindowPos(search_, nullptr, x, y, searchW, h, SWP_NOZORDER);
  x += searchW + gap;
  struct { HWND h; int w; } buttons[] = {
      {import_, 130}, {play_, 70}, {remove_, 160}, {reveal_, 120}};
  for (auto& b : buttons) {
    int w = Scale(hwnd_, b.w);
    SetWindowPos(b.h, nullptr, x, y, w, h, SWP_NOZORDER);
    x += w + gap;
  }
  int statusH = Scale(hwnd_, 26);
  int listTop = y + h + gap;
  int listH = std::max(0, static_cast<int>(r.bottom) - m - statusH - gap - listTop);
  int listW = std::max(0, static_cast<int>(r.right - r.left) - 2 * m);
  SetWindowPos(list_, nullptr, r.left + m, listTop, listW, listH, SWP_NOZORDER);
  SetWindowPos(libStatus_, nullptr, r.left + m, r.bottom - m - statusH, listW, statusH, SWP_NOZORDER);
  int sizeW = Scale(hwnd_, 90);
  int titleW = std::max(Scale(hwnd_, 160), listW * 2 / 5);
  ListView_SetColumnWidth(list_, 0, titleW);
  ListView_SetColumnWidth(list_, 1, sizeW);
  ListView_SetColumnWidth(list_, 2, std::max(Scale(hwnd_, 120), listW - titleW - sizeW - Scale(hwnd_, 24)));
}

void MainWindow::LayoutDownloads(const RECT& r) {
  const int m = Scale(hwnd_, 14);
  const int h = Scale(hwnd_, 30);
  const int gap = Scale(hwnd_, 8);
  const int labelW = Scale(hwnd_, 80);
  const int width = r.right - r.left - 2 * m;
  int x = r.left + m, y = r.top + m;

  int useW = Scale(hwnd_, 150);
  SetWindowPos(urlLabel_, nullptr, x, y, labelW, h, SWP_NOZORDER);
  SetWindowPos(url_, nullptr, x + labelW, y, std::max(0, width - labelW - useW - gap), h, SWP_NOZORDER);
  SetWindowPos(useCurrent_, nullptr, r.right - m - useW, y, useW, h, SWP_NOZORDER);
  y += h + gap;

  int qualityW = Scale(hwnd_, 150);
  int browseW = Scale(hwnd_, 100);
  SetWindowPos(qualityLabel_, nullptr, x, y, labelW, h, SWP_NOZORDER);
  SetWindowPos(quality_, nullptr, x + labelW, y, qualityW, Scale(hwnd_, 240), SWP_NOZORDER);
  int fx = x + labelW + qualityW + gap * 2;
  int folderLabelW = Scale(hwnd_, 60);
  SetWindowPos(folderLabel_, nullptr, fx, y, folderLabelW, h, SWP_NOZORDER);
  SetWindowPos(folder_, nullptr, fx + folderLabelW, y, std::max(0, static_cast<int>(r.right) - m - browseW - gap - fx - folderLabelW), h, SWP_NOZORDER);
  SetWindowPos(browse_, nullptr, r.right - m - browseW, y, browseW, h, SWP_NOZORDER);
  y += h + gap;

  SetWindowPos(rights_, nullptr, x, y, width, h, SWP_NOZORDER);
  y += h + gap;

  int btnW = Scale(hwnd_, 110);
  int openW = Scale(hwnd_, 116);
  int updW = Scale(hwnd_, 126);
  SetWindowPos(download_, nullptr, x, y, btnW, h, SWP_NOZORDER);
  SetWindowPos(cancel_, nullptr, x + btnW + gap, y, btnW, h, SWP_NOZORDER);
  SetWindowPos(openFolder_, nullptr, x + 2 * (btnW + gap), y, openW, h, SWP_NOZORDER);
  SetWindowPos(updateYtDlp_, nullptr, x + 2 * (btnW + gap) + openW + gap, y, updW, h, SWP_NOZORDER);
  int px = x + 2 * (btnW + gap) + openW + gap + updW + gap;
  SetWindowPos(progress_, nullptr, px, y, std::max(0, static_cast<int>(r.right) - m - px), h, SWP_NOZORDER);
  y += h + gap;

  int noteH = Scale(hwnd_, 26);
  SetWindowPos(log_, nullptr, x, y, width, std::max(0, static_cast<int>(r.bottom) - m - noteH - gap - y), SWP_NOZORDER);
  SetWindowPos(note_, nullptr, x, r.bottom - m - noteH, width, noteH, SWP_NOZORDER);
}

// ---------------------------------------------------------------------------
// Views

void MainWindow::ShowGroup(const std::vector<HWND>& group, bool show) {
  for (HWND h : group) ShowWindow(h, show ? SW_SHOW : SW_HIDE);
}

void MainWindow::SetView(View view) {
  view_ = view;
  if (view != View::Browser && userFocus_) {
    userFocus_ = false;
    UpdateFullscreen();
  }
  ShowGroup(libraryGroup_, view == View::Library);
  ShowGroup(downloadsGroup_, view == View::Downloads);
  if (HWND b = BrowserHwnd()) {
    ShowWindow(b, view == View::Browser ? SW_SHOW : SW_HIDE);
    browser_->GetHost()->WasHidden(view != View::Browser);
  }
  for (HWND t : {tabBrowser_, tabLibrary_, tabDownloads_}) InvalidateRect(t, nullptr, FALSE);
  for (HWND h : {address_, go_}) EnableWindow(h, TRUE);
  UpdateTitle();
  InvalidateRect(hwnd_, nullptr, TRUE);
  if (view == View::Browser) FocusBrowser();
  else if (view == View::Library) SetFocus(search_);
  else SetFocus(url_);
}

// ---------------------------------------------------------------------------
// Library

void MainWindow::RefreshLibraryList() {
  std::wstring q = GetWindowTextString(search_);
  auto matches = library_->Search(q);
  SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
  ListView_DeleteAllItems(list_);
  const auto& entries = library_->Entries();
  int row = 0;
  for (size_t idx : matches) {
    const auto& e = entries[idx];
    LVITEMW item{};
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = row;
    item.pszText = const_cast<wchar_t*>(e.title.c_str());
    item.lParam = static_cast<LPARAM>(idx);
    ListView_InsertItem(list_, &item);
    std::wstring size = FormatSize(e.size);
    ListView_SetItemText(list_, row, 1, size.data());
    ListView_SetItemText(list_, row, 2, const_cast<wchar_t*>(e.path.c_str()));
    ++row;
  }
  SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(list_, nullptr, TRUE);
}

int MainWindow::SelectedLibraryIndex() const {
  int sel = ListView_GetNextItem(list_, -1, LVNI_SELECTED);
  if (sel < 0) return -1;
  LVITEMW item{};
  item.mask = LVIF_PARAM;
  item.iItem = sel;
  ListView_GetItem(list_, &item);
  return static_cast<int>(item.lParam);
}

void MainWindow::SetLibraryStatus(const std::wstring& text) { SetWindowTextW(libStatus_, text.c_str()); }

void MainWindow::SaveLibrary() {
  std::wstring err;
  if (!library_->Save(&err)) SetLibraryStatus(err);
}

void MainWindow::ImportFiles(const std::vector<std::wstring>& files) {
  int added = 0;
  std::wstring lastReason;
  for (const auto& f : files) {
    std::wstring reason;
    if (library_->Import(f, &reason)) ++added;
    else lastReason = reason;
  }
  if (added) SaveLibrary();
  RefreshLibraryList();
  std::wstring msg = L"Added " + std::to_wstring(added) + (added == 1 ? L" video." : L" videos.");
  if (added < static_cast<int>(files.size()))
    msg += L" Skipped " + std::to_wstring(files.size() - added) + L": " + lastReason;
  SetLibraryStatus(msg);
}

// ---------------------------------------------------------------------------
// Downloads

void MainWindow::AppendLog(const std::wstring& line) {
  int len = GetWindowTextLengthW(log_);
  SendMessageW(log_, EM_SETSEL, len, len);
  std::wstring text = (len > 0 ? L"\r\n" : L"") + line;
  SendMessageW(log_, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
}

void MainWindow::StartDownload() {
  DownloadJob job;
  job.url = Trim(GetWindowTextString(url_));
  job.folder = Trim(GetWindowTextString(folder_));
  int q = static_cast<int>(SendMessageW(quality_, CB_GETCURSEL, 0, 0));
  job.maxHeight = (q >= 0 && q < static_cast<int>(std::size(kQualities))) ? kQualities[q].height : 0;
  if (job.folder.empty()) job.folder = DefaultDownloadFolder();
  bool confirmed = Button_GetCheck(rights_) == BST_CHECKED;
  std::wstring reason;
  if (!downloader_->Enqueue(job, confirmed, &reason)) {
    AppendLog(L"Not started: " + reason);
    MessageBoxW(hwnd_, reason.c_str(), kAppName, MB_ICONINFORMATION);
    return;
  }
  AppendLog(L"Queued: " + job.url);
  // The agreement covers one link; require it again for the next one.
  Button_SetCheck(rights_, BST_UNCHECKED);
}

void MainWindow::BrowseFolder() {
  IFileOpenDialog* dlg = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
  DWORD opts = 0;
  dlg->GetOptions(&opts);
  dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  if (SUCCEEDED(dlg->Show(hwnd_))) {
    IShellItem* item = nullptr;
    if (SUCCEEDED(dlg->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        SetWindowTextW(folder_, path);
        CoTaskMemFree(path);
      }
      item->Release();
    }
  }
  dlg->Release();
}

// ---------------------------------------------------------------------------
// Commands

void MainWindow::OnCommand(int id, int code, HWND ctl) {
  switch (id) {
    case IDC_BACK: if (browser_) browser_->GoBack(); FocusBrowser(); break;
    case IDC_FORWARD: if (browser_) browser_->GoForward(); FocusBrowser(); break;
    case IDC_RELOAD:
      if (browser_) browser_->IsLoading() ? browser_->StopLoad() : browser_->Reload();
      FocusBrowser();
      break;
    case IDC_HOME: GoHome(); break;
    case IDC_GO: Navigate(GetWindowTextString(address_)); break;
    case IDC_TOOLBAR_DOWNLOAD: {
      std::wstring url = Trim(CurrentUrl());
      if (url.empty() || url.rfind(HomeUrl(), 0) == 0 || url.rfind(L"file:", 0) == 0 || url.rfind(L"data:", 0) == 0) {
        MessageBoxW(hwnd_, L"Open a video page in the Browser tab first, then click Download.", kAppName, MB_ICONINFORMATION);
        break;
      }
      if (Downloader::IsProtectedService(url)) {
        MessageBoxW(hwnd_, L"This is a DRM-protected streaming service. Watch it in the Browser tab; "
                           L"this app does not download or record protected streams.", kAppName, MB_ICONINFORMATION);
        break;
      }
      SetWindowTextW(url_, url.c_str());
      SetView(View::Downloads);
      std::wstring prompt = L"Download this video?\n\n" + url +
                            L"\n\nClick Yes to confirm you own this video or have the rights holder's permission to download it.";
      if (MessageBoxW(hwnd_, prompt.c_str(), kAppName, MB_YESNO | MB_ICONQUESTION) == IDYES) {
        Button_SetCheck(rights_, BST_CHECKED);
        StartDownload();
      }
      break;
    }
    case IDC_TAB_BROWSER: SetView(View::Browser); break;
    case IDC_TAB_LIBRARY: SetView(View::Library); break;
    case IDC_TAB_DOWNLOADS: SetView(View::Downloads); break;
    case IDC_FOCUS: ToggleFocusMode(); break;

    case IDC_SEARCH:
      if (code == EN_CHANGE) RefreshLibraryList();
      break;
    case IDC_IMPORT: {
      std::vector<wchar_t> buf(64 * 1024, L'\0');
      OPENFILENAMEW ofn{sizeof(ofn)};
      ofn.hwndOwner = hwnd_;
      ofn.lpstrFilter = Library::DialogFilter();
      ofn.lpstrFile = buf.data();
      ofn.nMaxFile = static_cast<DWORD>(buf.size());
      ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
      if (!GetOpenFileNameW(&ofn)) break;
      std::vector<std::wstring> files;
      std::wstring first = buf.data();
      const wchar_t* p = buf.data() + first.size() + 1;
      if (*p == L'\0') {
        files.push_back(first);
      } else {
        while (*p) {
          std::wstring name = p;
          files.push_back(first + L"\\" + name);
          p += name.size() + 1;
        }
      }
      ImportFiles(files);
      break;
    }
    case IDC_PLAY: {
      int idx = SelectedLibraryIndex();
      if (idx < 0) break;
      const auto& e = library_->Entries()[idx];
      auto r = reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", e.path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
      if (r <= 32) SetLibraryStatus(L"Could not open " + e.path + L" (missing file or no default player).");
      break;
    }
    case IDC_REMOVE: {
      int idx = SelectedLibraryIndex();
      if (idx < 0) break;
      std::wstring title = library_->Entries()[idx].title;
      library_->Remove(static_cast<size_t>(idx));
      SaveLibrary();
      RefreshLibraryList();
      SetLibraryStatus(L"Removed \"" + title + L"\" from the library. The file was not deleted.");
      break;
    }
    case IDC_REVEAL: {
      int idx = SelectedLibraryIndex();
      if (idx < 0) break;
      std::wstring args = L"/select,\"" + library_->Entries()[idx].path + L"\"";
      ShellExecuteW(hwnd_, nullptr, L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
      break;
    }

    case IDC_USE_CURRENT: SetWindowTextW(url_, CurrentUrl().c_str()); break;
    case IDC_BROWSE: BrowseFolder(); break;
    case IDC_DOWNLOAD: StartDownload(); break;
    case IDC_CANCEL: downloader_->CancelAll(); break;
    case IDC_OPEN_FOLDER: {
      std::wstring dir = Trim(GetWindowTextString(folder_));
      if (dir.empty()) dir = DefaultDownloadFolder();
      SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
      ShellExecuteW(hwnd_, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      break;
    }
    case IDC_UPDATE_YTDLP: {
      std::wstring reason;
      if (!downloader_->UpdateYtDlp(&reason)) AppendLog(reason);
      break;
    }
    case IDC_URL:
      // A new link needs a fresh agreement.
      if (code == EN_CHANGE) Button_SetCheck(rights_, BST_UNCHECKED);
      break;
  }
}

// ---------------------------------------------------------------------------
// Window procedures

LRESULT CALLBACK MainWindow::BtnProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
  auto* self = reinterpret_cast<MainWindow*>(ref);
  if (msg == WM_MOUSEMOVE) {
    if (self->hoveredBtn_ != hwnd) {
      self->hoveredBtn_ = hwnd;
      TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
      TrackMouseEvent(&tme);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
  } else if (msg == WM_MOUSELEAVE) {
    if (self->hoveredBtn_ == hwnd) {
      self->hoveredBtn_ = nullptr;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
  }
  return DefSubclassProc(hwnd, msg, wp, lp);
}

void MainWindow::DrawButton(const DRAWITEMSTRUCT* dis) {
  HDC dc = dis->hDC;
  RECT r = dis->rcItem;
  HWND ctl = dis->hwndItem;
  bool disabled = (dis->itemState & ODS_DISABLED) != 0;
  bool pressed = (dis->itemState & ODS_SELECTED) != 0;
  bool hovered = !disabled && (ctl == hoveredBtn_);
  bool focused = !disabled && (dis->itemState & ODS_FOCUS) != 0;

  bool isTab = (ctl == tabBrowser_ || ctl == tabLibrary_ || ctl == tabDownloads_);
  bool activeTab = (ctl == tabBrowser_ && view_ == View::Browser) ||
                   (ctl == tabLibrary_ && view_ == View::Library) ||
                   (ctl == tabDownloads_ && view_ == View::Downloads);
  bool isAccent = (ctl == download_) || (ctl == toolbarDownload_) || (ctl == focus_ && userFocus_);

  COLORREF bg = kButtonColor;
  if (isTab) {
    bg = activeTab ? kPanelColor : (hovered ? kButtonColor : kToolbarColor);
  } else if (isAccent) {
    bg = pressed ? kAccentColor : (hovered ? kAccentHoverColor : kAccentColor);
  } else if (disabled) {
    bg = kToolbarColor;
  } else if (pressed) {
    bg = kAccentColor;
  } else if (hovered) {
    bg = kButtonHoverColor;
  }

  HBRUSH fill = CreateSolidBrush(bg);
  FillRect(dc, &r, fill);
  DeleteObject(fill);

  if (!isTab) {
    FrameRect(dc, &r, isAccent ? fill : borderBrush_);
  } else if (activeTab) {
    RECT bar = {r.left, r.bottom - Scale(hwnd_, 2), r.right, r.bottom};
    HBRUSH accent = CreateSolidBrush(kAccentColor);
    FillRect(dc, &bar, accent);
    DeleteObject(accent);
  }

  if (focused && (dis->itemState & ODS_NOFOCUSRECT) == 0) {
    RECT fr = r;
    InflateRect(&fr, -2, -2);
    DrawFocusRect(dc, &fr);
  }

  std::wstring text = GetWindowTextString(ctl);
  SetBkMode(dc, TRANSPARENT);
  COLORREF fg = disabled ? kMutedColor : ((activeTab || isAccent || pressed) ? kActiveTextColor : kTextColor);
  SetTextColor(dc, fg);
  HFONT old = font_ ? reinterpret_cast<HFONT>(SelectObject(dc, font_)) : nullptr;
  if (ctl == toolbarDownload_) {
    int iconSz = Scale(hwnd_, 12);
    int gap = Scale(hwnd_, 6);
    SIZE sz{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &sz);
    int totalW = iconSz + gap + sz.cx;
    int ix = r.left + ((r.right - r.left) - totalW) / 2;
    int iy = r.top + ((r.bottom - r.top) - iconSz) / 2;
    int cx = ix + iconSz / 2;
    HPEN pen = CreatePen(PS_SOLID, std::max(1, Scale(hwnd_, 2)), fg);
    HPEN oldPen = reinterpret_cast<HPEN>(SelectObject(dc, pen));
    // Downward arrow shaft + head + tray.
    MoveToEx(dc, cx, iy + 1, nullptr);
    LineTo(dc, cx, iy + iconSz - 3);
    MoveToEx(dc, cx - iconSz / 3, iy + iconSz - 3 - iconSz / 3, nullptr);
    LineTo(dc, cx, iy + iconSz - 3);
    LineTo(dc, cx + iconSz / 3, iy + iconSz - 3 - iconSz / 3);
    MoveToEx(dc, ix + 1, iy + iconSz - 1, nullptr);
    LineTo(dc, ix + iconSz - 1, iy + iconSz - 1);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    RECT tr = r;
    tr.left = ix + iconSz + gap;
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  } else {
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  }
  if (old) SelectObject(dc, old);
}

LRESULT CALLBACK MainWindow::ListProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
  auto* self = reinterpret_cast<MainWindow*>(ref);
  if (msg == WM_NOTIFY) {
    auto* hdr = reinterpret_cast<NMHDR*>(lp);
    if (hdr->code == NM_CUSTOMDRAW && hdr->hwndFrom == ListView_GetHeader(hwnd)) {
      return self->HandleListCustomDraw(lp);
    }
  }
  return DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT MainWindow::HandleListCustomDraw(LPARAM lp) {
  auto* cd = reinterpret_cast<NMCUSTOMDRAW*>(lp);
  if (cd->dwDrawStage == CDDS_PREPAINT) {
    RECT rc;
    GetClientRect(cd->hdr.hwndFrom, &rc);
    FillRect(cd->hdc, &rc, inputBrush_);
    RECT bottom = {rc.left, rc.bottom - 1, rc.right, rc.bottom};
    FillRect(cd->hdc, &bottom, borderBrush_);
    return CDRF_NOTIFYITEMDRAW;
  }
  if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
    HDC dc = cd->hdc;
    RECT r = cd->rc;
    HBRUSH fill = CreateSolidBrush(kInputColor);
    FillRect(dc, &r, fill);
    DeleteObject(fill);

    RECT div = {r.right - 1, r.top + 3, r.right, r.bottom - 3};
    FillRect(dc, &div, borderBrush_);

    wchar_t buf[256] = {};
    HDITEMW hdi{};
    hdi.mask = HDI_TEXT;
    hdi.pszText = buf;
    hdi.cchTextMax = 256;
    Header_GetItem(cd->hdr.hwndFrom, static_cast<int>(cd->dwItemSpec), &hdi);

    RECT tr = r;
    tr.left += Scale(hwnd_, 8);
    tr.right -= Scale(hwnd_, 6);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kTextColor);
    HFONT old = font_ ? reinterpret_cast<HFONT>(SelectObject(dc, font_)) : nullptr;
    DrawTextW(dc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (old) SelectObject(dc, old);
    return CDRF_SKIPDEFAULT;
  }
  return CDRF_DODEFAULT;
}

LRESULT CALLBACK MainWindow::EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
  auto* self = reinterpret_cast<MainWindow*>(ref);
  if (msg == WM_KEYDOWN) {
    if (wp == VK_RETURN) {
      if (id == IDC_ADDRESS) self->Navigate(GetWindowTextString(hwnd));
      else if (id == IDC_URL) self->StartDownload();
      return 0;
    }
    if (wp == VK_F11) { self->ToggleFocusMode(); return 0; }
    if (wp == VK_ESCAPE && id == IDC_ADDRESS) {
      SetWindowTextW(hwnd, self->lastUrl_.rfind(self->HomeUrl(), 0) == 0 ? L"" : self->lastUrl_.c_str());
      self->FocusBrowser();
      return 0;
    }
  }
  if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n')) return 0;  // No beep.
  if (msg == WM_SETFOCUS && id == IDC_ADDRESS) PostMessageW(hwnd, EM_SETSEL, 0, -1);
  return DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  MainWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
    self->hwnd_ = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
  return self->Handle(msg, wp, lp);
}

LRESULT MainWindow::Handle(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_SIZE:
      if (wp != SIZE_MINIMIZED) Layout();
      return 0;

    case WM_MOVE:
    case WM_MOVING:
    case WM_ENTERSIZEMOVE:
      if (browser_) browser_->GetHost()->NotifyMoveOrResizeStarted();
      break;

    case WM_ACTIVATE:
      if (LOWORD(wp) != WA_INACTIVE) {
        HWND focus = GetFocus();
        if (!focus || focus == hwnd_) FocusBrowser();
      }
      break;

    case WM_SETFOCUS:
      FocusBrowser();
      return 0;

    case WM_GETMINMAXINFO: {
      auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
      mmi->ptMinTrackSize = {Scale(hwnd_, 760), Scale(hwnd_, 480)};
      return 0;
    }

    case WM_DPICHANGED: {
      auto* r = reinterpret_cast<RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      ApplyFont();
      Layout();
      return 0;
    }

    case WM_ERASEBKGND: {
      HDC dc = reinterpret_cast<HDC>(wp);
      RECT client;
      GetClientRect(hwnd_, &client);
      RECT content = ContentRect();
      RECT bar = client;
      bar.bottom = content.top;
      FillRect(dc, &bar, darkBrush_);
      FillRect(dc, &content, panelBrush_);
      if (!fullscreenApplied_ && content.top > 0) {
        RECT sep = {client.left, content.top - 1, client.right, content.top};
        FillRect(dc, &sep, borderBrush_);
      }
      return 1;
    }

    case WM_DRAWITEM: {
      auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
      if (dis->CtlType == ODT_BUTTON) {
        DrawButton(dis);
        return TRUE;
      }
      break;
    }

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
      HDC dc = reinterpret_cast<HDC>(wp);
      SetTextColor(dc, kTextColor);
      SetBkColor(dc, kInputColor);
      return reinterpret_cast<LRESULT>(inputBrush_);
    }

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
      HDC dc = reinterpret_cast<HDC>(wp);
      HWND ctl = reinterpret_cast<HWND>(lp);
      if (ctl == log_) {
        SetTextColor(dc, kTextColor);
        SetBkColor(dc, kInputColor);
        return reinterpret_cast<LRESULT>(inputBrush_);
      }
      SetTextColor(dc, (ctl == note_ || ctl == libStatus_ || ctl == progress_) ? kMutedColor : kTextColor);
      SetBkMode(dc, TRANSPARENT);
      return reinterpret_cast<LRESULT>(panelBrush_);
    }

    case WM_COMMAND:
      OnCommand(LOWORD(wp), HIWORD(wp), reinterpret_cast<HWND>(lp));
      return 0;

    case WM_NOTIFY: {
      auto* hdr = reinterpret_cast<NMHDR*>(lp);
      if (hdr->code == NM_CUSTOMDRAW && hdr->hwndFrom == ListView_GetHeader(list_)) {
        return HandleListCustomDraw(lp);
      }
      if (hdr->hwndFrom == list_ && (hdr->code == NM_DBLCLK || hdr->code == LVN_ITEMACTIVATE)) {
        OnCommand(IDC_PLAY, 0, nullptr);
        return 0;
      }
      if (hdr->hwndFrom == list_ && hdr->code == LVN_KEYDOWN &&
          reinterpret_cast<NMLVKEYDOWN*>(lp)->wVKey == VK_DELETE) {
        OnCommand(IDC_REMOVE, 0, nullptr);
        return 0;
      }
      break;
    }

    case WM_DROPFILES: {
      HDROP drop = reinterpret_cast<HDROP>(wp);
      UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
      std::vector<std::wstring> files;
      for (UINT i = 0; i < count; ++i) {
        UINT len = DragQueryFileW(drop, i, nullptr, 0);
        std::wstring f(len + 1, L'\0');
        DragQueryFileW(drop, i, f.data(), len + 1);
        f.resize(len);
        files.push_back(f);
      }
      DragFinish(drop);
      SetView(View::Library);
      ImportFiles(files);
      return 0;
    }

    case WM_APP_DOWNLOAD_LOG: {
      std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
      AppendLog(*text);
      return 0;
    }
    case WM_APP_DOWNLOAD_PROGRESS: {
      std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
      SetWindowTextW(progress_, text->c_str());
      return 0;
    }
    case WM_APP_DOWNLOAD_FILE: {
      std::unique_ptr<std::wstring> path(reinterpret_cast<std::wstring*>(lp));
      std::wstring reason;
      if (library_->Import(*path, &reason)) {
        SaveLibrary();
        RefreshLibraryList();
        AppendLog(L"Added to library: " + *path);
      }
      return 0;
    }
    case WM_APP_DOWNLOAD_STATE:
      EnableWindow(cancel_, wp != 0);
      if (wp == 0) SetWindowTextW(progress_, L"");
      return 0;

    case WM_TIMER:
      if (wp == 1 && browser_ && !mediaTestOut_.empty()) {
        KillTimer(hwnd_, 1);
        const char* js =
            "(() => {"
            "  const v = document.querySelector('video') || document.createElement('video');"
            "  const t = {h264:'video/mp4; codecs=\"avc1.42E01E\"',aac:'audio/mp4; codecs=\"mp4a.40.2\"',vp9:'video/webm; codecs=\"vp9\"',opus:'audio/webm; codecs=\"opus\"'};"
            "  const codecs = Object.fromEntries(Object.entries(t).map(([k,c])=>[k,{el:v.canPlayType(c),mse:!!window.MediaSource&&MediaSource.isTypeSupported(c)}]));"
            "  const videos = [...document.querySelectorAll('video')].map(el=>({err:el.error?el.error.code:null,ready:el.readyState,net:el.networkState,paused:el.paused,t:el.currentTime}));"
            "  const finish = (wv) => { document.title = 'OVLPROBE:' + JSON.stringify({url:location.href,codecs,videos,widevine:wv}); };"
            "  if (!navigator.requestMediaKeySystemAccess) { finish({ok:false,err:'noEME'}); return; }"
            "  Promise.race(["
            "    navigator.requestMediaKeySystemAccess('com.widevine.alpha',[{initDataTypes:['cenc'],videoCapabilities:[{contentType:t.h264,robustness:'SW_SECURE_CRYPTO'}]}]).then(a=>a.createMediaKeys()).then(()=>({ok:true})),"
            "    new Promise(r=>setTimeout(()=>r({ok:false,err:'timeout'}),3000))"
            "  ]).then(finish).catch(e=>finish({ok:false,err:e.name||String(e)}));"
            "})()";
        browser_->GetMainFrame()->ExecuteJavaScript(js, browser_->GetMainFrame()->GetURL(), 0);
      }
      return 0;

    case WM_CLOSE:
      if (client_ && client_->HasBrowsers() && !client_->IsClosing()) {
        // Ask CEF to close the browser first; it calls back into DoClose and
        // then re-sends WM_CLOSE, which falls through to DestroyWindow.
        client_->CloseAll(false);
        return 0;
      }
      break;

    case WM_DESTROY:
      downloader_.reset();
      if (!client_ || !client_->HasBrowsers()) CefQuitMessageLoop();
      return 0;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}

}  // namespace ovl
