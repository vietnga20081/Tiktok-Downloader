# ARCHITECTURE.md

## 1. Nguyên tắc

- UI chỉ hiển thị state và phát lệnh.
- Core không phụ thuộc QWidget.
- Process adapter là lớp duy nhất gọi yt-dlp/FFmpeg.
- Worker giao tiếp với UI qua Qt signals/slots.
- Dữ liệu tác vụ có kiểu rõ ràng; tránh truyền chuỗi log để điều khiển logic.
- Một nguồn sự thật cho trạng thái download.

## 2. Kiến trúc mục tiêu

```text
MainWindow
  ├── Sidebar / SettingsPanel
  ├── VideoListView
  │     └── VideoRowWidget
  ├── SummaryPanel
  └── LogPanel
        |
Application Services
  ├── ScanService
  ├── DownloadQueueService
  ├── SettingsService
  └── AudioProcessingService
        |
Core / Domain
  ├── VideoItem
  ├── DownloadTask
  ├── DownloadState
  ├── ProgressInfo
  └── DownloadOptions
        |
Infrastructure
  ├── YtDlpProcess
  ├── FfmpegProcess
  ├── JsonParser
  ├── ArchiveRepository
  ├── FileSystem
  └── EmbeddedRuntimeExtractor
```

## 3. Module mục tiêu

| Module | Trách nhiệm |
|---|---|
| `MainWindow` | Composition, UI events, state presentation |
| `VideoRowWidget` | Một hàng video và progress |
| `ScanService` | Tạo lệnh scan, parse JSON, deduplicate |
| `YtDlpProcess` | Chạy yt-dlp, stdout/stderr, exit code |
| `DownloadQueueService` | Queue, pause/resume/stop, aggregate progress |
| `ProgressParser` | Parse output progress; unit test độc lập |
| `FfmpegProcess` | Thực thi filter audio và kiểm tra kết quả |
| `SettingsService` | QSettings/JSON, validate và migration |
| `ArchiveRepository` | Archive per output directory |
| `RuntimeExtractor` | Extract helper binaries từ resource khi single-exe |

### Bố cục UI thực tế (Phase 1 Redesign)
- **`MainWindow`**:
  - Kích thước tối thiểu `900x600`, bật `HighDpiScaleFactorRoundingPolicy::PassThrough`.
  - **Sidebar cấu hình (`SettingsPanel`)**: bọc trong `QScrollArea` độc lập để không tràn trên màn hình nhỏ/DPI cao; quản lý thư mục lưu (chọn + mở Explorer), tham số quét, cookies, archive và bộ lọc âm thanh (tự động khóa control con khi tắt noise).
  - **Workspace chính**: thanh nhập URL & nút Quét hợp nhất; thẻ điều khiển hàng đợi (`Download`, `Pause`, `Resume`, `Stop`) gắn liền tiến trình tổng/tốc độ/ETA; `QSplitter` dọc phân tách danh sách video và nhật ký phân loại `[INFO]` / `[WARN]` / `[ERROR]`.
  - **Hệ thống Theme**: chuyển đổi Sáng / Tối trực tiếp bằng cách đồng bộ `QPalette` (Fusion) và QSS token.
- **`VideoRowWidget`**:
  - Quản lý trạng thái hiển thị qua `VideoRowWidget::State` ánh xạ với State Machine mục 4 thông qua dynamic property `rowState` (cập nhật cả nhãn chữ lẫn màu badge/progress bar).
  - Tự động cắt gọn tiêu đề và metadata (`Qt::ElideRight` khi resize) để chống tràn ngang; cung cấp API đóng gói `setSelected(bool, bool)`, `setProgress(double, ...)` và tín hiệu `copyUrlRequested`.

### Ranh giới thư mục đã triển khai (Phase 2 – Phase 4)
- `src/core/` (`VideoItem.h`, `ScanTypes.h`, `DownloadState.h/.cpp`, `ProgressInfo.h`, `DownloadOptions.h`, `DownloadTask.h`): mô hình dữ liệu và `DownloadStateMachine` thuần `Qt6::Core`, không phụ thuộc `QWidget` (được kiểm chứng ở mức CMake qua target tĩnh `TikTokDownloaderCore`).
- `src/infrastructure/` (`RuntimeLocator`, `YtDlpProcess`, `FfmpegProcess`, `JsonParser`, `ProgressParser`, `FileSystem`, `ArchiveRepository`, `LogRotator`):
  - `RuntimeLocator`: dò tìm `yt-dlp.exe` và `ffmpeg.exe` theo thứ tự override → thư mục cạnh EXE (`bin/`, `runtime/`, `tools/`) → `%LOCALAPPDATA%/TikTokDownloader/runtime/<version>/` → `PATH`.
  - `YtDlpProcess` & `FfmpegProcess`: bọc `QProcess` (`SeparateChannels`, `CREATE_NO_WINDOW`, tách riêng executable + arguments, giới hạn bộ đệm, leo thang `terminate()` → `taskkill /T /F`) cùng các fake runner phục vụ kiểm thử.
  - `JsonParser` & `LogRotator`: kiểm tra scheme/domain `tiktok.com`, khử trùng lặp ID/URL, lọc bỏ `Cookie`/`Bearer`/`sessionid`/`msToken` trước khi hiển thị hoặc ghi xuống nhật ký xoay vòng (`tiktok_downloader.log`, `.1`, `.2`, `.3`).
  - `ProgressParser`, `FileSystem`, `ArchiveRepository`: phân tích output `--newline`, chuẩn hóa tên thư mục Windows, tạo template `%(upload_date|NA)s_%(title).60s_%(id)s.%(ext)s`, xác minh file đầu ra hợp lệ và quản lý `archive.txt`.
- `src/services/` (`ScanService`, `DownloadQueueService`, `AudioProcessingService`, `SettingsService`):
  - `ScanService`: kiểm tra phiên bản, phân giải `channel_id`, quét playlist phẳng `1:N`, báo lỗi cookies rõ ràng và fallback URL video đơn.
  - `DownloadQueueService`: hàng đợi tải tuần tự, kiểm tra `archive.txt`, điều phối `Downloading -> ProcessingAudio -> Completed / Failed`, `Pause / Resume (--continue)` và `Stop`.
  - `AudioProcessingService`: kiểm tra sự tồn tại của luồng `Audio:` bằng `ffmpeg -i`, trộn nhiễu `anoisesrc` (`white`/`pink`/`brown`, biên độ `0.00–0.15`, `amix` `duration=first:normalize=0`) với `-c:v copy -c:a aac -b:a 128k` ra file tạm rồi hoán đổi có backup rollback (bảo toàn 100% file gốc nếu lỗi).
  - `SettingsService`: lưu cấu hình nguyên tử (`QSaveFile` JSON), kiểm tra biên giá trị, loại bỏ khóa nhạy cảm, hỗ trợ đường dẫn helper tùy chỉnh (`customYtDlpPath`, `customFfmpegPath`) và tự động nâng cấp schema `v1 -> v2`.
- `src/infrastructure/EmbeddedRuntimeExtractor` & `src/bootstrap/` (`SingleExeStub`, `BundlePacker`):
  - `EmbeddedRuntimeExtractor`: đọc manifest tài nguyên nhúng, xác minh SHA-256, giải nén nguyên tử vào `%LOCALAPPDATA%/TikTokDownloader/runtime/<version>/`, tự sửa file sai hash và rollback khi cập nhật thất bại; cung cấp `readEmbeddedLicenseNotices()`.
  - `SingleExeStub` & `BundlePacker`: đóng gói một file tự giải nén `TikTokDownloader-Portable.exe` tĩnh hoàn toàn (Win32 + `BCrypt` SHA-256 + `libz.a`), tự động gom đủ Qt plugins & MinGW transitive DLLs qua `windeployqt6` + `objdump -p`.
- `tests/` (`tst_scanner.cpp`, `tst_download.cpp`, `tst_phase4.cpp`, `tst_phase5.cpp`): 4 bộ kiểm thử tự động tích hợp `CTest`.

## 4. State machine

```text
Queued -> Preparing -> Downloading -> ProcessingAudio -> Completed
                         |                  |
                         v                  v
                       Paused             Failed
                         |
                         v
                    Downloading

Queued/Preparing/Downloading/ProcessingAudio -> Stopping -> Stopped
```

Quy tắc:
- Chỉ transition hợp lệ mới được chấp nhận.
- `Paused` không đồng nghĩa process đã dừng nếu backend chưa xác nhận.
- Windows resume nên ưu tiên cơ chế dừng có kiểm soát và khởi chạy lại yt-dlp với `--continue`, thay vì terminate tùy tiện.
- Stop phải gửi terminate, chờ timeout, sau đó mới kill process tree nếu cần.
- UI không tự suy ra Completed chỉ từ progress 100%; phải xác nhận exit code và file đầu ra.

## 5. Process management

Dùng `QProcess`:
- `SeparateChannels` hoặc `MergedChannels` tùy parser.
- Đọc stdout theo buffer, không giả định mỗi callback là một dòng hoàn chỉnh.
- Luôn xử lý `finished`, `errorOccurred`, timeout và user cancellation.
- Trên Windows, tạo process không hiện console nếu phù hợp.
- Không ghép command thành một chuỗi shell. Dùng program + arguments để tránh lỗi quoting/injection.
- Đường dẫn binary lấy từ RuntimeLocator, không phụ thuộc current working directory.

## 6. Threading

- Qt Widgets chỉ chạy main thread.
- QProcess có thể được sở hữu bởi worker QObject moveToThread hoặc quản lý trong event loop thread riêng.
- Không gọi QWidget trực tiếp từ worker.
- Dùng queued signal/slot.
- Không tạo một thread mới cho mỗi dòng log.
- Queue worker có cancellation token/state được bảo vệ bằng mutex hoặc signal slot.

## 7. Model gợi ý

`VideoItem`: id, title, webpageUrl, uploader, uploadDate, selected, state, percent, speed, eta, outputPath, errorMessage.

`DownloadOptions`: outputRoot, createChannelFolder, archiveEnabled, cookieBrowser, formatSelector, audioNoiseEnabled, noiseType, noiseAmplitude.

`ProgressInfo`: percent, downloadedBytes, totalBytes, speedBytesPerSecond, etaSeconds.

## 8. Bảo mật và độ tin cậy

- Validate URL scheme/host trước khi đưa vào backend.
- Không dùng shell interpolation.
- Không log cookie contents, browser profile data hay token.
- Không ghi đè file ngoài output directory đã chọn.
- Giới hạn kích thước JSON/log buffer.
- Xử lý tên file Unicode và ký tự Windows không hợp lệ.
