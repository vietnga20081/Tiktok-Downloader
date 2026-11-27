# TEST_PLAN.md

## Phase 1 – UI
- Launch/close.
- Resize 900x600, 1050x710, maximize.
- Chọn tất cả/bỏ chọn.
- Summary count.
- Browse folder.
- Paste URL khi clipboard có/không có text.
- Empty URL validation.
- Kiểm tra font tiếng Việt và DPI scaling.

## Phase 2 – Scan
- URL profile hợp lệ.
- URL video đơn.
- Channel ID nhập tay.
- Resolve Channel ID.
- Limit min/max.
- Cookies none/Chrome/Edge/Firefox.
- yt-dlp thiếu, lỗi exit code, timeout.
- JSON malformed, empty entries, missing ID/title/url.
- Duplicate entries.
- Stop scan.

## Phase 3 – Download
- Một video/nhiều video.
- Archive hit/miss.
- `.part` resume.
- Pause/resume/stop.
- Process crash.
- Output path có dấu/khoảng trắng.
- Disk full/permission denied.
- Network interruption.
- Tổng progress không vượt 100%.

## Phase 4 – Audio/settings
- White/Pink/Brown.
- Amplitude 0, 0.03, 0.15.
- Video có audio/không audio.
- FFmpeg missing/failure.
- File gốc được giữ.
- Settings save/load/migration.
- Log rotation.

## Phase 5 – Release
- Windows 10/11 x64 sạch.
- Không Python, Qt, MinGW.
- First run extraction.
- Corrupt extracted helper/hash mismatch.
- Antivirus scan.
- Upgrade/rollback.
- License notices.
