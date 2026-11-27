#include "infrastructure/EmbeddedRuntimeExtractor.h"
#include "infrastructure/FileSystem.h"
#include "infrastructure/RuntimeLocator.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

EmbeddedRuntimeExtractor::EmbeddedRuntimeExtractor(const QString &targetRuntimeDir)
    : m_targetRuntimeDir(targetRuntimeDir.trimmed().isEmpty()
                             ? RuntimeLocator::runtimeCacheDir()
                             : targetRuntimeDir.trimmed())
{
}

void EmbeddedRuntimeExtractor::setTargetRuntimeDir(const QString &dirPath)
{
    m_targetRuntimeDir = dirPath.trimmed();
}

QString EmbeddedRuntimeExtractor::targetRuntimeDir() const
{
    return m_targetRuntimeDir;
}

QString EmbeddedRuntimeExtractor::computeFileSha256Hex(const QString &filePath, bool *readOk)
{
    if (readOk) {
        *readOk = false;
    }

    QFile file(filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return QString();
    }

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    if (!hasher.addData(&file)) {
        return QString();
    }

    if (readOk) {
        *readOk = true;
    }
    return QString::fromLatin1(hasher.result().toHex()).toLower();
}

QString EmbeddedRuntimeExtractor::readEmbeddedLicenseNotices(const QString &resourcePath)
{
    QFile resFile(resourcePath);
    if (resFile.exists() && resFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString::fromUtf8(resFile.readAll());
    }

    // Fallback: look next to executable or in macOS Resources / working tree
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList fallbackCandidates = {
        QDir(appDir).filePath(QStringLiteral("THIRD_PARTY_NOTICES.txt")),
        QDir::cleanPath(QDir(appDir).filePath(QStringLiteral("../Resources/THIRD_PARTY_NOTICES.txt"))),
        QDir::cleanPath(QDir(appDir).filePath(QStringLiteral("../share/doc/tiktokdownloader/THIRD_PARTY_NOTICES.txt")))
    };
    for (const QString &candidate : fallbackCandidates) {
        QFile diskFile(candidate);
        if (diskFile.exists() && diskFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return QString::fromUtf8(diskFile.readAll());
        }
    }

    return QString();
}

bool EmbeddedRuntimeExtractor::parseManifestJson(const QByteArray &jsonBytes,
                                                 QList<EmbeddedHelperEntry> *entriesOut,
                                                 QString *errorOut)
{
    if (entriesOut) {
        entriesOut->clear();
    }

    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QString("Manifest runtime không hợp lệ: %1").arg(parseErr.errorString());
        }
        return false;
    }

    const QJsonObject root = doc.object();
    const QJsonValue helpersVal = root.value(QStringLiteral("helpers"));
    if (!helpersVal.isArray()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Manifest runtime thiếu mảng 'helpers'.");
        }
        return false;
    }

    const QJsonArray arr = helpersVal.toArray();
    for (const QJsonValue &val : arr) {
        if (!val.isObject()) {
            if (errorOut) {
                *errorOut = QStringLiteral("Phần tử helper trong manifest không phải object.");
            }
            return false;
        }
        const QJsonObject itemObj = val.toObject();
        EmbeddedHelperEntry entry;
        entry.fileName = FileSystem::sanitizeWindowsSegment(
            itemObj.value(QStringLiteral("fileName")).toString());
        entry.resourcePath = itemObj.value(QStringLiteral("resourcePath")).toString().trimmed();
        entry.expectedSha256Hex = itemObj.value(QStringLiteral("sha256")).toString().trimmed().toLower();
        entry.expectedSize = static_cast<qint64>(itemObj.value(QStringLiteral("size")).toDouble(-1));

        if (entry.fileName.isEmpty() || entry.resourcePath.isEmpty()
            || entry.expectedSha256Hex.size() != 64) {
            if (errorOut) {
                *errorOut = QStringLiteral("Thông tin fileName / resourcePath / sha256 trong manifest không hợp lệ.");
            }
            return false;
        }

        if (entriesOut) {
            entriesOut->append(entry);
        }
    }

    return true;
}

RuntimeExtractionReport EmbeddedRuntimeExtractor::ensureExtracted(const QString &manifestResourcePath) const
{
    RuntimeExtractionReport report;
    report.targetRuntimeDir = m_targetRuntimeDir;

    QFile manifestFile(manifestResourcePath);
    if (!manifestFile.exists()) {
        // Normal development build without embedded manifest
        report.ok = true;
        report.hasEmbeddedHelpers = false;
        return report;
    }

    if (!manifestFile.open(QIODevice::ReadOnly)) {
        report.ok = false;
        report.errorSummary = QStringLiteral("Không thể đọc manifest tài nguyên nhúng.");
        return report;
    }

    QList<EmbeddedHelperEntry> entries;
    QString parseError;
    if (!parseManifestJson(manifestFile.readAll(), &entries, &parseError)) {
        report.ok = false;
        report.errorSummary = parseError;
        return report;
    }

    if (entries.isEmpty()) {
        report.ok = true;
        report.hasEmbeddedHelpers = false;
        return report;
    }

    return extractEntries(entries);
}

RuntimeExtractionReport EmbeddedRuntimeExtractor::extractEntries(
    const QList<EmbeddedHelperEntry> &entries) const
{
    RuntimeExtractionReport report;
    report.targetRuntimeDir = m_targetRuntimeDir;
    report.hasEmbeddedHelpers = !entries.isEmpty();

    if (entries.isEmpty()) {
        return report;
    }

    QString dirErr;
    if (!FileSystem::ensureDirectoryExists(m_targetRuntimeDir, &dirErr)) {
        report.ok = false;
        report.errorSummary = dirErr;
        return report;
    }

    QStringList errors;
    for (const EmbeddedHelperEntry &entry : entries) {
        const HelperExtractionItemResult itemRes = extractSingleEntry(entry, m_targetRuntimeDir);
        report.items.append(itemRes);
        if (!itemRes.ok) {
            report.ok = false;
            errors.append(QString("%1: %2").arg(entry.fileName, itemRes.errorMessage));
        }
    }

    report.errorSummary = errors.join(QStringLiteral("; "));
    return report;
}

HelperExtractionItemResult EmbeddedRuntimeExtractor::extractSingleEntry(
    const EmbeddedHelperEntry &entry,
    const QString &targetDir)
{
    HelperExtractionItemResult res;
    res.fileName = entry.fileName;

    const QString safeName = FileSystem::sanitizeWindowsSegment(entry.fileName);
    if (safeName.isEmpty() || entry.expectedSha256Hex.size() != 64) {
        res.errorMessage = QStringLiteral("Metadata giải nén không hợp lệ.");
        return res;
    }

    const QString absRoot = QFileInfo(targetDir).absoluteFilePath();
    const QString destPath = QDir(absRoot).filePath(safeName);
    if (!FileSystem::isPathInsideRoot(absRoot, destPath)) {
        res.errorMessage = QStringLiteral("Đường dẫn giải nén vượt ra ngoài thư mục runtime.");
        return res;
    }
    res.extractedFilePath = destPath;

    // 1. Check existing extracted file on disk first
    bool existingExisted = QFileInfo::exists(destPath);
    bool existingWasCorrupt = false;
    if (existingExisted) {
        bool readOk = false;
        const QString currentHash = computeFileSha256Hex(destPath, &readOk);
        const qint64 currentSize = QFileInfo(destPath).size();
        if (readOk && currentHash == entry.expectedSha256Hex.toLower()
            && (entry.expectedSize < 0 || currentSize == entry.expectedSize)) {
            res.ok = true;
            res.reusedExisting = true;
            return res;
        }
        existingWasCorrupt = true;
    }

    // 2. Open embedded source stream and write to process-unique temporary file
    QFile srcFile(entry.resourcePath);
    if (!srcFile.exists() || !srcFile.open(QIODevice::ReadOnly)) {
        res.errorMessage = QString("Không mở được tài nguyên nguồn: %1").arg(entry.resourcePath);
        return res;
    }

    const qint64 pid = QCoreApplication::applicationPid();
    const QString tempPath = QDir(absRoot).filePath(
        QString(".%1.tmp.%2").arg(safeName).arg(pid));
    if (QFile::exists(tempPath)) {
        QFile::remove(tempPath);
    }

    QFile outFile(tempPath);
    if (!outFile.open(QIODevice::WriteOnly)) {
        res.errorMessage = QStringLiteral("Không thể tạo file tạm trong thư mục runtime.");
        return res;
    }

    QCryptographicHash streamHash(QCryptographicHash::Sha256);
    qint64 totalWritten = 0;
    constexpr qsizetype kChunkSize = 64 * 1024;
    while (!srcFile.atEnd()) {
        const QByteArray chunk = srcFile.read(kChunkSize);
        if (chunk.isEmpty() && !srcFile.atEnd()) {
            outFile.close();
            QFile::remove(tempPath);
            res.errorMessage = QStringLiteral("Lỗi đọc luồng tài nguyên nhúng.");
            return res;
        }
        if (outFile.write(chunk) != chunk.size()) {
            outFile.close();
            QFile::remove(tempPath);
            res.errorMessage = QStringLiteral("Lỗi ghi file tạm (kiểm tra dung lượng ổ đĩa).");
            return res;
        }
        streamHash.addData(chunk);
        totalWritten += chunk.size();
    }
    outFile.flush();
    outFile.close();

    // 3. Verify written temporary file size & SHA-256 on disk before touching destination
    bool verifyReadOk = false;
    const QString diskTempHash = computeFileSha256Hex(tempPath, &verifyReadOk);
    const QString expectedLower = entry.expectedSha256Hex.toLower();
    if (!verifyReadOk
        || diskTempHash != expectedLower
        || QString::fromLatin1(streamHash.result().toHex()).toLower() != expectedLower
        || (entry.expectedSize >= 0 && totalWritten != entry.expectedSize)) {
        QFile::remove(tempPath);
        res.errorMessage = QStringLiteral(
            "Xác minh SHA-256 thất bại trên helper giải nén; đã từ chối ghi đè và giữ nguyên bản cũ (nếu có).");
        res.rolledBackPrevious = existingExisted;
        return res;
    }

    // 4. Atomic swap with rollback backup (never overwrite a currently running binary)
    const QString rollbackPath = destPath + QStringLiteral(".rollback_bak");
    if (QFile::exists(rollbackPath)) {
        QFile::remove(rollbackPath);
    }

    if (QFile::exists(destPath)) {
        if (!QFile::rename(destPath, rollbackPath)) {
            QFile::remove(tempPath);
            res.errorMessage = QStringLiteral(
                "Không thể cập nhật helper đang chạy hoặc đang bị khóa bởi tiến trình khác.");
            return res;
        }
    }

    if (!QFile::rename(tempPath, destPath)) {
        if (QFile::exists(rollbackPath)) {
            QFile::rename(rollbackPath, destPath);
            res.rolledBackPrevious = true;
        }
        QFile::remove(tempPath);
        res.errorMessage = QStringLiteral(
            "Không thể đổi tên nguyên tử file helper mới; đã rollback về bản trước.");
        return res;
    }

    if (QFile::exists(rollbackPath)) {
        QFile::remove(rollbackPath);
    }

#ifndef _WIN32
    QFile::setPermissions(destPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                              | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                              | QFileDevice::ReadOther | QFileDevice::ExeOther);
#endif

    res.ok = true;
    res.repairedCorruptFile = existingWasCorrupt;
    return res;
}
