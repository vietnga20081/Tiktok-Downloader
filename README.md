# TikTok Downloader – C++ Multi-Platform Edition (Windows · macOS · Linux)

Ứng dụng Desktop đa nền tảng viết bằng C++17 và Qt6 Widgets, hỗ trợ **Windows 10/11 (x64)**, **macOS 11+ (Universal2: Apple Silicon & Intel)** và **Linux (x86_64 AppImage / tar.gz)**.

## Trạng thái

- **Phase 1 – UI Foundation (Hoàn tất):** giao diện Sáng/Tối co giãn tốt từ `900x600`, Sidebar cấu hình cuộn độc lập, thanh điều khiển hàng đợi tập trung, danh sách video có badge trạng thái & Copy URL, nhật ký phân loại `INFO`/`WARN`/`ERROR`.
- **Phase 2 – TikTok Scanner (Hoàn tất):** tích hợp `RuntimeLocator`, `YtDlpProcess` (`QProcess` tách riêng program/arguments, ẩn cửa sổ console, giới hạn bộ đệm, timeout & hủy cây tiến trình), `JsonParser` (khử trùng lặp ID/URL, lọc thông tin nhạy cảm log), `ScanService` (phân giải Channel ID, **Quét sâu thích ứng – Adaptive Deep Scan** tự động trượt qua các video đã tải để gom đủ số video mới tối đa hoặc tới cuối kênh, cookies trình duyệt, dự phòng URL video đơn) kèm bộ Unit Tests tự động (`TikTokDownloaderTests`).
- **Phase 3 – Download Queue (Hoàn tất):** tích hợp `DownloadStateMachine`, `DownloadQueueService`, `ProgressParser`, `ArchiveRepository` (đồng bộ hai chiều `downloaded.txt` / `archive.txt` và quét nhận diện file `.mp4` sẵn có), `FileSystem` (template ngày đăng + tiêu đề rút gọn Unicode + ID, thư mục `@username` an toàn), cơ chế Pause / Resume (`--continue` bảo toàn file `.part`) / Stop xác nhận trên Windows, tiến trình từng mục & tổng hợp kèm bộ Unit Tests (`TikTokDownloaderDownloadTests`).
- **Phase 4 – Audio, Settings & UX Hardening (Hoàn tất):** tích hợp `FfmpegProcess` & `AudioProcessingService` (trộn nhiễu White/Pink/Brown `0.00–0.15`, copy luồng video gốc `-c:v copy`, mã hóa AAC 128k, kiểm tra luồng audio đầu vào và bảo toàn nguyên vẹn file gốc khi lỗi), `SettingsService` (lưu nguyên tử JSON, xác thực biên và migration schema `v1 -> v2`), `LogRotator` (xoay vòng file nhật ký & ẩn dữ liệu nhạy cảm), hộp thoại **Chi tiết lỗi** trên từng hàng video kèm bộ Regression Tests (`TikTokDownloaderPhase4Tests`).
- **Phase 5 – Release & Single EXE (Hoàn tất hạ tầng đóng gói Full Portable):** tích hợp `EmbeddedRuntimeExtractor` & `SingleExeStub` / `BundlePacker` (đóng gói tự giải nén vào `%LOCALAPPDATA%/TikTokDownloader/`, kiểm tra SHA-256, kèm đầy đủ Qt6 DLLs/plugins + standalone `yt-dlp.exe` + `ffmpeg.exe`), nhúng icon đa phân giải `.ico`/`.qrc` & metadata phiên bản Windows `.rc`, thông báo bản quyền [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) trong ứng dụng, preset `mingw-static-release` và target đóng gói một file `package_single_exe` (`build/mingw-release/dist/TikTokDownloader-Portable.exe`).
- Build Phase 1 bằng Qt6 dynamic để phát triển. Single EXE là mục tiêu Release cuối, xem `docs/SINGLE_EXE.md`.

## Yêu cầu

- Windows 10/11 64-bit
- Qt 6.x Widgets, bộ kit MinGW 64-bit
- CMake 3.21+
- Ninja
- MinGW g++ tương thích với bộ Qt đang dùng

> Compiler phải khớp compiler dùng để build Qt. Không trộn Qt MinGW với MSVC hoặc một MinGW ABI khác.

## Build bằng PowerShell

`CMakePresets.json` mặc định trỏ tới bộ kit MSYS2 MinGW64 (`D:/msys64/mingw64`):

```powershell
$env:PATH = "D:\msys64\mingw64\bin;$env:PATH"
cmake --preset mingw-release
cmake --build --preset release
```

Nếu dùng bộ cài Qt MinGW độc lập ở đường dẫn khác (ví dụ `C:\Qt\6.x.x\mingw_64`), truyền đè `CMAKE_PREFIX_PATH`:

```powershell
$env:QT_ROOT = "C:\Qt\6.x.x\mingw_64"
$env:PATH = "$env:QT_ROOT\bin;$env:PATH"
cmake --preset mingw-release -DCMAKE_PREFIX_PATH="$env:QT_ROOT"
cmake --build --preset release
```

Nếu CMake không tự tìm thấy `g++`/Ninja, mở terminal từ Qt MinGW command prompt hoặc thêm thư mục `bin` của MinGW và Ninja vào `PATH`.

File build dự kiến:
- Ứng dụng phát triển (Qt dynamic): `build/mingw-release/TikTokDownloader.exe`
- Đóng gói Single EXE tự giải nén (kèm xác minh SHA-256):
  ```powershell
  cmake --build --preset release --target package_single_exe
  ```
  Xuất ra tại: `build/mingw-release/dist/TikTokDownloader-Portable.exe` (có thể truyền thêm `-DTTD_EMBED_YTDLP_PATH="C:\path\to\yt-dlp.exe" -DTTD_EMBED_FFMPEG_PATH="C:\path\to\ffmpeg.exe"` với bản binary độc lập khi configure).
- Unit & Regression tests (4 suites): chạy toàn bộ bằng `ctest --test-dir build/mingw-release --output-on-failure`

## Build bằng VS Code

1. Cài extension C/C++, CMake Tools.
2. Mở thư mục dự án.
3. Chọn kit MinGW khớp Qt.
4. Configure preset `mingw-release`.
5. Build preset `release`.

## Phát hành tự động đa nền tảng với GitHub Actions

Workflow [`.github/workflows/release.yml`](.github/workflows/release.yml) chạy song song trên 3 hệ điều hành (`windows-latest`, `macos-latest`, `ubuntu-22.04`), tự động tải và xác minh SHA-256 cho `yt-dlp` & `ffmpeg` độc lập của từng nền tảng, chạy toàn bộ 4 bộ kiểm thử `CTest`, và đóng gói 6 bản phân phối kèm `SHA256SUMS.txt` lên **GitHub Releases**:

- **Windows x64:** `TikTokDownloader-Windows-x64-Portable.exe` (Single-EXE) & `TikTokDownloader-Windows-x64.zip`
- **macOS Universal2 (Apple Silicon + Intel):** `TikTokDownloader-macOS-Universal.dmg` & `TikTokDownloader-macOS-Universal.zip`
- **Linux x86_64:** `TikTokDownloader-Linux-x86_64.AppImage` & `TikTokDownloader-Linux-x86_64.tar.gz`

Kích hoạt phát hành:
- **Cách 1 – Đẩy tag phiên bản:**
  ```powershell
  git tag -a v1.1.0 -m "TikTok Downloader v1.1.0"
  git push origin v1.1.0
  ```
- **Cách 2 – Chạy thủ công trên web:** Mở tab **Actions → Build & Release Multi-Platform (Windows, macOS, Linux) → Run workflow** và nhập tên tag.

## Tài liệu

- `docs/PROJECT.md`: mục tiêu, phạm vi, yêu cầu chức năng.
- `docs/ARCHITECTURE.md`: kiến trúc và ranh giới module.
- `docs/PHASES.md`: kế hoạch 5 Phase, mỗi Phase có tiêu chí build/test.
- `docs/BUILD_WINDOWS.md`: cấu hình môi trường.
- `docs/SINGLE_EXE.md`: chiến lược Single EXE và giới hạn thực tế.
- `docs/TEST_PLAN.md`: kiểm thử hồi quy.
- `docs/ANTIGRAVITY_MASTER_PROMPT.md`: prompt triển khai theo Phase.

## Lưu ý nguồn tải

Ứng dụng dùng yt-dlp làm backend tải và FFmpeg để xử lý media. Người dùng cần tuân thủ điều khoản nền tảng, quyền tác giả và quyền riêng tư. Không vượt cơ chế xác thực hoặc truy cập trái phép.
