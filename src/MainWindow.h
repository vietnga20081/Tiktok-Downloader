#pragma once

#include "core/DownloadTask.h"
#include "core/ScanTypes.h"
#include "infrastructure/LogRotator.h"
#include "services/DownloadQueueService.h"
#include "services/SettingsService.h"

#include <QList>
#include <QMainWindow>
#include <QString>

class QCheckBox;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QVBoxLayout;
class AudioProcessingService;
class ScanService;
class VideoRowWidget;

class MainWindow final : public QMainWindow
{
    Q_OBJECT
public:
    enum class LogLevel {
        Info,
        Warn,
        Error
    };

    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void chooseOutputFolder();
    void openOutputFolder();
    void openLogDirectory();
    void pasteUrl();
    void copyVideoUrl(const QString &url, const QString &videoId);
    void showRowErrorDetails(const QString &title,
                             const QString &url,
                             const QString &userError,
                             const QString &technicalDetail);
    void addDemoRows();
    void clearVideoRows();
    void selectAllRows();
    void deselectAllRows();
    void refreshSummary();
    void updateAudioControlsState();

    void startScanRequest();
    void stopActiveScan();
    void requestStandaloneChannelResolve();
    void onYtDlpVersionChecked(bool ok, const QString &versionOrError, const QString &binaryPath);
    void onFfmpegVersionChecked(bool ok, const QString &versionOrError, const QString &binaryPath);
    void onScanFinished(const ScanResult &result);

    void startDownloadQueue();
    void pauseDownloadQueue();
    void resumeDownloadQueue();
    void confirmAndStopDownloadQueue();
    void onQueueStatusChanged(DownloadQueueService::QueueStatus status, const QString &message);
    void onTaskUpdated(int rowIndex, const DownloadTask &task);
    void onAggregateProgressChanged(const QueueAggregateProgress &summary);

    void showLicenseNoticesDialog();
    void toggleTheme();

private:
    void buildUi();
    QWidget *buildSidebar();
    QWidget *buildContent();
    QWidget *buildVideoList();
    void loadPersistedSettings();
    void saveCurrentSettings();
    void syncInteractiveStates();
    void populateScannedVideos(const ScanResult &result, bool logArchiveFilter = true);
    CookieBrowser currentCookieBrowser() const;
    DownloadOptions collectDownloadOptions() const;
    void appendLog(const QString &message, LogLevel level = LogLevel::Info);
    void applyTheme(bool dark);

    SettingsService m_settingsService;
    LogRotator m_logRotator;
    ScanService *m_scanService{};
    DownloadQueueService *m_downloadQueue{};
    AudioProcessingService *m_ffmpegProbeService{};

    QLineEdit *m_urlEdit{};
    QLineEdit *m_channelIdEdit{};
    QLineEdit *m_outputDirEdit{};
    QPushButton *m_chooseFolderButton{};
    QLabel *m_scanLimitLabel{};
    QSpinBox *m_scanLimit{};
    QComboBox *m_cookieCombo{};
    QCheckBox *m_channelFolderCheck{};
    QCheckBox *m_archiveCheck{};
    QCheckBox *m_noiseCheck{};
    QLabel *m_noiseTypeLabel{};
    QComboBox *m_noiseTypeCombo{};
    QLabel *m_noiseAmplitudeTitle{};
    QSlider *m_noiseLevel{};
    QLabel *m_noiseValue{};
    QLabel *m_audioSummaryLabel{};

    QLabel *m_statusLabel{};
    QLabel *m_summaryLabel{};
    QLabel *m_speedLabel{};
    QLabel *m_etaLabel{};
    QLabel *m_elapsedLabel{};
    QLabel *m_listBadge{};
    QLabel *m_emptyListLabel{};
    QProgressBar *m_overallProgress{};
    QPlainTextEdit *m_logView{};
    QVBoxLayout *m_videoListLayout{};

    QPushButton *m_themeButton{};
    QPushButton *m_pasteButton{};
    QPushButton *m_scanButton{};
    QPushButton *m_stopScanButton{};
    QPushButton *m_resolveChannelButton{};
    QPushButton *m_selectAllButton{};
    QPushButton *m_deselectAllButton{};
    QPushButton *m_clearListButton{};
    QPushButton *m_downloadButton{};
    QPushButton *m_pauseButton{};
    QPushButton *m_resumeButton{};
    QPushButton *m_stopButton{};

    QList<VideoRowWidget *> m_rows;
    ScanResult m_lastScanResult;
    bool m_hasLastScanResult{false};
    int m_hiddenArchivedCount{0};
    QString m_customYtDlpPath;
    QString m_customFfmpegPath;
    bool m_darkMode{false};
    bool m_showingDemoData{true};
    bool m_loadingSettings{false};
    bool m_manualResolveRequested{false};
};
