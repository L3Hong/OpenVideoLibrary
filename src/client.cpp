#include "client.h"

#include <algorithm>

#include "include/cef_parser.h"
#include "include/wrapper/cef_helpers.h"

namespace ovl {

bool BrowserClient::IsMain(CefRefPtr<CefBrowser> browser) const {
  return main_ && browser && browser->IsSame(main_);
}

void BrowserClient::CloseAll(bool force) {
  closing_ = true;
  // Copy: CloseBrowser can re-enter OnBeforeClose.
  auto list = browsers_;
  for (auto& b : list) {
    if (!IsMain(b)) b->GetHost()->CloseBrowser(force);
  }
  if (main_) main_->GetHost()->CloseBrowser(force);
}

bool BrowserClient::OnBeforePopup(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int popup_id,
                                  const CefString& target_url, const CefString& target_frame_name,
                                  WindowOpenDisposition target_disposition, bool user_gesture,
                                  const CefPopupFeatures& popupFeatures, CefWindowInfo& windowInfo,
                                  CefRefPtr<CefClient>& client, CefBrowserSettings& settings,
                                  CefRefPtr<CefDictionaryValue>& extra_info, bool* no_javascript_access) {
  CEF_REQUIRE_UI_THREAD();
  switch (target_disposition) {
    case CEF_WOD_NEW_FOREGROUND_TAB:
    case CEF_WOD_NEW_BACKGROUND_TAB:
    case CEF_WOD_NEW_WINDOW:
    case CEF_WOD_SINGLETON_TAB:
      // "Open in new tab" style links stay in the main view so the browser
      // remains the single focus of the app.
      if (main_) main_->GetMainFrame()->LoadURL(target_url);
      return true;
    default:
      // Real script popups (sign-in, payment, provider pickers) need an opener
      // relationship, so let CEF create them as normal windows.
      return false;
  }
}

void BrowserClient::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  browsers_.push_back(browser);
  if (!main_) {
    main_ = browser;
    if (delegate_) delegate_->OnBrowserCreated(browser);
  }
}

bool BrowserClient::DoClose(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  if (IsMain(browser)) closing_ = true;
  // Allow the close. For the main (child) browser CEF then sends WM_CLOSE to
  // the top-level window, which proceeds because closing_ is set.
  return false;
}

void BrowserClient::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  browsers_.erase(std::remove_if(browsers_.begin(), browsers_.end(),
                                 [&](const CefRefPtr<CefBrowser>& b) { return b->IsSame(browser); }),
                  browsers_.end());
  if (IsMain(browser)) {
    main_ = nullptr;
    // Close any popups that outlived the main view.
    auto list = browsers_;
    for (auto& b : list) b->GetHost()->CloseBrowser(true);
  }
  if (!main_ && browsers_.empty() && delegate_) delegate_->OnBrowserClosed();
}

void BrowserClient::OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                    const CefString& url) {
  if (delegate_ && IsMain(browser) && frame->IsMain()) delegate_->OnAddress(url.ToWString());
}

void BrowserClient::OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString& title) {
  if (delegate_ && IsMain(browser)) delegate_->OnTitle(title.ToWString());
}

void BrowserClient::OnFullscreenModeChange(CefRefPtr<CefBrowser> browser, bool fullscreen) {
  if (delegate_ && IsMain(browser)) delegate_->OnPageFullscreen(fullscreen);
}

void BrowserClient::OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool isLoading, bool canGoBack,
                                         bool canGoForward) {
  if (delegate_ && IsMain(browser)) delegate_->OnNavState(isLoading, canGoBack, canGoForward);
}

void BrowserClient::OnLoadEnd(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int) {
  if (delegate_ && IsMain(browser) && frame->IsMain()) delegate_->OnLoadDone(browser, frame->GetURL().ToWString());
}

void BrowserClient::OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode errorCode,
                                const CefString& errorText, const CefString& failedUrl) {
  CEF_REQUIRE_UI_THREAD();
  if (errorCode == ERR_ABORTED || !frame->IsMain()) return;
  std::string url = failedUrl.ToString();
  std::string text = errorText.ToString();
  auto esc = [](std::string s) {
    std::string o;
    for (char c : s) {
      if (c == '<') o += "&lt;";
      else if (c == '>') o += "&gt;";
      else if (c == '&') o += "&amp;";
      else if (c == '"') o += "&quot;";
      else o += c;
    }
    return o;
  };
  std::string html =
      "<!doctype html><html><head><meta charset='utf-8'><title>Page not available</title>"
      "<style>body{background:#111;color:#ddd;font:15px 'Segoe UI',sans-serif;display:flex;"
      "align-items:center;justify-content:center;height:100vh;margin:0}"
      "div{max-width:640px}h1{font-weight:600;color:#fff}code{color:#8ab4f8;word-break:break-all}"
      "</style></head><body><div><h1>This page couldn't load</h1><p>" + esc(text) + " (" +
      std::to_string(static_cast<int>(errorCode)) + ")</p><p><code>" + esc(url) +
      "</code></p><p>Press F5 to retry.</p></div></body></html>";
  std::string data = "data:text/html;base64," +
                     CefBase64Encode(html.data(), html.size()).ToString();
  frame->LoadURL(data);
}

bool BrowserClient::OnPreKeyEvent(CefRefPtr<CefBrowser> browser, const CefKeyEvent& event,
                                  CefEventHandle os_event, bool* is_keyboard_shortcut) {
  if (event.type != KEYEVENT_RAWKEYDOWN || !delegate_ || !IsMain(browser)) return false;
  return delegate_->OnShortcut(event);
}

}  // namespace ovl
