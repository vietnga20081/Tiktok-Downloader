# BUILD_WINDOWS.md

## 1. Kiểm tra môi trường

Trong PowerShell:

```powershell
cmake --version
ninja --version
g++ --version
qmake6 --version
```

Qt và compiler phải cùng toolchain/ABI. Nếu Qt cài với MinGW 64-bit, dùng đúng MinGW tương ứng trong Qt Tools.

## 2. Thiết lập biến môi trường

Ví dụ minh họa; thay bằng đường dẫn kit thực tế:

```powershell
$env:QT_ROOT = "C:\Qt\6.11.2\mingw_64"
$env:PATH = "$env:QT_ROOT\bin;$env:PATH"
```

Không mặc định rằng đường dẫn ví dụ tồn tại trên máy.

## 3. Configure/build

```powershell
cmake --preset mingw-release
cmake --build --preset release
```

Debug:

```powershell
cmake --preset mingw-debug
cmake --build --preset debug
```

## 4. Lỗi thường gặp

- `Qt6Config.cmake not found`: QT_ROOT/CMAKE_PREFIX_PATH sai hoặc cài thiếu Qt Widgets.
- `No CMAKE_CXX_COMPILER`: chưa đưa MinGW bin vào PATH.
- `ninja not found`: cài Ninja và thêm PATH.
- `undefined reference`/ABI mismatch: compiler không khớp Qt kit.
- Chạy exe báo thiếu Qt6Widgets.dll: đây là build dynamic; dùng `windeployqt` cho dev test hoặc cấu hình static ở Phase 5.
- Plugin platform `windows` thiếu: kiểm tra Qt platform plugin deployment.

## 5. VS Code

Cài:
- C/C++ (Microsoft)
- CMake Tools
- CMake
- (Tùy chọn) clangd nếu cấu hình compile_commands.json.

Mở thư mục dự án, chọn CMake Preset, chọn compiler kit phù hợp, Configure rồi Build.
