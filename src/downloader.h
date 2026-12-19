#pragma once

#include <windows.h>

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace ovl {

// Window messages posted to the UI window. LPARAM owns a heap std::wstring
// that the receiver must delete.
constexpr UINT WM_APP_DOWNLOAD_LOG = WM_APP + 10;
constexpr UINT WM_APP_DOWNLOAD_STATE = WM_APP + 11;  // WPARAM: 1 = busy, 0 = idle
constexpr UINT WM_APP_DOWNLOAD_PROGRESS = WM_APP + 12;  // LPARAM: std::wstring*
constexpr UINT WM_APP_DOWNLOAD_FILE = WM_APP + 13;      // LPARAM: std::wstring* saved path

struct DownloadJob {
  std::wstring url;
  std::wstring folder;
  int maxHeight = 0;  // 0 = best available
  bool isUpdate = false;
};

// Runs yt-dlp (with FFmpeg for merging) one job at a time.
//
// DRM-protected streaming services are refused: their videos can be watched in
// the built-in browser, but this app does not decrypt or record them. yt-dlp is
// never given --allow-unplayable-formats, so it also refuses DRM streams on
// any other site.
class Downloader {
 public:
  explicit Downloader(HWND notify);
  ~Downloader();

  // Returns false with a reason if the job is not accepted.
  bool Enqueue(const DownloadJob& job, bool rightsConfirmed, std::wstring* reason);
  bool UpdateYtDlp(std::wstring* reason);
  void CancelAll();
  bool Busy() const { return busy_; }

  static bool IsProtectedService(const std::wstring& url);
  static std::wstring FindTool(const wchar_t* exeName);

 private:
  void Worker();
  void Run(const DownloadJob& job);
  void RunUpdate();
  void Log(const std::wstring& line);
  void Post(UINT msg, const std::wstring& text);

  HWND notify_;
  std::mutex mutex_;
  std::deque<DownloadJob> queue_;
  std::thread thread_;
  std::atomic<bool> busy_{false};
  std::atomic<bool> stop_{false};
  std::atomic<bool> cancel_{false};
  HANDLE job_ = nullptr;     // Job object for the running yt-dlp tree.
  HANDLE wake_ = nullptr;    // Auto-reset event signalled on enqueue/stop.
};

}  // namespace ovl
