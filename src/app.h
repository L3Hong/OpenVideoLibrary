#pragma once

#include "include/cef_app.h"

namespace ovl {

// Browser-process CefApp. No renderer customisation: sites run their own
// player and EME code unmodified.
class App : public CefApp, public CefBrowserProcessHandler {
 public:
  App() = default;

  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }

  void OnBeforeCommandLineProcessing(const CefString& process_type,
                                     CefRefPtr<CefCommandLine> command_line) override;

 private:
  IMPLEMENT_REFCOUNTING(App);
  DISALLOW_COPY_AND_ASSIGN(App);
};

}  // namespace ovl
