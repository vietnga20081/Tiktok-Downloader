# PROJECT.md – TikTok Downloader C++ Edition

## 1. Tầm nhìn

Chuyển ứng dụng `download.py` sang ứng dụng desktop Windows C++17 + Qt6. Giữ nghiệp vụ cốt lõi, cải thiện UI/UX, độ ổn định, khả năng quan sát tác vụ và khả năng đóng gói.

## 2. Mục tiêu

- Không yêu cầu cài Python trên máy người dùng.
- UI không bị treo khi scan/download/FFmpeg chạy.
- Mỗi video có trạng thái và tiến trình riêng.
- Có tiến trình tổng, tốc độ, ETA, thời gian chạy và nhật ký.
- Hỗ trợ pause/resume/stop có hành vi rõ ràng trên Windows.
- Cấu hình được lưu qua các lần chạy.
- Có thể build/test từng Phase độc lập.
- Bản phân phối cuối hướng tới một file EXE.

## 3. Phạm vi chức năng kế thừa từ download.py

### Đầu vào và quét
- Nhập URL video hoặc hồ sơ TikTok.
- Channel ID/secUid tùy chọn; nếu để trống, backend thử phân giải từ URL.
- Giới hạn số video quét.
- Hỗ trợ cookies-from-browser: none, Chrome, Edge, Firefox.
- Quét dạng playlist phẳng, đọc JSON và dựng danh sách video.
- Nếu scan hồ sơ thất bại nhưng URL là video hợp lệ, đưa URL đơn vào danh sách theo fallback hiện tại.

### Danh sách
- Checkbox từng video.
- Chọn tất cả / bỏ chọn tất cả.
- Tiêu đề, URL/ID, trạng thái, progress riêng.
- Tổng số video và số video được chọn.

### Download
- Tải tuần tự theo hàng đợi ở phiên bản tương thích đầu tiên.
- `--continue`, `--no-playlist`, định dạng ưu tiên `mp4/best`.
- Output template gồm ngày đăng, tiêu đề rút gọn, ID.
- Download archive để tránh tải trùng.
- Tạo thư mục `@username` tùy chọn.
- Theo dõi output yt-dlp để lấy progress, speed, ETA và đường dẫn file.
- Stop yêu cầu dừng tiến trình và giữ file tạm có thể tiếp tục.
- Pause/resume trên Windows phải được thiết kế và kiểm thử; không được giả định `terminate()` là pause.

### Audio
- Bật/tắt trộn nhiễu âm thanh.
- White/Pink/Brown noise.
- Biên độ cấu hình 0.00–0.15.
- FFmpeg map video stream copy, audio AAC.
- Nếu video không có audio hoặc filter thất bại: báo lỗi rõ ràng và giữ file gốc.

### Cấu hình và log
- Thư mục lưu mặc định.
- URL/Channel ID, giới hạn, cookies, archive, thư mục kênh, noise.
- Nhật ký có timestamp và phân loại INFO/WARN/ERROR.
- Không ghi cookie hoặc dữ liệu xác thực nhạy cảm vào log.

## 4. Nâng cấp UX

- Giao diện sáng/tối nhất quán, typography rõ ràng.
- Sidebar cấu hình; vùng nội dung danh sách.
- Card video gọn, progress dễ quan sát.
- Trạng thái có nhãn chữ, không chỉ dùng màu.
- Nút thao tác được enable/disable theo state machine.
- Xác nhận khi dừng hàng đợi hoặc đóng ứng dụng đang tải.
- Hiển thị lỗi có hướng xử lý, không chỉ exit code.
- Có nút mở thư mục đầu ra và copy URL.

## 5. Ngoài phạm vi ban đầu

- Không tự động đăng nhập hoặc thu thập thông tin tài khoản.
- Không bypass paywall, DRM, CAPTCHA hay biện pháp bảo vệ truy cập.
- Không hứa tải được mọi video; khả năng phụ thuộc yt-dlp, quyền truy cập, khu vực và thay đổi nền tảng.
- Không tự cập nhật binary mà không xác minh nguồn và chữ ký/hash.

## 6. Tiêu chí hoàn thành

- Tất cả Phase đều configure/build được.
- Không block UI thread.
- Không truy cập QWidget từ worker thread.
- Mọi tiến trình con được quản lý vòng đời và dọn dẹp an toàn.
- Không làm mất file tải dở khi pause/stop.
- Có test cho parser progress, JSON scan, archive, path và state machine.
- Release package được kiểm thử trên máy Windows sạch.
