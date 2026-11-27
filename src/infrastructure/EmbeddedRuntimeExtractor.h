#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QtGlobal>

struct EmbeddedHelperEntry {
    QString fileName;
    QString resourcePath;
    QString expectedSha256Hex;
    qint64 expectedSize{-1};
};

struct HelperExtractionItemResult {
    QString fileName;
    QString extractedFilePath;
    bool ok{false};
    bool reusedExisting{false};
    bool repairedCorruptFile{false};
    bool rolledBackPrevious{false};
    QString errorMessage;
};

struct RuntimeExtractionReport {
    bool ok{true};
    bool hasEmbeddedHelpers{false};
    QString targetRuntimeDir;
    QList<HelperExtractionItemResult> items;
    QString errorSummary;
};

class EmbeddedRuntimeExtractor final
{
public:
    explicit EmbeddedRuntimeExtractor(const QString &targetRuntimeDir = QString());

    void setTargetRuntimeDir(const QString &dirPath);
    QString targetRuntimeDir() const;

    RuntimeExtractionReport ensureExtracted(
        const QString &manifestResourcePath = QStringLiteral(":/runtime/runtime_manifest.json")) const;

    RuntimeExtractionReport extractEntries(const QList<EmbeddedHelperEntry> &entries) const;

    static HelperExtractionItemResult extractSingleEntry(const EmbeddedHelperEntry &entry,
                                                         const QString &targetDir);

    static bool parseManifestJson(const QByteArray &jsonBytes,
                                  QList<EmbeddedHelperEntry> *entriesOut,
                                  QString *errorOut = nullptr);

    static QString computeFileSha256Hex(const QString &filePath, bool *readOk = nullptr);
    static QString readEmbeddedLicenseNotices(
        const QString &resourcePath = QStringLiteral(":/docs/THIRD_PARTY_NOTICES.txt"));

private:
    QString m_targetRuntimeDir;
};
