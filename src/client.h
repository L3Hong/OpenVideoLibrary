#pragma once

#include <string>
#include <vector>

#include "include/cef_client.h"

namespace ovl {

// Implemented by the main window to receive browser events (UI thread).
class BrowserDelegate {
 public:
  virtual ~BrowserDelegate() = default;
  virtual void OnBrowserCreated(CefRefPtr<CefBrowser> browser) = 0;
  virtual void OnBrowserClosed() = 0;
  virtual void OnAddress(const std::wstring& url) = 0;
  virtual void OnTitle(const std::wstring& title) = 0;
  virtual void OnLoadDone(CefRefPtr<CefBrowser> browser, const std::wstring& url) = 0;
  virtual void OnNavState(bool loading, bool canBack, bool canForward) = 0;
  virtual void OnPageFullscreen(bool fullscreen) = 0;
  // Returns true if the key was consumed by the app (shortcuts).
  virtual bool OnShortcut(const CefKeyEvent& event) = 0;
};

class BrowserClient : public CefClient,
                      public CefLifeSpanHandler,
                      public CefDisplayHandler,
                      public CefLoadHandler,
                      public CefKeyboardHandler {
 public:
  explicit BrowserClient(BrowserDelegate* delegate) : delegate_(delegate) {}

  void Detach() { delegate_ = nullptr; }
  bool IsClosing() const { return closing_; }
  bool HasBrowsers() const { return !browsers_.empty(); }
  // Starts closing every browser (main + popups).
  void CloseAll(bool force);

  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
  CefRefPtr<CefKeyboardHandler> GetKeyboardHandler() override { return this; }

  // CefLifeSpanHandler
  bool OnBeforePopup(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int popup_id,
                     const CefString& target_url, const CefString& target_frame_name,
                     WindowOpenDisposition target_disposition, bool user_gesture,
                     const CefPopupFeatures& popupFeatures, CefWindowInfo& windowInfo,
                     CefRefPtr<CefClient>& client, CefBrowserSettings& settings,
                     CefRefPtr<CefDictionaryValue>& extra_info, bool* no_javascript_access) override;
  void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
  bool DoClose(CefRefPtr<CefBrowser> browser) override;
  void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

  // CefDisplayHandler
  void OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                       const CefString& url) override;
  void OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString& title) override;
  void OnFullscreenModeChange(CefRefPtr<CefBrowser> browser, bool fullscreen) override;

  // CefLoadHandler
  void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool isLoading, bool canGoBack,
                            bool canGoForward) override;
  void OnLoadEnd(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int httpStatusCode) override;
  void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode errorCode,
                   const CefString& errorText, const CefString& failedUrl) override;

  // CefKeyboardHandler
  bool OnPreKeyEvent(CefRefPtr<CefBrowser> browser, const CefKeyEvent& event,
                     CefEventHandle os_event, bool* is_keyboard_shortcut) override;

 private:
  bool IsMain(CefRefPtr<CefBrowser> browser) const;

  BrowserDelegate* delegate_;
  CefRefPtr<CefBrowser> main_;                  // First (main) browser.
  std::vector<CefRefPtr<CefBrowser>> browsers_; // Main + allowed popups.
  bool closing_ = false;

  IMPLEMENT_REFCOUNTING(BrowserClient);
  DISALLOW_COPY_AND_ASSIGN(BrowserClient);
};

}  // namespace ovl
