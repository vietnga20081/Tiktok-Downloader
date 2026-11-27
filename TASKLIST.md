# TASKLIST

## Phase 1 – UI Foundation
- [x] CMake/C++17 skeleton
- [x] MainWindow and sidebar
- [x] Video row and per-row progress presentation
- [x] Overall progress and status panel
- [x] Select all / deselect all
- [x] Browse output folder
- [x] Paste URL
- [x] Demo data clearly marked as demo
- [x] UI Redesign (Light/Dark theme, unified queue toolbar, open folder, Copy URL, status badges)
- [x] Build on target Windows Qt/MinGW machine
- [x] DPI and Vietnamese font verification

## Phase 2 – Scanner
- [x] RuntimeLocator and yt-dlp version check
- [x] QProcess wrapper
- [x] Channel ID resolver
- [x] Scan JSON parser
- [x] Cookies selection
- [x] Stop/timeout handling
- [x] Unit tests

## Phase 3 – Download
- [x] Domain models and state machine
- [x] Queue service
- [x] Progress parser
- [x] Archive/output templates
- [x] Pause/resume/stop semantics
- [x] Aggregate progress

## Phase 4 – Audio and hardening
- [x] FFmpeg integration
- [x] Noise filters
- [x] Settings persistence
- [x] Logging and error UX
- [x] Regression tests

## Phase 5 – Single EXE
- [x] Qt static toolchain preset (`mingw-static-release`) & static Win32 Self-Extracting Single EXE (`package_single_exe`)
- [x] Resource embedding (`.qrc` manifest generator + Windows `.rc` version metadata)
- [x] Safe runtime extraction (`EmbeddedRuntimeExtractor` atomic temp-write & upgrade rollback)
- [x] Hash verification (SHA-256 verification on both resource helpers & self-extracting bundle)
- [x] License notices (`THIRD_PARTY_NOTICES.txt` embedded + in-app viewer dialog)
- [ ] Clean-machine release tests (cần nghiệm thu thực tế trên máy Windows 10/11 sạch không cài Qt/MinGW/Python sau khi nhúng bản standalone `yt-dlp.exe` & static `ffmpeg.exe`)
