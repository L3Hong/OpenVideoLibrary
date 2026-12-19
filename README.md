# Open Video Library (C++ / Win32 + CEF)

A native C++20 Win32 + Chromium Embedded Framework (CEF) desktop application in its own folder, built with CMake and a Visual Studio `.sln`.

## Features

- **Browser-first window (`Browser` tab):** Embedded Chromium view with service tiles (`resources/home.html`) for Prime Video, Netflix, Disney+, Max, Hulu, Peacock, Paramount+, Crunchyroll, Apple TV+, Stan, Binge, YouTube, Twitch, Vimeo, Dailymotion, ABC iview, SBS On Demand, BBC, PBS, X, Facebook Watch, and Instagram.
- **Focus mode (`F11` or `Focus` button):** Hides the toolbar and expands the browser to full screen on the current monitor (`Esc` exits focus mode).
- **Local Video Library (`Library` tab):** Import existing MP4/MKV/WebM/MOV/AVI/M4V files (or drag-and-drop), search by title, play with the default media player, reveal in Explorer, and persist entries to `library.json` beside the executable.
- **Unprotected Media Downloads (`Downloads` tab):** Queue downloads through `yt-dlp.exe` and `ffmpeg.exe` with quality limits and an explicit rights-confirmation checkbox. DRM-protected streaming services are played in the Browser tab only and are not downloaded or recorded.

## Building (Visual Studio `.sln` via CMake)

From a PowerShell or Developer Command Prompt:

```powershell
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Insiders\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 18 2026" -A x64
& $cmake --build build --config Release
```

You can then open `build\OpenVideoLibraryCpp.slnx` directly in Visual Studio 2026, select `Release | x64` (or `Debug | x64`), and build/run `OpenVideoLibrary`.

To point at a different CEF binary distribution, pass `-DCEF_ROOT=<path>`.
