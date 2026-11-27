#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>

#include "bootstrap/SingleExeFormat.h"

#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

class Sha256Hasher final
{
public:
    Sha256Hasher()
    {
        if (NT_SUCCESS(BCryptOpenAlgorithmProvider(&m_alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) {
            DWORD objLen = 0;
            DWORD cbData = 0;
            if (NT_SUCCESS(BCryptGetProperty(
                    m_alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen),
                    sizeof(objLen), &cbData, 0))) {
                m_objBuf.resize(objLen);
                if (NT_SUCCESS(BCryptCreateHash(
                        m_alg, &m_hash, m_objBuf.data(), objLen, nullptr, 0, 0))) {
                    m_valid = true;
                }
            }
        }
    }

    ~Sha256Hasher()
    {
        if (m_hash) {
            BCryptDestroyHash(m_hash);
        }
        if (m_alg) {
            BCryptCloseAlgorithmProvider(m_alg, 0);
        }
    }

    bool isValid() const { return m_valid; }

    bool update(const void *data, size_t len)
    {
        if (!m_valid) {
            return false;
        }
        const auto *ptr = static_cast<const UCHAR *>(data);
        size_t offset = 0;
        while (offset < len) {
            const ULONG chunk = static_cast<ULONG>(
                (len - offset > 16 * 1024 * 1024) ? (16 * 1024 * 1024) : (len - offset));
            if (!NT_SUCCESS(BCryptHashData(m_hash, const_cast<PUCHAR>(ptr + offset), chunk, 0))) {
                return false;
            }
            offset += chunk;
        }
        return true;
    }

    bool finalize(uint8_t outDigest[32])
    {
        if (!m_valid) {
            return false;
        }
        return NT_SUCCESS(BCryptFinishHash(m_hash, outDigest, 32, 0));
    }

private:
    BCRYPT_ALG_HANDLE m_alg{nullptr};
    BCRYPT_HASH_HANDLE m_hash{nullptr};
    std::vector<UCHAR> m_objBuf;
    bool m_valid{false};
};

std::wstring bytesToHexLowerW(const uint8_t *bytes, size_t count)
{
    static constexpr wchar_t kHex[] = L"0123456789abcdef";
    std::wstring out;
    out.reserve(count * 2);
    for (size_t i = 0; i < count; ++i) {
        out.push_back(kHex[(bytes[i] >> 4) & 0x0F]);
        out.push_back(kHex[bytes[i] & 0x0F]);
    }
    return out;
}

std::wstring utf8ToWide(const std::string &utf8)
{
    if (utf8.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return wide;
}

bool readExact(HANDLE hFile, void *buf, DWORD bytesToRead)
{
    auto *dst = static_cast<uint8_t *>(buf);
    DWORD total = 0;
    while (total < bytesToRead) {
        DWORD got = 0;
        if (!ReadFile(hFile, dst + total, bytesToRead - total, &got, nullptr) || got == 0) {
            return false;
        }
        total += got;
    }
    return true;
}

bool writeExact(HANDLE hFile, const void *buf, size_t bytesToWrite)
{
    const auto *src = static_cast<const uint8_t *>(buf);
    size_t offset = 0;
    while (offset < bytesToWrite) {
        const DWORD chunk = static_cast<DWORD>(
            (bytesToWrite - offset > 4 * 1024 * 1024) ? (4 * 1024 * 1024) : (bytesToWrite - offset));
        DWORD written = 0;
        if (!WriteFile(hFile, src + offset, chunk, &written, nullptr) || written != chunk) {
            return false;
        }
        offset += written;
    }
    return true;
}

bool seekFile64(HANDLE hFile, uint64_t pos)
{
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(pos);
    return SetFilePointerEx(hFile, li, nullptr, FILE_BEGIN) != FALSE;
}

bool computeDiskFileSha256(const std::wstring &path, uint8_t outSha256[32], uint64_t *sizeOut = nullptr)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0) {
        CloseHandle(h);
        return false;
    }
    if (sizeOut) {
        *sizeOut = static_cast<uint64_t>(sz.QuadPart);
    }

    Sha256Hasher hasher;
    if (!hasher.isValid()) {
        CloseHandle(h);
        return false;
    }

    std::vector<uint8_t> buf(64 * 1024);
    uint64_t rem = static_cast<uint64_t>(sz.QuadPart);
    while (rem > 0) {
        const DWORD toRead = static_cast<DWORD>(rem > buf.size() ? buf.size() : rem);
        DWORD got = 0;
        if (!ReadFile(h, buf.data(), toRead, &got, nullptr) || got == 0) {
            CloseHandle(h);
            return false;
        }
        if (!hasher.update(buf.data(), got)) {
            CloseHandle(h);
            return false;
        }
        rem -= got;
    }

    CloseHandle(h);
    return hasher.finalize(outSha256);
}

bool isSafeRelativePath(const std::wstring &rel)
{
    if (rel.empty() || rel[0] == L'/' || rel[0] == L'\\') {
        return false;
    }
    if (rel.find(L':') != std::wstring::npos || rel.find(L"..") != std::wstring::npos) {
        return false;
    }
    for (wchar_t ch : rel) {
        if (ch < 32) {
            return false;
        }
    }
    return true;
}

bool ensureParentDirsExist(const std::wstring &fullFilePath)
{
    size_t pos = 0;
    while ((pos = fullFilePath.find(L'\\', pos)) != std::wstring::npos) {
        const std::wstring dir = fullFilePath.substr(0, pos);
        if (!dir.empty() && dir.back() != L':') {
            CreateDirectoryW(dir.c_str(), nullptr);
        }
        ++pos;
    }
    return true;
}

std::wstring getDefaultExtractBaseDir(const uint8_t payloadSha256[32])
{
    wchar_t localAppData[MAX_PATH * 2]{};
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH * 2);
    std::wstring base = (len > 0 && len < MAX_PATH * 2) ? std::wstring(localAppData, len) : L".";
    const std::wstring hashPrefix = bytesToHexLowerW(payloadSha256, 8);
    return base + L"\\TikTokDownloader\\bundle\\1.0.0-" + hashPrefix;
}

void showFatalError(bool silentVerify, const wchar_t *message)
{
    if (!silentVerify) {
        MessageBoxW(nullptr, message, L"TikTok Downloader – Lỗi gói tự giải nén", MB_OK | MB_ICONERROR);
    }
}

} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    bool selfVerifyOnly = false;
    std::wstring customExtractDir;

    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg(argv[i]);
            if (arg == L"--ttd-self-verify") {
                selfVerifyOnly = true;
            } else if (arg == L"--ttd-extract-to" && i + 1 < argc) {
                customExtractDir = argv[++i];
            }
        }
    }

    wchar_t selfPathBuf[32768]{};
    const DWORD selfLen = GetModuleFileNameW(nullptr, selfPathBuf, 32768);
    if (selfLen == 0 || selfLen >= 32768) {
        if (argv) LocalFree(argv);
        return 2;
    }
    const std::wstring selfPath(selfPathBuf, selfLen);

    HANDLE hSelf = CreateFileW(selfPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hSelf == INVALID_HANDLE_VALUE) {
        showFatalError(selfVerifyOnly, L"Không thể mở tệp thực thi để đọc tài nguyên đóng gói.");
        if (argv) LocalFree(argv);
        return 3;
    }

    LARGE_INTEGER totalExeSize{};
    if (!GetFileSizeEx(hSelf, &totalExeSize)
        || static_cast<uint64_t>(totalExeSize.QuadPart) <= sizeof(ttd_bundle::BundleTrailer)) {
        CloseHandle(hSelf);
        showFatalError(selfVerifyOnly, L"Tệp thực thi chưa được gắn gói dữ liệu Single EXE.");
        if (argv) LocalFree(argv);
        return 4;
    }

    const uint64_t trailerPos =
        static_cast<uint64_t>(totalExeSize.QuadPart) - sizeof(ttd_bundle::BundleTrailer);
    ttd_bundle::BundleTrailer trailer{};
    if (!seekFile64(hSelf, trailerPos) || !readExact(hSelf, &trailer, sizeof(trailer))
        || std::memcmp(trailer.magic, ttd_bundle::kTrailerMagic, 8) != 0
        || trailer.payloadSize == 0
        || trailer.payloadOffset + trailer.payloadSize != trailerPos) {
        CloseHandle(hSelf);
        showFatalError(selfVerifyOnly, L"Cấu trúc gói Single EXE không hợp lệ hoặc đã bị hỏng.");
        if (argv) LocalFree(argv);
        return 5;
    }

    const std::wstring targetRoot = customExtractDir.empty()
        ? getDefaultExtractBaseDir(trailer.payloadSha256)
        : customExtractDir;
    const std::wstring markerPath = targetRoot + L"\\.bundle_verified";
    const std::wstring mainExePath = targetRoot + L"\\TikTokDownloader.exe";
    const std::wstring expectedPayloadHex = bytesToHexLowerW(trailer.payloadSha256, 32);

    // Fast path: check if already extracted and first entry (TikTokDownloader.exe) matches SHA-256
    bool cacheValid = false;
    {
        HANDLE hMarker = CreateFileW(markerPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                     OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hMarker != INVALID_HANDLE_VALUE) {
            char hexBuf[64]{};
            if (readExact(hMarker, hexBuf, 64)) {
                const std::wstring diskHex = utf8ToWide(std::string(hexBuf, 64));
                if (diskHex == expectedPayloadHex && seekFile64(hSelf, trailer.payloadOffset)) {
                    uint32_t count = 0;
                    ttd_bundle::BundleEntryHeader firstHdr{};
                    if (readExact(hSelf, &count, sizeof(count)) && count > 0
                        && readExact(hSelf, &firstHdr, sizeof(firstHdr))) {
                        uint8_t diskMainHash[32]{};
                        uint64_t diskMainSize = 0;
                        if (computeDiskFileSha256(mainExePath, diskMainHash, &diskMainSize)
                            && diskMainSize == firstHdr.uncompressedSize
                            && std::memcmp(diskMainHash, firstHdr.fileSha256, 32) == 0) {
                            cacheValid = true;
                        }
                    }
                }
            }
            CloseHandle(hMarker);
        }
    }

    if (!cacheValid) {
        // Verify full payload SHA-256 before extracting anything
        if (!seekFile64(hSelf, trailer.payloadOffset)) {
            CloseHandle(hSelf);
            if (argv) LocalFree(argv);
            return 6;
        }

        Sha256Hasher payloadHasher;
        std::vector<uint8_t> chunkBuf(256 * 1024);
        uint64_t remaining = trailer.payloadSize;
        while (remaining > 0) {
            const DWORD ask = static_cast<DWORD>(remaining > chunkBuf.size() ? chunkBuf.size() : remaining);
            if (!readExact(hSelf, chunkBuf.data(), ask) || !payloadHasher.update(chunkBuf.data(), ask)) {
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Lỗi đọc gói dữ liệu khi kiểm tra toàn vẹn SHA-256.");
                if (argv) LocalFree(argv);
                return 7;
            }
            remaining -= ask;
        }

        uint8_t computedPayloadSha[32]{};
        if (!payloadHasher.finalize(computedPayloadSha)
            || std::memcmp(computedPayloadSha, trailer.payloadSha256, 32) != 0) {
            CloseHandle(hSelf);
            showFatalError(selfVerifyOnly,
                           L"Xác minh chữ ký băm SHA-256 thất bại! Gói thực thi có dấu hiệu bị hỏng hoặc sửa đổi.");
            if (argv) LocalFree(argv);
            return 8;
        }

        // Remove stale marker before updating
        DeleteFileW(markerPath.c_str());

        if (!seekFile64(hSelf, trailer.payloadOffset)) {
            CloseHandle(hSelf);
            if (argv) LocalFree(argv);
            return 9;
        }

        uint32_t entryCount = 0;
        if (!readExact(hSelf, &entryCount, sizeof(entryCount))
            || entryCount == 0 || entryCount > ttd_bundle::kMaxBundleEntries) {
            CloseHandle(hSelf);
            showFatalError(selfVerifyOnly, L"Số lượng tệp trong gói không hợp lệ.");
            if (argv) LocalFree(argv);
            return 10;
        }

        const DWORD pid = GetCurrentProcessId();

        for (uint32_t idx = 0; idx < entryCount; ++idx) {
            ttd_bundle::BundleEntryHeader hdr{};
            if (!readExact(hSelf, &hdr, sizeof(hdr))
                || hdr.relPathBytes == 0 || hdr.relPathBytes > ttd_bundle::kMaxRelPathBytes) {
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Header tệp bên trong gói bị hỏng.");
                if (argv) LocalFree(argv);
                return 11;
            }

            std::string relUtf8(hdr.relPathBytes, '\0');
            if (!readExact(hSelf, relUtf8.data(), hdr.relPathBytes)) {
                CloseHandle(hSelf);
                if (argv) LocalFree(argv);
                return 12;
            }

            std::wstring relWide = utf8ToWide(relUtf8);
            for (wchar_t &ch : relWide) {
                if (ch == L'/') ch = L'\\';
            }
            if (!isSafeRelativePath(relWide)) {
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Phát hiện đường dẫn tệp không an toàn trong gói.");
                if (argv) LocalFree(argv);
                return 13;
            }

            std::vector<uint8_t> compBuf(static_cast<size_t>(hdr.compressedSize));
            if (hdr.compressedSize > 0
                && !readExact(hSelf, compBuf.data(), static_cast<DWORD>(hdr.compressedSize))) {
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Lỗi đọc dữ liệu nén của thành phần runtime.");
                if (argv) LocalFree(argv);
                return 14;
            }

            const std::wstring destPath = targetRoot + L"\\" + relWide;
            // Skip if file on disk already matches exact SHA-256 and size
            uint8_t existingHash[32]{};
            uint64_t existingSize = 0;
            if (computeDiskFileSha256(destPath, existingHash, &existingSize)
                && existingSize == hdr.uncompressedSize
                && std::memcmp(existingHash, hdr.fileSha256, 32) == 0) {
                continue;
            }

            std::vector<uint8_t> rawBuf(static_cast<size_t>(hdr.uncompressedSize));
            if (hdr.uncompressedSize > 0) {
                uLongf destLen = static_cast<uLongf>(hdr.uncompressedSize);
                const int zrc = ::uncompress(
                    rawBuf.data(), &destLen, compBuf.data(), static_cast<uLong>(hdr.compressedSize));
                if (zrc != Z_OK || destLen != hdr.uncompressedSize) {
                    CloseHandle(hSelf);
                    showFatalError(selfVerifyOnly, L"Giải nén thành phần runtime thất bại.");
                    if (argv) LocalFree(argv);
                    return 15;
                }
            }

            Sha256Hasher fileHasher;
            uint8_t rawSha[32]{};
            if (!fileHasher.update(rawBuf.data(), rawBuf.size())
                || !fileHasher.finalize(rawSha)
                || std::memcmp(rawSha, hdr.fileSha256, 32) != 0) {
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Xác minh SHA-256 từng tệp thất bại khi giải nén.");
                if (argv) LocalFree(argv);
                return 16;
            }

            ensureParentDirsExist(destPath);
            const std::wstring tmpPath = destPath + L".tmp." + std::to_wstring(pid);
            const std::wstring bakPath = destPath + L".bak." + std::to_wstring(pid);
            DeleteFileW(tmpPath.c_str());
            DeleteFileW(bakPath.c_str());

            HANDLE hOut = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hOut == INVALID_HANDLE_VALUE || !writeExact(hOut, rawBuf.data(), rawBuf.size())) {
                if (hOut != INVALID_HANDLE_VALUE) CloseHandle(hOut);
                DeleteFileW(tmpPath.c_str());
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Không thể ghi tệp tạm vào %LOCALAPPDATA% (kiểm tra quyền / dung lượng).");
                if (argv) LocalFree(argv);
                return 17;
            }
            FlushFileBuffers(hOut);
            CloseHandle(hOut);

            const bool hadDest = (GetFileAttributesW(destPath.c_str()) != INVALID_FILE_ATTRIBUTES);
            if (hadDest && !MoveFileExW(destPath.c_str(), bakPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                DeleteFileW(tmpPath.c_str());
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Không thể cập nhật tệp đang chạy; hãy đóng các phiên bản ứng dụng đang mở.");
                if (argv) LocalFree(argv);
                return 18;
            }

            if (!MoveFileExW(tmpPath.c_str(), destPath.c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                if (hadDest) {
                    MoveFileExW(bakPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING);
                }
                DeleteFileW(tmpPath.c_str());
                CloseHandle(hSelf);
                showFatalError(selfVerifyOnly, L"Lỗi đổi tên nguyên tử tệp giải nén; đã khôi phục bản trước.");
                if (argv) LocalFree(argv);
                return 19;
            }

            if (hadDest) {
                DeleteFileW(bakPath.c_str());
            }
        }

        // Write verified marker
        std::string markerAscii;
        markerAscii.reserve(64);
        for (wchar_t wc : expectedPayloadHex) {
            markerAscii.push_back(static_cast<char>(wc));
        }
        HANDLE hMarker = CreateFileW(markerPath.c_str(), GENERIC_WRITE, 0, nullptr,
                                     CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hMarker != INVALID_HANDLE_VALUE) {
            writeExact(hMarker, markerAscii.data(), markerAscii.size());
            CloseHandle(hMarker);
        }
    }

    CloseHandle(hSelf);

    if (GetFileAttributesW(mainExePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        showFatalError(selfVerifyOnly, L"Không tìm thấy TikTokDownloader.exe sau khi giải nén.");
        if (argv) LocalFree(argv);
        return 20;
    }

    if (selfVerifyOnly) {
        if (argv) LocalFree(argv);
        return 0;
    }

    // Forward user CLI arguments to extracted TikTokDownloader.exe
    std::wstring cmdLine = L"\"" + mainExePath + L"\"";
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            cmdLine += L" \"";
            cmdLine += argv[i];
            cmdLine += L"\"";
        }
        LocalFree(argv);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    if (!CreateProcessW(mainExePath.c_str(), mutableCmd.data(), nullptr, nullptr, FALSE,
                        0, nullptr, targetRoot.c_str(), &si, &pi)) {
        showFatalError(false, L"Không thể khởi chạy TikTokDownloader.exe từ thư mục giải nén.");
        return 21;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
