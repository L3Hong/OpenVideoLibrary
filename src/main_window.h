#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "client.h"
#include "downloader.h"
#include "library.h"

namespace ovl {

// The single top-level window. The embedded browser fills everything under a
// slim toolbar; Library and Downloads are alternate views in the same space.
// Focus mode (F11, the Focus button, or a page entering fullscreen) hides the
// toolbar and makes the browser cover the whole monitor.
class MainWindow : public BrowserDelegate {
 public:
  MainWindow();
  ~MainWindow() override;

  bool Create(HINSTANCE instance, int show, const std::wstring& initialUrl = L"",
              const std::wstring& mediaTestOut = L"");

  // BrowserDelegate
  void OnBrowserCreated(CefRefPtr<CefBrowser> browser) override;
  void OnBrowserClosed() override;
  void OnAddress(const std::wstring& url) override;
  void OnTitle(const std::wstring& title) override;
  void OnLoadDone(CefRefPtr<CefBrowser> browser, const std::wstring& url) override;
  void OnNavState(bool loading, bool canBack, bool canForward) override;
  void OnPageFullscreen(bool fullscreen) override;
  bool OnShortcut(const CefKeyEvent& event) override;

 private:
  enum class View { Browser, Library, Downloads };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
  static LRESULT CALLBACK BtnProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
  static LRESULT CALLBACK ListProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
  LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);
  void DrawButton(const DRAWITEMSTRUCT* dis);
  LRESULT HandleListCustomDraw(LPARAM lp);

  void CreateControls();
  void CreateBrowser();
  void ApplyFont();
  void Layout();
  void LayoutLibrary(const RECT& r);
  void LayoutDownloads(const RECT& r);
  RECT ContentRect() const;
  HWND BrowserHwnd() const;

  void SetView(View view);
  void ShowGroup(const std::vector<HWND>& group, bool show);
  void FocusBrowser();

  void Navigate(const std::wstring& input);
  void GoHome();
  std::wstring HomeUrl() const;
  std::wstring CurrentUrl() const;

  void ToggleFocusMode();
  void UpdateFullscreen();

  void OnCommand(int id, int code, HWND ctl);
  void RefreshLibraryList();
  void ImportFiles(const std::vector<std::wstring>& files);
  int SelectedLibraryIndex() const;
  void SaveLibrary();
  void SetLibraryStatus(const std::wstring& text);

  void StartDownload();
  void AppendLog(const std::wstring& line);
  void BrowseFolder();

  void UpdateTitle();

  HINSTANCE instance_ = nullptr;
  HWND hwnd_ = nullptr;
  HFONT font_ = nullptr;
  HBRUSH darkBrush_ = nullptr;
  HBRUSH panelBrush_ = nullptr;
  HBRUSH inputBrush_ = nullptr;
  HBRUSH borderBrush_ = nullptr;
  HWND hoveredBtn_ = nullptr;

  // Toolbar.
  HWND back_ = nullptr, forward_ = nullptr, reload_ = nullptr, home_ = nullptr;
  HWND address_ = nullptr, go_ = nullptr, toolbarDownload_ = nullptr;
  HWND tabBrowser_ = nullptr, tabLibrary_ = nullptr, tabDownloads_ = nullptr, focus_ = nullptr;
  std::vector<HWND> toolbar_;

  // Library view.
  HWND search_ = nullptr, import_ = nullptr, play_ = nullptr, remove_ = nullptr, reveal_ = nullptr;
  HWND list_ = nullptr, libStatus_ = nullptr;
  std::vector<HWND> libraryGroup_;

  // Downloads view.
  HWND urlLabel_ = nullptr, url_ = nullptr, useCurrent_ = nullptr;
  HWND qualityLabel_ = nullptr, quality_ = nullptr, folderLabel_ = nullptr, folder_ = nullptr, browse_ = nullptr;
  HWND rights_ = nullptr, download_ = nullptr, cancel_ = nullptr, openFolder_ = nullptr,
       updateYtDlp_ = nullptr, progress_ = nullptr, log_ = nullptr;
  HWND note_ = nullptr;
  std::vector<HWND> downloadsGroup_;

  CefRefPtr<BrowserClient> client_;
  CefRefPtr<CefBrowser> browser_;
  std::unique_ptr<Library> library_;
  std::unique_ptr<Downloader> downloader_;

  View view_ = View::Browser;
  bool userFocus_ = false;
  bool pageFullscreen_ = false;
  bool fullscreenApplied_ = false;
  WINDOWPLACEMENT savedPlacement_{sizeof(WINDOWPLACEMENT)};
  LONG_PTR savedStyle_ = 0;
  std::wstring pageTitle_;
  std::wstring lastUrl_;
  std::wstring initialUrl_;
  std::wstring mediaTestOut_;
  bool mediaTestStarted_ = false;
};

}  // namespace ovl
