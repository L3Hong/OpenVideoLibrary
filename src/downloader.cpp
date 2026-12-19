#include "downloader.h"

#include <shlobj.h>
#include <urlmon.h>

#include <vector>

#include "util.h"

namespace ovl {
namespace {

const wchar_t* const kProtectedServices[] = {
    L"primevideo.com", L"amazon.com",      L"netflix.com",    L"disneyplus.com", L"max.com",
    L"hbomax.com",     L"hulu.com",        L"peacocktv.com",  L"paramountplus.com",
    L"crunchyroll.com", L"tv.apple.com",   L"viki.com",       L"stan.com.au",    L"binge.com.au",
    L"kayosports.com.au", L"foxtel.com.au", L"dazn.com",
};

std::wstring Quote(const std::wstring& arg) {
  if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) return arg;
  std::wstring out = L"\"";
  size_t slashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') { ++slashes; continue; }
    if (c == L'"') out.append(slashes * 2 + 1, L'\\');
    else out.append(slashes, L'\\');
    slashes = 0;
    out += c;
  }
  out.append(slashes * 2, L'\\');
  out += L'"';
  return out;
}

}  // namespace

Downloader::Downloader(HWND notify) : notify_(notify) {
  wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  thread_ = std::thread([this] { Worker(); });
}

Downloader::~Downloader() {
  stop_ = true;
  CancelAll();
  SetEvent(wake_);
  if (thread_.joinable()) thread_.join();
  CloseHandle(wake_);
}

bool Downloader::IsProtectedService(const std::wstring& url) {
  std::wstring host = UrlHost(url);
  if (host.empty()) return false;
  for (const wchar_t* d : kProtectedServices)
    if (HostMatches(host, d)) return true;
  return false;
}

std::wstring Downloader::FindTool(const wchar_t* exeName) {
  std::wstring local = ExeDir() + L"\\tools\\" + exeName;
  if (GetFileAttributesW(local.c_str()) != INVALID_FILE_ATTRIBUTES) return local;
  local = ExeDir() + L"\\" + exeName;
  if (GetFileAttributesW(local.c_str()) != INVALID_FILE_ATTRIBUTES) return local;
  wchar_t found[MAX_PATH];
  if (SearchPathW(nullptr, exeName, nullptr, MAX_PATH, found, nullptr)) return found;
  return {};
}

bool Downloader::Enqueue(const DownloadJob& job, bool rightsConfirmed, std::wstring* reason) {
  if (!rightsConfirmed) {
    *reason = L"Tick the box confirming you own this video or have permission to download it.";
    return false;
  }
  std::wstring host = UrlHost(job.url);
  if (host.empty()) {
    *reason = L"Enter a full http(s) video link.";
    return false;
  }
  if (IsProtectedService(job.url)) {
    *reason = L"This is a DRM-protected streaming service. Watch it in the Browser tab; "
              L"this app does not download or record protected streams.";
    return false;
  }
  if (FindTool(L"yt-dlp.exe").empty()) {
    *reason = L"yt-dlp.exe was not found. Put it in the tools folder beside the app or on PATH.";
    return false;
  }
  SHCreateDirectoryExW(nullptr, job.folder.c_str(), nullptr);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back(job);
  }
  SetEvent(wake_);
  return true;
}

bool Downloader::UpdateYtDlp(std::wstring* reason) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& j : queue_) {
      if (j.isUpdate) {
        if (reason) *reason = L"An update is already queued.";
        return false;
      }
    }
    DownloadJob job;
    job.isUpdate = true;
    queue_.push_back(std::move(job));
  }
  SetEvent(wake_);
  return true;
}

void Downloader::CancelAll() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.clear();
    cancel_ = true;
    if (job_) TerminateJobObject(job_, 1);
  }
}

void Downloader::Log(const std::wstring& line) { Post(WM_APP_DOWNLOAD_LOG, line); }

void Downloader::Post(UINT msg, const std::wstring& text) {
  auto* payload = new std::wstring(text);
  if (!PostMessageW(notify_, msg, 0, reinterpret_cast<LPARAM>(payload))) delete payload;
}

void Downloader::Worker() {
  while (!stop_) {
    DownloadJob job;
    bool have = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!queue_.empty()) {
        job = queue_.front();
        queue_.pop_front();
        have = true;
        cancel_ = false;
      }
    }
    if (!have) {
      WaitForSingleObject(wake_, INFINITE);
      continue;
    }
    busy_ = true;
    PostMessageW(notify_, WM_APP_DOWNLOAD_STATE, 1, 0);
    if (job.isUpdate) RunUpdate();
    else Run(job);
    busy_ = false;
    PostMessageW(notify_, WM_APP_DOWNLOAD_STATE, 0, 0);
  }
}

void Downloader::Run(const DownloadJob& job) {
  std::wstring ytdlp = FindTool(L"yt-dlp.exe");
  std::wstring ffmpeg = FindTool(L"ffmpeg.exe");

  std::wstring format = job.maxHeight > 0
      ? L"bv*[height<=" + std::to_wstring(job.maxHeight) + L"]+ba/b[height<=" + std::to_wstring(job.maxHeight) + L"]"
      : L"bv*+ba/b";

  std::vector<std::wstring> args = {
      ytdlp, L"--newline", L"--no-playlist", L"--no-colors",
      L"-f", format, L"--merge-output-format", L"mp4",
      L"-P", job.folder, L"-o", L"%(title).150B [%(id)s].%(ext)s",
      L"--progress", L"--print", L"after_move:OVLFILE:%(filepath)s",
  };
  if (!ffmpeg.empty()) {
    args.push_back(L"--ffmpeg-location");
    args.push_back(ffmpeg);
  }
  args.push_back(L"--");
  args.push_back(job.url);

  std::wstring cmd;
  for (const auto& a : args) {
    if (!cmd.empty()) cmd += L' ';
    cmd += Quote(a);
  }

  Log(L"Starting: " + job.url);

  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE readPipe = nullptr, writePipe = nullptr;
  if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
    Log(L"Could not create a pipe for yt-dlp.");
    return;
  }
  SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

  HANDLE jobObject = CreateJobObjectW(nullptr, nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  SetInformationJobObject(jobObject, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = writePipe;
  si.hStdError = writePipe;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end());
  mutableCmd.push_back(L'\0');

  BOOL started = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                                CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, job.folder.c_str(), &si, &pi);
  CloseHandle(writePipe);
  if (!started) {
    Log(L"Could not start yt-dlp (error " + std::to_wstring(GetLastError()) + L").");
    CloseHandle(readPipe);
    CloseHandle(jobObject);
    return;
  }
  AssignProcessToJobObject(jobObject, pi.hProcess);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    job_ = jobObject;
    if (cancel_) TerminateJobObject(jobObject, 1);
  }
  ResumeThread(pi.hThread);
  CloseHandle(pi.hThread);

  std::string pending;
  auto Handle = [this](const std::wstring& line) {
    if (line.rfind(L"OVLFILE:", 0) == 0) {
      Post(WM_APP_DOWNLOAD_FILE, line.substr(8));
    } else if (line.rfind(L"[download]", 0) == 0 && line.find(L'%') != std::wstring::npos) {
      Post(WM_APP_DOWNLOAD_PROGRESS, line);
    } else {
      Log(line);
    }
  };
  char buf[4096];
  DWORD read = 0;
  while (ReadFile(readPipe, buf, sizeof(buf), &read, nullptr) && read > 0) {
    pending.append(buf, read);
    size_t nl;
    while ((nl = pending.find_first_of("\r\n")) != std::string::npos) {
      std::string line = pending.substr(0, nl);
      pending.erase(0, nl + 1);
      if (!line.empty()) Handle(Utf8ToWide(line));
    }
  }
  if (!pending.empty()) Handle(Utf8ToWide(pending));
  CloseHandle(readPipe);

  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    job_ = nullptr;
  }
  CloseHandle(jobObject);

  if (cancel_) Log(L"Cancelled.");
  else if (code == 0) Log(L"Finished. Saved to " + job.folder);
  else Log(L"yt-dlp exited with code " + std::to_wstring(code) + L".");
}

void Downloader::RunUpdate() {
  std::wstring toolsDir = ExeDir() + L"\\tools";
  std::wstring localYt = toolsDir + L"\\yt-dlp.exe";
  SHCreateDirectoryExW(nullptr, toolsDir.c_str(), nullptr);

  if (GetFileAttributesW(localYt.c_str()) == INVALID_FILE_ATTRIBUTES) {
    Log(L"Downloading latest yt-dlp.exe into " + toolsDir + L"\u2026");
    HRESULT hr = URLDownloadToFileW(
        nullptr, L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe",
        localYt.c_str(), 0, nullptr);
    if (FAILED(hr)) {
      Log(L"Could not download yt-dlp.exe (HRESULT 0x" +
          [&] { wchar_t b[16]; swprintf_s(b, L"%08X", static_cast<unsigned>(hr)); return std::wstring(b); }() + L").");
      return;
    }
    Log(L"Downloaded " + localYt);
  } else {
    Log(L"Checking for yt-dlp updates\u2026");
  }

  std::wstring cmd = Quote(localYt) + L" -U";
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE readPipe = nullptr, writePipe = nullptr;
  if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
    Log(L"Could not create a pipe for yt-dlp.");
    return;
  }
  SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = writePipe;
  si.hStdError = writePipe;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end());
  mutableCmd.push_back(L'\0');

  BOOL started = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                                CREATE_NO_WINDOW, nullptr, toolsDir.c_str(), &si, &pi);
  CloseHandle(writePipe);
  if (!started) {
    Log(L"Could not run yt-dlp -U (error " + std::to_wstring(GetLastError()) + L").");
    CloseHandle(readPipe);
    return;
  }
  CloseHandle(pi.hThread);

  std::string pending;
  char buf[4096];
  DWORD read = 0;
  while (ReadFile(readPipe, buf, sizeof(buf), &read, nullptr) && read > 0) {
    pending.append(buf, read);
    size_t nl;
    while ((nl = pending.find_first_of("\r\n")) != std::string::npos) {
      std::string line = pending.substr(0, nl);
      pending.erase(0, nl + 1);
      if (!line.empty()) Log(Utf8ToWide(line));
    }
  }
  if (!pending.empty()) Log(Utf8ToWide(pending));
  CloseHandle(readPipe);

  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess);
  if (code == 0) Log(L"yt-dlp is up to date.");
  else Log(L"yt-dlp -U exited with code " + std::to_wstring(code) + L".");
}

}  // namespace ovl
