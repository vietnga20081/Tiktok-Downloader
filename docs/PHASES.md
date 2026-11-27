# PHASES.md – Roadmap buildable

Mỗi Phase là một mốc có thể configure, compile và chạy độc lập. Không chuyển Phase khi tiêu chí nghiệm thu chưa đạt.

## Phase 1 – UI Foundation (đã có mã nguồn khởi tạo)

**Mục tiêu:** có cửa sổ Qt6 chạy được, bố cục hoàn chỉnh, danh sách mẫu, chọn/bỏ chọn, chọn thư mục, dán link và cấu hình UI.

**Deliverables**
- CMake + C++17.
- MainWindow, VideoRowWidget.
- Sidebar, scan/download controls, progress tổng, log.
- Dữ liệu mẫu để kiểm thử layout.
- Chưa thực hiện network/download thật.

**Build:** `cmake --preset mingw-release` → `cmake --build --preset release`.

**Nghiệm thu**
- App mở/đóng bình thường.
- Resize cửa sổ không vỡ layout.
- Chọn tất cả/bỏ chọn cập nhật summary.
- Chọn folder và paste URL hoạt động.
- Không có tác vụ giả được báo thành công.

## Phase 2 – TikTok Scanner

**Mục tiêu:** tích hợp yt-dlp và quét URL/profile.

**Deliverables**
- `RuntimeLocator`, `YtDlpProcess`, `ScanService`.
- Chạy `yt-dlp --dump-single-json --flat-playlist --playlist-items 1:N`.
- `--print channel_id` khi cần phân giải Channel ID.
- Cookies browser theo lựa chọn.
- Parse JSON bằng Qt JSON (`QJsonDocument`).
- Deduplicate theo video ID/URL.
- Fallback URL đơn đúng như yêu cầu nguồn.
- Error reporting và timeout.

**Buildable checkpoint:** scanner có interface fake và real; Phase 1 UI vẫn chạy nếu chưa có yt-dlp.

**Nghiệm thu**
- Quét link video đơn và profile.
- Channel ID nhập tay và tự resolve.
- Limit 1, 20, 500.
- JSON lỗi/empty/partial không crash.
- Scan không block UI.
- Browser cookie không khả dụng phải báo lỗi rõ.

## Phase 3 – Download Queue

**Mục tiêu:** tải từng video theo queue và cập nhật progress.

**Deliverables**
- `DownloadQueueService`, `DownloadTask`, `ProgressParser`.
- QProcess với program/arguments tách biệt.
- `--newline --continue --no-playlist -f mp4/best`.
- Output template, archive và thư mục theo username.
- Progress từng video + tổng, speed, ETA, elapsed.
- Stop có kiểm soát và tiếp tục file `.part`.
- Pause/resume theo mô hình restart với `--continue` ở Windows; không giả vờ pause process nếu chưa thực sự pause.

**Nghiệm thu**
- Tải 1 và nhiều video.
- File trùng archive không tải lại.
- Tên file Unicode.
- Stop trong lúc tải không làm hỏng app.
- Resume tải tiếp từ file tạm khi backend hỗ trợ.
- Exit code khác 0 hiển thị lỗi.

## Phase 4 – Audio, Settings, UX hardening

**Mục tiêu:** hoàn thiện chức năng noise, lưu cấu hình và trải nghiệm.

**Deliverables**
- FFmpeg filter White/Pink/Brown.
- Video stream copy, audio AAC 128k.
- Xác minh input có audio, kiểm tra output.
- Nếu xử lý lỗi giữ file gốc.
- Persist settings, migration version.
- Log rotation, open output folder.
- UI trạng thái, confirmation, error details.

**Nghiệm thu**
- Noise on/off và amplitude 0.00–0.15.
- Kiểm thử input không audio.
- File gốc không bị xóa nếu output lỗi.
- Settings được lưu và khôi phục.
- Không log dữ liệu nhạy cảm.

## Phase 5 – Release & Single EXE

**Mục tiêu:** tạo gói phân phối mục tiêu một file EXE.

**Deliverables**
- Chọn chiến lược Qt static hoặc bootstrap/self-extract.
- Nhúng yt-dlp.exe và ffmpeg.exe dưới dạng resources nếu giấy phép/kích thước cho phép.
- Extract an toàn vào `%LOCALAPPDATA%/TikTokDownloader/runtime/<version>/`.
- Kiểm tra hash và atomic extraction.
- Release build, version metadata, icon, signing nếu có.
- Kiểm thử máy Windows sạch, không cài Python/Qt.

**Nghiệm thu**
- Chạy trên máy sạch.
- Không cần Python.
- Không thiếu Qt plugin/platform dependency.
- Runtime helper được extract và kiểm tra.
- Update binary có rollback.
- Kiểm tra license notices và nghĩa vụ phân phối Qt/FFmpeg/yt-dlp.

## Definition of Done chung

- CMake configure thành công.
- Build Release thành công.
- Chạy smoke test.
- Không có warning nghiêm trọng chưa giải quyết.
- Có log lỗi và hướng xử lý.
- Tài liệu Phase được cập nhật.
- Không phá chức năng Phase trước.
