// Open Video Library (C++) - entry point.
//
// One executable serves as both the browser process and every Chromium
// sub-process (renderer, GPU, utility). CefExecuteProcess returns >= 0 for
// sub-processes, which exit immediately afterwards.

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>

#include <filesystem>

#include "app.h"
#include "include/cef_app.h"
#include "main_window.h"
#include "util.h"

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
  CefMainArgs args(instance);
  CefRefPtr<ovl::App> app(new ovl::App());

  int exitCode = CefExecuteProcess(args, app, nullptr);
  if (exitCode >= 0) return exitCode;

  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

  // Persistent profile so sign-ins, cookies and the Widevine CDM component
  // survive restarts.
  std::wstring profile = ovl::AppDataDir() + L"\\Browser";

  // Seed WidevineCdm from an existing local browser profile if CEF's
  // component updater hasn't populated it yet (component binaries only, never
  // cookies or user data).
  {
    namespace fs = std::filesystem;
    auto hasCdm = [](const fs::path& dir) {
      std::error_code ec;
      if (!fs::is_directory(dir, ec)) return false;
      for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.is_directory(ec) &&
            fs::exists(entry.path() / L"_platform_specific" / L"win_x64" / L"widevinecdm.dll", ec)) {
          return true;
        }
      }
      return false;
    };
    fs::path dst = fs::path(profile) / L"WidevineCdm";
    if (!hasCdm(dst)) {
      std::vector<fs::path> sources = {fs::path(ovl::ExeDir()) / L"WidevineCdm"};
      PWSTR localApp = nullptr;
      if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localApp))) {
        fs::path base(localApp);
        CoTaskMemFree(localApp);
        sources.push_back(base / L"OpenVideoLibrary" / L"Chromium" / L"WidevineCdm");
        sources.push_back(base / L"Google" / L"Chrome" / L"User Data" / L"WidevineCdm");
        sources.push_back(base / L"Microsoft" / L"Edge" / L"User Data" / L"WidevineCdm");
      }
      for (const fs::path& src : sources) {
        if (hasCdm(src)) {
          std::error_code ec;
          fs::create_directories(dst, ec);
          fs::copy(src, dst, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
          break;
        }
      }
    }
  }

  CefSettings settings;
  settings.no_sandbox = true;
  settings.multi_threaded_message_loop = false;
  settings.persist_session_cookies = true;
  CefString(&settings.root_cache_path) = profile;
  CefString(&settings.cache_path) = profile + L"\\Default";
  CefString(&settings.log_file) = ovl::AppDataDir() + L"\\cef.log";
  settings.log_severity = LOGSEVERITY_WARNING;

  if (!CefInitialize(args, settings, app, nullptr)) {
    int code = CefGetExitCode();
    // Another instance already owns the profile; Chromium forwards the
    // launch to it, so simply exit.
    if (code == CEF_RESULT_CODE_NORMAL_EXIT_PROCESS_NOTIFIED) return 0;
    MessageBoxW(nullptr, L"The embedded browser could not start. See cef.log in %LOCALAPPDATA%\\OpenVideoLibraryCpp.",
                L"Open Video Library", MB_ICONERROR);
    return code;
  }

  std::wstring initialUrl;
  std::wstring mediaTestOut;
  int argc = 0;
  if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
    for (int i = 1; i < argc; ++i) {
      std::wstring arg = argv[i];
      if (arg == L"--media-test" && i + 2 < argc) {
        initialUrl = argv[++i];
        mediaTestOut = argv[++i];
      } else if (arg == L"--url" && i + 1 < argc) {
        initialUrl = argv[++i];
      }
    }
    LocalFree(argv);
  }

  {
    ovl::MainWindow window;
    if (window.Create(instance, mediaTestOut.empty() ? show : SW_SHOWNOACTIVATE, initialUrl, mediaTestOut))
      CefRunMessageLoop();
  }

  CefShutdown();
  CoUninitialize();
  return 0;
}
