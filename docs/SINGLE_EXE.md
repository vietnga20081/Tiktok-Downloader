# SINGLE_EXE.md – Chiến lược phân phối một file

## 1. Sự thật kỹ thuật

Một file EXE duy nhất có thể đạt được, nhưng không tự động đồng nghĩa file nhỏ. App cần Qt, yt-dlp và FFmpeg. Nếu tất cả được nhúng, kích thước EXE sẽ bao gồm các binary đó. Khi chạy, helper có thể được giải nén ra thư mục dữ liệu người dùng.

## 2. Phương án mục tiêu

- Qt6 static build tương thích MinGW và C++17.
- Link Qt cần thiết vào executable.
- Embed yt-dlp.exe và ffmpeg.exe trong Qt resources (`.qrc`) hoặc resource object.
- Khi khởi chạy, extract vào `%LOCALAPPDATA%/TikTokDownloader/runtime/<app-version>/`.
- Tính SHA-256 và so sánh với manifest build-time.
- Ghi file tạm rồi rename atomic; không ghi đè binary đang chạy.
- Dùng `QProcess` gọi helper đã extract.
- Có thể cho phép người dùng thay helper bằng bản riêng trong Settings nâng cao, nhưng mặc định dùng bản đã đóng gói.

## 3. Qt static và giấy phép

Qt static linking có thể kéo theo nghĩa vụ LGPL/GPL/commercial tùy module, cách phân phối và cách build. Cần rà soát giấy phép hiện hành, cung cấp notices và đáp ứng yêu cầu relink/reverse-engineering theo license áp dụng. Không được coi static linking là miễn nghĩa vụ license.

## 4. yt-dlp và FFmpeg

- Kiểm tra license và nguồn phát hành của từng binary.
- FFmpeg build có thể có cấu hình license khác nhau tùy codec; lưu lại thông tin build/configuration.
- Phân phối notices tương ứng.
- Cố định phiên bản đã kiểm thử, không tải binary tùy tiện từ mirror.
- Nếu có cơ chế update, xác minh hash/chữ ký trước khi thay thế.

## 5. Trade-off

| Cách | Kết quả |
|---|---|
| Qt dynamic + helper cạnh EXE | Dễ dev, không phải single file |
| Qt dynamic + helper embedded | Vẫn cần Qt DLL ngoài |
| Qt static + helper embedded | Phù hợp mục tiêu single EXE |
| Bootstrap EXE tải helper lúc chạy | EXE ban đầu nhỏ hơn nhưng cần internet và kiểm soát supply chain |

## 6. Điều kiện phát hành

Single EXE chỉ được xác nhận sau khi chạy trên máy Windows sạch, không có Qt/MinGW/Python. Phải test cả Windows platform plugin, TLS/network, browser cookies, FFmpeg codecs, antivirus false positive và extraction permissions.

## 7. Cấu trúc triển khai thực tế trong dự án

Dự án cung cấp song song 2 lộ trình đóng gói:

1. **Self-Extracting Single EXE (`package_single_exe` – hoạt động ngay trên MSYS2 MinGW64 dynamic Qt):**
   - `SingleExeStub` liên kết tĩnh hoàn toàn C/C++ runtime + `libz.a` + Windows CNG (`BCrypt` SHA-256), không phụ thuộc bất kỳ DLL ngoài hệ điều hành nào.
   - `TikTokBundlePacker` chạy `windeployqt6` kết hợp quét đệ quy `objdump -p` để thu thập đầy đủ mọi DLL bắc cầu của Qt6/MinGW, nén zlib và gắn kèm chữ ký băm SHA-256 toàn cục + từng file vào `dist/TikTokDownloader-Portable.exe`.
   - Khi chạy, gói tự xác minh SHA-256 và giải nén nguyên tử (có rollback) vào `%LOCALAPPDATA%\TikTokDownloader\bundle\<version>-<hash>\`.
2. **Static Qt + Embedded Resource (`mingw-static-release` + `EmbeddedRuntimeExtractor`):**
   - Khi có bộ kit Qt6 static, configure preset `mingw-static-release` kèm `-DTTD_EMBED_YTDLP_PATH` và `-DTTD_EMBED_FFMPEG_PATH` (phải là bản standalone PyInstaller `yt-dlp.exe` và static `ffmpeg.exe`; script `cmake/GenerateRuntimeQrc.cmake` tự động cảnh báo nếu phát hiện stub phụ thuộc Python hoặc FFmpeg shared DLL).
   - `EmbeddedRuntimeExtractor` giải nén an toàn vào `%LOCALAPPDATA%/TikTokDownloader/runtime/<version>/`, kiểm tra SHA-256 trước và sau khi ghi tạm, tự khôi phục khi file trên đĩa bị hỏng và rollback nếu cập nhật lỗi.
