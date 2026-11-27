#include "MainWindow.h"
#include "infrastructure/ArchiveRepository.h"
#include "infrastructure/EmbeddedRuntimeExtractor.h"
#include "services/AudioProcessingService.h"
#include "services/ScanService.h"
#include "widgets/VideoRowWidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPalette>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

namespace {

struct ThemeTokens {
    QString bgWindow;
    QString bgSurface;
    QString bgSubtle;
    QString bgRowHover;
    QString bgInput;
    QString bgLog;
    QString border;
    QString borderInput;
    QString textPrimary;
    QString textSecondary;
    QString textMuted;

    QString primary;
    QString primaryHover;
    QString primaryPressed;

    QString accent;
    QString accentHover;
    QString accentDisabledBg;
    QString accentDisabledText;

    QString dangerText;
    QString dangerBg;
    QString dangerBorder;
    QString dangerHoverBg;

    QString btnBg;
    QString btnHover;
    QString btnBorder;
    QString btnDisabledBg;
    QString btnDisabledText;

    QString progressTrack;
    QString scrollThumb;
    QString scrollThumbHover;

    QString tagBg;
    QString tagText;
    QString tagBorder;

    QString demoBg;
    QString demoText;
    QString demoBorder;

    QString activeBg;
    QString activeText;
    QString activeBorder;

    QString warnBg;
    QString warnText;
    QString warnBorder;

    QString audioBg;
    QString audioText;
    QString audioBorder;

    QString okBg;
    QString okText;
    QString okBorder;

    QString errBg;
    QString errText;
    QString errBorder;
};

ThemeTokens makeTokens(bool dark)
{
    if (dark) {
        return {
            "#0B1120", "#111827", "#162032", "#1D2A40", "#0F172A", "#090E1A",
            "#1E293B", "#334155", "#F1F5F9", "#CBD5E1", "#94A3B8",
            "#3B82F6", "#2563EB", "#1D4ED8",
            "#0D9488", "#0F766E", "#162336", "#475569",
            "#FCA5A5", "#2C1216", "#7F1D1D", "#3F161C",
            "#1E293B", "#293548", "#334155", "#141C2B", "#475569",
            "#1E293B", "#334155", "#475569",
            "#172554", "#93C5FD", "#1E3A8A",
            "#1E293B", "#CBD5E1", "#334155",
            "#172554", "#93C5FD", "#1E40AF",
            "#451A03", "#FCD34D", "#92400E",
            "#2E1065", "#C4B5FD", "#5B21B6",
            "#064E3B", "#6EE7B7", "#065F46",
            "#450A0A", "#FCA5A5", "#991B1B"
        };
    }

    return {
        "#F1F5F9", "#FFFFFF", "#F8FAFC", "#F1F6FD", "#FFFFFF", "#F8FAFC",
        "#E2E8F0", "#CBD5E1", "#0F172A", "#334155", "#64748B",
        "#2563EB", "#1D4ED8", "#1E40AF",
        "#0D9488", "#0F766E", "#E2E8F0", "#94A3B8",
        "#B91C1C", "#FEF2F2", "#FECACA", "#FEE2E2",
        "#F1F5F9", "#E2E8F0", "#CBD5E1", "#F8FAFC", "#94A3B8",
        "#E2E8F0", "#CBD5E1", "#94A3B8",
        "#EFF6FF", "#1D4ED8", "#BFDBFE",
        "#F1F5F9", "#475569", "#CBD5E1",
        "#EFF6FF", "#1D4ED8", "#BFDBFE",
        "#FFFBEB", "#B45309", "#FDE68A",
        "#F5F3FF", "#6D28D9", "#DDD6FE",
        "#ECFDF5", "#047857", "#A7F3D0",
        "#FEF2F2", "#B91C1C", "#FECACA"
    };
}

QPalette makeAppPalette(const ThemeTokens &t, bool dark)
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(t.bgWindow));
    pal.setColor(QPalette::WindowText, QColor(t.textPrimary));
    pal.setColor(QPalette::Base, QColor(t.bgInput));
    pal.setColor(QPalette::AlternateBase, QColor(t.bgSubtle));
    pal.setColor(QPalette::ToolTipBase, QColor(dark ? "#1E293B" : "#0F172A"));
    pal.setColor(QPalette::ToolTipText, QColor("#F8FAFC"));
    pal.setColor(QPalette::Text, QColor(t.textPrimary));
    pal.setColor(QPalette::Button, QColor(t.btnBg));
    pal.setColor(QPalette::ButtonText, QColor(t.textPrimary));
    pal.setColor(QPalette::BrightText, QColor("#FFFFFF"));
    pal.setColor(QPalette::Highlight, QColor(t.primary));
    pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    pal.setColor(QPalette::PlaceholderText, QColor(t.textMuted));

    pal.setColor(QPalette::Disabled, QPalette::Text, QColor(t.btnDisabledText));
    pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(t.btnDisabledText));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(t.btnDisabledText));
    pal.setColor(QPalette::Disabled, QPalette::Base, QColor(t.btnDisabledBg));
    pal.setColor(QPalette::Disabled, QPalette::Button, QColor(t.btnDisabledBg));
    return pal;
}

QString buildStyleSheet(const ThemeTokens &t)
{
    return QString(R"(
        QMainWindow {
            background-color: %1;
            color: %9;
        }
        QWidget#centralHost, QWidget#contentHost, QWidget#scrollContentHost {
            background-color: transparent;
        }
        QFrame#sidebar {
            background-color: %2;
            border: 1px solid %7;
            border-radius: 14px;
        }
        QFrame#sidebarHeader {
            background-color: transparent;
            border-bottom: 1px solid %7;
        }
        QFrame#sidebarFooter {
            background-color: %3;
            border-top: 1px solid %7;
            border-bottom-left-radius: 13px;
            border-bottom-right-radius: 13px;
        }
        QFrame#sectionDivider {
            background-color: %7;
            max-height: 1px;
            min-height: 1px;
            border: none;
        }
        QFrame#surfaceCard {
            background-color: %2;
            border: 1px solid %7;
            border-radius: 12px;
        }
        QLabel {
            background-color: transparent;
            color: %9;
        }
        QLabel#brandTitle {
            font-size: 18px;
            font-weight: 700;
            color: %9;
        }
        QLabel#pageTitle {
            font-size: 20px;
            font-weight: 700;
            color: %9;
        }
        QLabel#fieldLabel {
            font-size: 12px;
            font-weight: 600;
            color: %10;
        }
        QLabel#mutedLabel, QLabel#emptyListLabel {
            font-size: 12px;
            color: %11;
        }
        QLabel#emptyListLabel {
            padding: 28px 16px;
        }
        QLabel#sectionLabel {
            font-size: 11px;
            font-weight: 700;
            color: %11;
        }
        QLabel#statusText {
            font-size: 13px;
            font-weight: 700;
            color: %47;
        }
        QLabel#summaryCountLabel {
            font-size: 12px;
            font-weight: 600;
            color: %10;
        }
        QLabel#metricLabel, QLabel#percentLabel {
            font-family: "Cascadia Mono", "Consolas", monospace;
            font-size: 12px;
            color: %10;
        }
        QLabel#valuePill {
            font-family: "Cascadia Mono", "Consolas", monospace;
            font-size: 11px;
            font-weight: 600;
            color: %32;
            background-color: %31;
            border: 1px solid %33;
            border-radius: 6px;
            padding: 2px 7px;
        }
        QLabel#versionTag {
            font-size: 11px;
            font-weight: 700;
            color: %32;
            background-color: %31;
            border: 1px solid %33;
            border-radius: 8px;
            padding: 5px 10px;
        }
        QLabel#demoTag {
            font-size: 11px;
            font-weight: 600;
            color: %41;
            background-color: %40;
            border: 1px solid %42;
            border-radius: 6px;
            padding: 2px 8px;
        }
        QLineEdit, QSpinBox, QComboBox {
            background-color: %5;
            color: %9;
            border: 1px solid %8;
            border-radius: 8px;
            padding: 6px 10px;
            min-height: 20px;
            selection-background-color: %12;
            selection-color: #FFFFFF;
        }
        QLineEdit:focus, QSpinBox:focus, QComboBox:focus {
            border: 1px solid %12;
        }
        QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled {
            background-color: %26;
            color: %27;
            border-color: %7;
        }
        QComboBox QAbstractItemView {
            background-color: %2;
            color: %9;
            border: 1px solid %8;
            selection-background-color: %12;
            selection-color: #FFFFFF;
            padding: 4px;
        }
        QCheckBox {
            color: %10;
            spacing: 8px;
            font-size: 12px;
        }
        QCheckBox:disabled {
            color: %27;
        }
        QSlider::groove:horizontal {
            background-color: %28;
            height: 6px;
            border-radius: 3px;
        }
        QSlider::sub-page:horizontal {
            background-color: %12;
            border-radius: 3px;
        }
        QSlider::sub-page:horizontal:disabled {
            background-color: %27;
            border-radius: 3px;
        }
        QSlider::handle:horizontal {
            background-color: #FFFFFF;
            border: 2px solid %12;
            width: 14px;
            height: 14px;
            margin: -5px 0;
            border-radius: 8px;
        }
        QSlider::handle:horizontal:disabled {
            background-color: %26;
            border: 2px solid %27;
        }
        QPushButton {
            background-color: %23;
            color: %9;
            border: 1px solid %25;
            border-radius: 8px;
            padding: 7px 13px;
            font-weight: 600;
        }
        QPushButton:hover {
            background-color: %24;
        }
        QPushButton:disabled {
            background-color: %26;
            color: %27;
            border-color: %7;
        }
        QPushButton#primaryButton {
            background-color: %12;
            color: #FFFFFF;
            border: 1px solid %12;
            padding: 7px 16px;
            font-weight: 700;
        }
        QPushButton#primaryButton:hover {
            background-color: %13;
            border-color: %13;
        }
        QPushButton#primaryButton:pressed {
            background-color: %14;
        }
        QPushButton#primaryButton:disabled {
            background-color: %26;
            color: %27;
            border-color: %7;
        }
        QPushButton#accentButton {
            background-color: %15;
            color: #FFFFFF;
            border: 1px solid %15;
            padding: 7px 15px;
            font-weight: 700;
        }
        QPushButton#accentButton:hover {
            background-color: %16;
            border-color: %16;
        }
        QPushButton#accentButton:disabled {
            background-color: %17;
            color: %18;
            border-color: %7;
        }
        QPushButton#dangerButton {
            background-color: %20;
            color: %19;
            border: 1px solid %21;
        }
        QPushButton#dangerButton:hover {
            background-color: %22;
        }
        QPushButton#dangerButton:disabled {
            background-color: %26;
            color: %27;
            border-color: %7;
        }
        QPushButton#smallButton, QPushButton#rowActionButton,
        QWidget#videoRow QPushButton#dangerButton {
            padding: 4px 10px;
            font-size: 11px;
            border-radius: 6px;
        }
        QProgressBar {
            background-color: %28;
            border: none;
            border-radius: 4px;
        }
        QProgressBar::chunk {
            background-color: %12;
            border-radius: 4px;
        }
        QProgressBar[rowState="completed"]::chunk {
            background-color: %47;
        }
        QProgressBar[rowState="paused"]::chunk {
            background-color: %41;
        }
        QProgressBar[rowState="audio"]::chunk {
            background-color: %44;
        }
        QProgressBar[rowState="failed"]::chunk,
        QProgressBar[rowState="stopped"]::chunk {
            background-color: %50;
        }
        QWidget#videoRow {
            background-color: %3;
            border: 1px solid %7;
            border-radius: 10px;
        }
        QWidget#videoRow:hover {
            background-color: %4;
            border-color: %8;
        }
        QLabel#videoTitle {
            font-size: 13px;
            font-weight: 600;
            color: %9;
        }
        QLabel#videoMeta {
            font-size: 11px;
            color: %11;
        }
        QLabel#statusBadge {
            font-size: 11px;
            font-weight: 600;
            border-radius: 6px;
            padding: 2px 9px;
            background-color: %34;
            color: %35;
            border: 1px solid %36;
        }
        QLabel#statusBadge[rowState="preparing"],
        QLabel#statusBadge[rowState="downloading"] {
            background-color: %37;
            color: %38;
            border: 1px solid %39;
        }
        QLabel#statusBadge[rowState="paused"] {
            background-color: %40;
            color: %41;
            border: 1px solid %42;
        }
        QLabel#statusBadge[rowState="audio"] {
            background-color: %43;
            color: %44;
            border: 1px solid %45;
        }
        QLabel#statusBadge[rowState="completed"] {
            background-color: %46;
            color: %47;
            border: 1px solid %48;
        }
        QLabel#statusBadge[rowState="failed"],
        QLabel#statusBadge[rowState="stopped"] {
            background-color: %49;
            color: %50;
            border: 1px solid %51;
        }
        QPlainTextEdit {
            background-color: %6;
            color: %10;
            border: 1px solid %7;
            border-radius: 8px;
            padding: 6px;
            font-family: "Cascadia Mono", "Consolas", monospace;
            font-size: 11px;
        }
        QScrollArea {
            background-color: transparent;
            border: none;
        }
        QScrollBar:vertical {
            background: transparent;
            width: 8px;
            margin: 2px 0;
        }
        QScrollBar::handle:vertical {
            background: %29;
            min-height: 28px;
            border-radius: 4px;
        }
        QScrollBar::handle:vertical:hover {
            background: %30;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            background: none;
            height: 0px;
        }
        QSplitter::handle:vertical {
            background-color: transparent;
            height: 8px;
        }
    )")
        .arg(t.bgWindow, t.bgSurface, t.bgSubtle, t.bgRowHover, t.bgInput, t.bgLog,
             t.border, t.borderInput, t.textPrimary)
        .arg(t.textSecondary, t.textMuted, t.primary, t.primaryHover, t.primaryPressed,
             t.accent, t.accentHover, t.accentDisabledBg, t.accentDisabledText)
        .arg(t.dangerText, t.dangerBg, t.dangerBorder, t.dangerHoverBg,
             t.btnBg, t.btnHover, t.btnBorder, t.btnDisabledBg, t.btnDisabledText)
        .arg(t.progressTrack, t.scrollThumb, t.scrollThumbHover,
             t.tagBg, t.tagText, t.tagBorder,
             t.demoBg, t.demoText, t.demoBorder)
        .arg(t.activeBg, t.activeText, t.activeBorder,
             t.warnBg, t.warnText, t.warnBorder,
             t.audioBg, t.audioText, t.audioBorder)
        .arg(t.okBg, t.okText, t.okBorder,
             t.errBg, t.errText, t.errBorder);
}

QFrame *makeDivider(QWidget *parent)
{
    auto *line = new QFrame(parent);
    line->setObjectName("sectionDivider");
    line->setFrameShape(QFrame::HLine);
    return line;
}

VideoRowWidget::State mapDownloadStateToRowState(DownloadState state)
{
    switch (state) {
    case DownloadState::Queued:
        return VideoRowWidget::State::Queued;
    case DownloadState::Preparing:
        return VideoRowWidget::State::Preparing;
    case DownloadState::Downloading:
        return VideoRowWidget::State::Downloading;
    case DownloadState::Paused:
        return VideoRowWidget::State::Paused;
    case DownloadState::ProcessingAudio:
        return VideoRowWidget::State::ProcessingAudio;
    case DownloadState::Completed:
        return VideoRowWidget::State::Completed;
    case DownloadState::Failed:
        return VideoRowWidget::State::Failed;
    case DownloadState::Stopping:
    case DownloadState::Stopped:
        return VideoRowWidget::State::Stopped;
    }
    return VideoRowWidget::State::Queued;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("TikTok Downloader");
    resize(1180, 760);
    setMinimumSize(900, 600);

    m_scanService = new ScanService(nullptr, this);
    m_downloadQueue = new DownloadQueueService(nullptr, this);
    m_ffmpegProbeService = new AudioProcessingService(nullptr, this);

    // ScanService signals
    connect(m_scanService, &ScanService::progressMessage, this, [this](const QString &msg) {
        m_statusLabel->setText(msg);
        appendLog(msg);
    });
    connect(m_scanService, &ScanService::ytDlpVersionChecked,
            this, &MainWindow::onYtDlpVersionChecked);
    connect(m_ffmpegProbeService, &AudioProcessingService::ffmpegVersionChecked,
            this, &MainWindow::onFfmpegVersionChecked);
    connect(m_scanService, &ScanService::channelIdResolved, this, [this](const QString &channelId) {
        if (m_manualResolveRequested) {
            m_channelIdEdit->setText(channelId);
            m_manualResolveRequested = false;
            saveCurrentSettings();
        }
        appendLog(QString("Đã phân giải Channel ID: %1").arg(channelId));
        if (!m_scanService->isBusy()) {
            syncInteractiveStates();
            m_statusLabel->setText("Đã lấy Channel ID thành công");
        }
    });
    connect(m_scanService, &ScanService::channelResolveFailed, this, [this](const QString &errorMsg) {
        m_manualResolveRequested = false;
        syncInteractiveStates();
        m_statusLabel->setText("Không phân giải được Channel ID");
        appendLog(errorMsg, LogLevel::Warn);
        QMessageBox::warning(this, "Không thể phân giải Channel ID", errorMsg);
    });
    connect(m_scanService, &ScanService::scanFinished,
            this, &MainWindow::onScanFinished);

    // DownloadQueueService signals
    connect(m_downloadQueue, &DownloadQueueService::queueStatusChanged,
            this, &MainWindow::onQueueStatusChanged);
    connect(m_downloadQueue, &DownloadQueueService::taskUpdated,
            this, &MainWindow::onTaskUpdated);
    connect(m_downloadQueue, &DownloadQueueService::aggregateProgressChanged,
            this, &MainWindow::onAggregateProgressChanged);
    connect(m_downloadQueue, &DownloadQueueService::logMessage,
            this, [this](const QString &msg, bool isWarn, bool isErr) {
                const LogLevel lvl = isErr ? LogLevel::Error : (isWarn ? LogLevel::Warn : LogLevel::Info);
                appendLog(msg, lvl);
            });

    buildUi();
    loadPersistedSettings();
    updateAudioControlsState();

    m_showingDemoData = false;
    m_emptyListLabel->setVisible(true);
    m_listBadge->setVisible(false);
    refreshSummary();

    appendLog("Ứng dụng đã sẵn sàng.");

    QTimer::singleShot(0, this, [this] {
        const RuntimeExtractionReport extReport = EmbeddedRuntimeExtractor().ensureExtracted();
        if (!extReport.ok) {
            appendLog("Cảnh báo giải nén runtime nhúng: " + extReport.errorSummary, LogLevel::Error);
        } else if (extReport.hasEmbeddedHelpers) {
            for (const auto &item : extReport.items) {
                if (item.repairedCorruptFile) {
                    appendLog(QString("Đã khôi phục lại helper bị sai lệch SHA-256: %1").arg(item.fileName),
                              LogLevel::Warn);
                } else if (!item.reusedExisting) {
                    appendLog(QString("Đã giải nén và xác minh SHA-256 cho %1.").arg(item.fileName));
                }
            }
        }

        m_scanService->checkYtDlpVersion();
        m_ffmpegProbeService->checkFfmpegVersion();
    });
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    const bool scanBusy = m_scanService && m_scanService->isBusy();
    const bool queueActive = m_downloadQueue && m_downloadQueue->isActive();

    if (scanBusy || queueActive) {
        const auto answer = QMessageBox::question(
            this,
            "Tác vụ đang hoạt động",
            queueActive
                ? "Hàng đợi tải video đang hoạt động.\n"
                  "Bạn có muốn dừng an toàn (giữ nguyên các file .part / video gốc) và đóng ứng dụng không?"
                : "Ứng dụng đang thực hiện quét dữ liệu TikTok.\n"
                  "Bạn có muốn dừng quét và đóng ứng dụng không?",
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        if (scanBusy) {
            m_scanService->cancel();
        }
        if (queueActive) {
            m_downloadQueue->stop();
        }
    }

    saveCurrentSettings();
    QMainWindow::closeEvent(event);
}

void MainWindow::loadPersistedSettings()
{
    m_loadingSettings = true;
    const SettingsLoadResult res = m_settingsService.load();
    const AppSettings &s = res.settings;

    resize(s.windowWidth, s.windowHeight);
    m_outputDirEdit->setText(s.outputRoot);
    m_urlEdit->setText(s.lastUrl);
    m_channelIdEdit->setText(s.lastChannelId);
    m_scanLimit->setValue(s.scanLimit);

    const QString cookieKey = s.cookieBrowser == CookieBrowser::None
        ? QStringLiteral("none")
        : cookieBrowserToCliName(s.cookieBrowser);
    const int cookieIdx = m_cookieCombo->findData(cookieKey);
    if (cookieIdx >= 0) {
        m_cookieCombo->setCurrentIndex(cookieIdx);
    }

    m_channelFolderCheck->setChecked(s.createChannelFolder);
    m_archiveCheck->setChecked(s.archiveEnabled);
    if (m_scanLimitLabel) {
        m_scanLimitLabel->setText(s.archiveEnabled ? "Số video mới tối đa" : "Số video tối đa");
    }
    m_noiseCheck->setChecked(s.audioNoiseEnabled);

    const int noiseIdx = m_noiseTypeCombo->findData(s.noiseType);
    if (noiseIdx >= 0) {
        m_noiseTypeCombo->setCurrentIndex(noiseIdx);
    }
    m_noiseLevel->setValue(qRound(s.noiseAmplitude * 1000.0));
    m_noiseValue->setText(QString::number(m_noiseLevel->value() / 1000.0, 'f', 3));

    m_customYtDlpPath = s.customYtDlpPath;
    m_customFfmpegPath = s.customFfmpegPath;
    m_scanService->runtimeLocator().setYtDlpOverride(m_customYtDlpPath);
    m_downloadQueue->runtimeLocator().setYtDlpOverride(m_customYtDlpPath);
    m_downloadQueue->runtimeLocator().setFfmpegOverride(m_customFfmpegPath);
    m_ffmpegProbeService->runtimeLocator().setFfmpegOverride(m_customFfmpegPath);

    applyTheme(s.darkMode);
    m_loadingSettings = false;

    if (!res.warningMessage.isEmpty()) {
        appendLog(res.warningMessage, LogLevel::Warn);
    } else if (res.migrated) {
        appendLog(QString("Đã nâng cấp cấu hình từ phiên bản v%1 lên v%2.")
                      .arg(res.previousSchemaVersion)
                      .arg(AppSettings::kCurrentSchemaVersion));
    } else if (res.loadedFromDisk) {
        appendLog("Đã khôi phục cấu hình người dùng từ phiên làm việc trước.");
    }
}

void MainWindow::saveCurrentSettings()
{
    if (m_loadingSettings || !m_outputDirEdit) {
        return;
    }

    AppSettings s;
    s.schemaVersion = AppSettings::kCurrentSchemaVersion;
    s.outputRoot = m_outputDirEdit->text().trimmed();
    s.lastUrl = m_urlEdit->text().trimmed();
    s.lastChannelId = m_channelIdEdit->text().trimmed();
    s.scanLimit = m_scanLimit->value();
    s.cookieBrowser = currentCookieBrowser();
    s.createChannelFolder = m_channelFolderCheck->isChecked();
    s.archiveEnabled = m_archiveCheck->isChecked();
    s.audioNoiseEnabled = m_noiseCheck->isChecked();
    s.noiseType = m_noiseTypeCombo->currentData().toString();
    s.noiseAmplitude = m_noiseLevel->value() / 1000.0;
    s.customYtDlpPath = m_customYtDlpPath;
    s.customFfmpegPath = m_customFfmpegPath;
    s.darkMode = m_darkMode;
    s.windowWidth = width();
    s.windowHeight = height();

    QString saveErr;
    if (!m_settingsService.save(s, &saveErr)) {
        appendLog("Không thể lưu cấu hình: " + saveErr, LogLevel::Warn);
    }
}

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    central->setObjectName("centralHost");
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(14, 14, 14, 14);
    root->setSpacing(14);

    root->addWidget(buildSidebar());
    root->addWidget(buildContent(), 1);
    setCentralWidget(central);
}

QWidget *MainWindow::buildSidebar()
{
    auto *panel = new QFrame(this);
    panel->setObjectName("sidebar");
    panel->setFixedWidth(296);

    auto *outerLayout = new QVBoxLayout(panel);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto *headerFrame = new QFrame(panel);
    headerFrame->setObjectName("sidebarHeader");
    auto *headerLayout = new QHBoxLayout(headerFrame);
    headerLayout->setContentsMargins(16, 14, 16, 14);
    headerLayout->setSpacing(10);

    auto *brandIcon = new QLabel(headerFrame);
    brandIcon->setFixedSize(30, 30);
    const QIcon appIcon(":/icons/app_icon.png");
    if (!appIcon.isNull()) {
        brandIcon->setPixmap(appIcon.pixmap(30, 30));
    }

    auto *brand = new QLabel("TikTok Downloader", headerFrame);
    brand->setObjectName("brandTitle");
    headerLayout->addWidget(brandIcon);
    headerLayout->addWidget(brand, 1);
    outerLayout->addWidget(headerFrame);

    auto *scroll = new QScrollArea(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *body = new QWidget(scroll);
    body->setObjectName("scrollContentHost");
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(16, 14, 16, 16);
    layout->setSpacing(10);

    // 1. Thư mục lưu
    auto *folderSection = new QLabel("THƯ MỤC LƯU", body);
    folderSection->setObjectName("sectionLabel");
    layout->addWidget(folderSection);

    const QString defaultDir = QDir::toNativeSeparators(QDir::homePath() + "/Videos/TikTok");
    m_outputDirEdit = new QLineEdit(defaultDir, body);
    m_outputDirEdit->setToolTip("Thư mục gốc lưu video tải về");
    layout->addWidget(m_outputDirEdit);

    auto *folderBtnRow = new QHBoxLayout;
    folderBtnRow->setSpacing(8);
    m_chooseFolderButton = new QPushButton("Chọn…", body);
    m_chooseFolderButton->setCursor(Qt::PointingHandCursor);
    auto *openFolderBtn = new QPushButton("Mở thư mục", body);
    openFolderBtn->setCursor(Qt::PointingHandCursor);
#if defined(Q_OS_WIN)
    openFolderBtn->setToolTip("Mở thư mục lưu hiện tại trong Windows Explorer");
#elif defined(Q_OS_MACOS)
    openFolderBtn->setToolTip("Mở thư mục lưu hiện tại trong Finder");
#else
    openFolderBtn->setToolTip("Mở thư mục lưu hiện tại trong trình quản lý tệp");
#endif
    folderBtnRow->addWidget(m_chooseFolderButton, 1);
    folderBtnRow->addWidget(openFolderBtn, 1);
    layout->addLayout(folderBtnRow);

    connect(m_chooseFolderButton, &QPushButton::clicked, this, &MainWindow::chooseOutputFolder);
    connect(openFolderBtn, &QPushButton::clicked, this, &MainWindow::openOutputFolder);
    connect(m_outputDirEdit, &QLineEdit::editingFinished, this, [this] {
        saveCurrentSettings();
        if (m_hasLastScanResult && !(m_downloadQueue && m_downloadQueue->isActive())) {
            populateScannedVideos(m_lastScanResult, false);
        }
    });

    layout->addSpacing(2);
    layout->addWidget(makeDivider(body));
    layout->addSpacing(2);

    // 2. Tùy chọn quét
    auto *scanSection = new QLabel("TÙY CHỌN QUÉT", body);
    scanSection->setObjectName("sectionLabel");
    layout->addWidget(scanSection);

    auto *channelHeader = new QHBoxLayout;
    auto *channelLabel = new QLabel("Channel ID", body);
    channelLabel->setObjectName("fieldLabel");
    m_resolveChannelButton = new QPushButton("Lấy từ URL", body);
    m_resolveChannelButton->setObjectName("smallButton");
    m_resolveChannelButton->setCursor(Qt::PointingHandCursor);
    m_resolveChannelButton->setToolTip("Phân giải Channel ID / secUid từ đường dẫn TikTok đang nhập");
    channelHeader->addWidget(channelLabel);
    channelHeader->addStretch();
    channelHeader->addWidget(m_resolveChannelButton);
    layout->addLayout(channelHeader);

    m_channelIdEdit = new QLineEdit(body);
    m_channelIdEdit->setPlaceholderText("Tự động nếu để trống");
    m_channelIdEdit->setClearButtonEnabled(true);
    layout->addWidget(m_channelIdEdit);

    connect(m_resolveChannelButton, &QPushButton::clicked,
            this, &MainWindow::requestStandaloneChannelResolve);
    connect(m_channelIdEdit, &QLineEdit::editingFinished,
            this, &MainWindow::saveCurrentSettings);

    m_scanLimitLabel = new QLabel("Số video mới tối đa", body);
    m_scanLimitLabel->setObjectName("fieldLabel");
    m_scanLimit = new QSpinBox(body);
    m_scanLimit->setRange(1, 500);
    m_scanLimit->setValue(20);
    m_scanLimit->setToolTip("Khi bật 'Bỏ qua video đã tải', ứng dụng sẽ tự động quét sâu hơn cho đến khi gom đủ số lượng video mới này (hoặc hết kênh).");
    layout->addWidget(m_scanLimitLabel);
    layout->addWidget(m_scanLimit);
    connect(m_scanLimit, &QSpinBox::valueChanged, this, [this](int) { saveCurrentSettings(); });

    auto *cookieLabel = new QLabel("Cookies", body);
    cookieLabel->setObjectName("fieldLabel");
    m_cookieCombo = new QComboBox(body);
    m_cookieCombo->addItem("Không dùng", "none");
    m_cookieCombo->addItem("Google Chrome", "chrome");
    m_cookieCombo->addItem("Microsoft Edge", "edge");
    m_cookieCombo->addItem("Mozilla Firefox", "firefox");
#if defined(Q_OS_MACOS)
    m_cookieCombo->addItem("Apple Safari", "safari");
#endif
    layout->addWidget(cookieLabel);
    layout->addWidget(m_cookieCombo);
    connect(m_cookieCombo, &QComboBox::currentIndexChanged, this, [this](int) { saveCurrentSettings(); });

    m_channelFolderCheck = new QCheckBox("Tách thư mục @username", body);
    m_channelFolderCheck->setChecked(true);
    m_channelFolderCheck->setCursor(Qt::PointingHandCursor);
    m_archiveCheck = new QCheckBox("Bỏ qua video đã tải", body);
    m_archiveCheck->setChecked(true);
    m_archiveCheck->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_channelFolderCheck);
    layout->addWidget(m_archiveCheck);
    connect(m_channelFolderCheck, &QCheckBox::toggled, this, [this](bool) { saveCurrentSettings(); });
    connect(m_archiveCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_scanLimitLabel) {
            m_scanLimitLabel->setText(checked ? "Số video mới tối đa" : "Số video tối đa");
        }
        saveCurrentSettings();
        if (m_hasLastScanResult && !(m_downloadQueue && m_downloadQueue->isActive())) {
            populateScannedVideos(m_lastScanResult, true);
        }
    });

    layout->addSpacing(2);
    layout->addWidget(makeDivider(body));
    layout->addSpacing(2);

    // 3. Âm thanh
    auto *audioSection = new QLabel("ÂM THANH", body);
    audioSection->setObjectName("sectionLabel");
    layout->addWidget(audioSection);

    m_noiseCheck = new QCheckBox("Trộn nhiễu âm thanh", body);
    m_noiseCheck->setChecked(false);
    m_noiseCheck->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_noiseCheck);

    m_noiseTypeLabel = new QLabel("Loại nhiễu", body);
    m_noiseTypeLabel->setObjectName("fieldLabel");
    m_noiseTypeCombo = new QComboBox(body);
    m_noiseTypeCombo->addItem("White", "white");
    m_noiseTypeCombo->addItem("Pink", "pink");
    m_noiseTypeCombo->addItem("Brown", "brown");
    layout->addWidget(m_noiseTypeLabel);
    layout->addWidget(m_noiseTypeCombo);

    auto *ampHeader = new QHBoxLayout;
    m_noiseAmplitudeTitle = new QLabel("Cường độ", body);
    m_noiseAmplitudeTitle->setObjectName("fieldLabel");
    m_noiseValue = new QLabel("0.030", body);
    m_noiseValue->setObjectName("valuePill");
    ampHeader->addWidget(m_noiseAmplitudeTitle);
    ampHeader->addStretch();
    ampHeader->addWidget(m_noiseValue);
    layout->addLayout(ampHeader);

    m_noiseLevel = new QSlider(Qt::Horizontal, body);
    m_noiseLevel->setRange(0, 150);
    m_noiseLevel->setValue(30);
    m_noiseLevel->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_noiseLevel);

    connect(m_noiseCheck, &QCheckBox::toggled, this, [this](bool) {
        updateAudioControlsState();
        saveCurrentSettings();
    });
    connect(m_noiseTypeCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        updateAudioControlsState();
        saveCurrentSettings();
    });
    connect(m_noiseLevel, &QSlider::valueChanged, this, [this](int value) {
        m_noiseValue->setText(QString::number(value / 1000.0, 'f', 3));
        updateAudioControlsState();
    });
    connect(m_noiseLevel, &QSlider::sliderReleased, this, &MainWindow::saveCurrentSettings);

    layout->addStretch();
    scroll->setWidget(body);
    outerLayout->addWidget(scroll, 1);

    return panel;
}

QWidget *MainWindow::buildContent()
{
    auto *content = new QWidget(this);
    content->setObjectName("contentHost");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    // Top Header
    auto *header = new QHBoxLayout;
    header->setSpacing(10);
    auto *heading = new QLabel("Trình quản lý tải video", content);
    heading->setObjectName("pageTitle");
    header->addWidget(heading, 1);

    auto *licenseBtn = new QPushButton("Giấy phép", content);
    licenseBtn->setCursor(Qt::PointingHandCursor);
    licenseBtn->setToolTip("Xem thông báo giấy phép phần mềm nguồn mở bên thứ ba");
    connect(licenseBtn, &QPushButton::clicked, this, &MainWindow::showLicenseNoticesDialog);

    m_themeButton = new QPushButton("Giao diện tối", content);
    m_themeButton->setCursor(Qt::PointingHandCursor);
    m_themeButton->setToolTip("Chuyển đổi giao diện Sáng / Tối");
    connect(m_themeButton, &QPushButton::clicked, this, &MainWindow::toggleTheme);

    auto *version = new QLabel("v1.0.0", content);
    version->setObjectName("versionTag");

    header->addWidget(licenseBtn);
    header->addWidget(m_themeButton);
    header->addWidget(version);
    layout->addLayout(header);

    // URL & Scan Card
    auto *urlCard = new QFrame(content);
    urlCard->setObjectName("surfaceCard");
    auto *urlLayout = new QVBoxLayout(urlCard);
    urlLayout->setContentsMargins(15, 12, 15, 12);
    urlLayout->setSpacing(8);

    auto *urlLabel = new QLabel("ĐƯỜNG DẪN TIKTOK", urlCard);
    urlLabel->setObjectName("sectionLabel");
    urlLayout->addWidget(urlLabel);

    auto *urlRow = new QHBoxLayout;
    urlRow->setSpacing(8);
    m_urlEdit = new QLineEdit(urlCard);
    m_urlEdit->setPlaceholderText("Dán đường dẫn TikTok (ví dụ: https://www.tiktok.com/@username)…");
    m_urlEdit->setClearButtonEnabled(true);

    m_pasteButton = new QPushButton("Dán link", urlCard);
    m_pasteButton->setCursor(Qt::PointingHandCursor);

    m_scanButton = new QPushButton("Quét danh sách", urlCard);
    m_scanButton->setObjectName("primaryButton");
    m_scanButton->setCursor(Qt::PointingHandCursor);

    m_stopScanButton = new QPushButton("Dừng quét", urlCard);
    m_stopScanButton->setObjectName("dangerButton");
    m_stopScanButton->setCursor(Qt::PointingHandCursor);
    m_stopScanButton->setEnabled(false);

    urlRow->addWidget(m_urlEdit, 1);
    urlRow->addWidget(m_pasteButton);
    urlRow->addWidget(m_scanButton);
    urlRow->addWidget(m_stopScanButton);
    urlLayout->addLayout(urlRow);
    layout->addWidget(urlCard);

    connect(m_pasteButton, &QPushButton::clicked, this, &MainWindow::pasteUrl);
    connect(m_scanButton, &QPushButton::clicked, this, &MainWindow::startScanRequest);
    connect(m_stopScanButton, &QPushButton::clicked, this, &MainWindow::stopActiveScan);
    connect(m_urlEdit, &QLineEdit::returnPressed, this, &MainWindow::startScanRequest);
    connect(m_urlEdit, &QLineEdit::editingFinished, this, &MainWindow::saveCurrentSettings);

    // Queue Controls & Aggregate Progress Card
    auto *summaryCard = new QFrame(content);
    summaryCard->setObjectName("surfaceCard");
    auto *summaryLayout = new QVBoxLayout(summaryCard);
    summaryLayout->setContentsMargins(15, 12, 15, 12);
    summaryLayout->setSpacing(9);

    auto *controlRow = new QHBoxLayout;
    controlRow->setSpacing(8);

    auto *statusStack = new QVBoxLayout;
    statusStack->setSpacing(2);
    m_statusLabel = new QLabel("Đang kiểm tra môi trường yt-dlp & FFmpeg…", summaryCard);
    m_statusLabel->setObjectName("statusText");
    m_summaryLabel = new QLabel("Đã quét: 0 video  •  Đã chọn: 0", summaryCard);
    m_summaryLabel->setObjectName("summaryCountLabel");
    statusStack->addWidget(m_statusLabel);
    statusStack->addWidget(m_summaryLabel);
    controlRow->addLayout(statusStack, 1);

    m_downloadButton = new QPushButton("Tải mục đã chọn", summaryCard);
    m_downloadButton->setObjectName("accentButton");
    m_downloadButton->setCursor(Qt::PointingHandCursor);

    m_pauseButton = new QPushButton("Tạm dừng", summaryCard);
    m_pauseButton->setCursor(Qt::PointingHandCursor);
    m_pauseButton->setEnabled(false);

    m_resumeButton = new QPushButton("Tiếp tục", summaryCard);
    m_resumeButton->setCursor(Qt::PointingHandCursor);
    m_resumeButton->setEnabled(false);

    m_stopButton = new QPushButton("Dừng tải", summaryCard);
    m_stopButton->setObjectName("dangerButton");
    m_stopButton->setCursor(Qt::PointingHandCursor);
    m_stopButton->setEnabled(false);

    controlRow->addWidget(m_downloadButton);
    controlRow->addWidget(m_pauseButton);
    controlRow->addWidget(m_resumeButton);
    controlRow->addWidget(m_stopButton);
    summaryLayout->addLayout(controlRow);

    m_overallProgress = new QProgressBar(summaryCard);
    m_overallProgress->setRange(0, 1000);
    m_overallProgress->setValue(0);
    m_overallProgress->setFixedHeight(8);
    m_overallProgress->setTextVisible(false);
    summaryLayout->addWidget(m_overallProgress);

    auto *metaRow = new QHBoxLayout;
    metaRow->setSpacing(14);
    m_speedLabel = new QLabel("Tốc độ: --", summaryCard);
    m_speedLabel->setObjectName("metricLabel");
    m_etaLabel = new QLabel("ETA: --", summaryCard);
    m_etaLabel->setObjectName("metricLabel");
    m_elapsedLabel = new QLabel("Thời gian: 00:00", summaryCard);
    m_elapsedLabel->setObjectName("metricLabel");
    m_audioSummaryLabel = new QLabel(summaryCard);
    m_audioSummaryLabel->setObjectName("mutedLabel");

    metaRow->addWidget(m_speedLabel);
    metaRow->addWidget(m_etaLabel);
    metaRow->addWidget(m_elapsedLabel);
    metaRow->addStretch();
    metaRow->addWidget(m_audioSummaryLabel);
    summaryLayout->addLayout(metaRow);
    layout->addWidget(summaryCard);

    connect(m_downloadButton, &QPushButton::clicked, this, &MainWindow::startDownloadQueue);
    connect(m_pauseButton, &QPushButton::clicked, this, &MainWindow::pauseDownloadQueue);
    connect(m_resumeButton, &QPushButton::clicked, this, &MainWindow::resumeDownloadQueue);
    connect(m_stopButton, &QPushButton::clicked, this, &MainWindow::confirmAndStopDownloadQueue);

    // Splitter: Video List + Activity Log
    auto *splitter = new QSplitter(Qt::Vertical, content);
    splitter->setChildrenCollapsible(false);

    auto *listCard = new QFrame(splitter);
    listCard->setObjectName("surfaceCard");
    auto *listLayout = new QVBoxLayout(listCard);
    listLayout->setContentsMargins(15, 12, 15, 12);
    listLayout->setSpacing(8);

    auto *listHeader = new QHBoxLayout;
    listHeader->setSpacing(8);
    auto *listTitle = new QLabel("DANH SÁCH VIDEO", listCard);
    listTitle->setObjectName("sectionLabel");
    m_listBadge = new QLabel("Dữ liệu mẫu", listCard);
    m_listBadge->setObjectName("demoTag");

    m_selectAllButton = new QPushButton("Chọn tất cả", listCard);
    m_selectAllButton->setObjectName("smallButton");
    m_selectAllButton->setCursor(Qt::PointingHandCursor);

    m_deselectAllButton = new QPushButton("Bỏ chọn hết", listCard);
    m_deselectAllButton->setObjectName("smallButton");
    m_deselectAllButton->setCursor(Qt::PointingHandCursor);

    m_clearListButton = new QPushButton("Xóa danh sách", listCard);
    m_clearListButton->setObjectName("smallButton");
    m_clearListButton->setCursor(Qt::PointingHandCursor);

    listHeader->addWidget(listTitle);
    listHeader->addWidget(m_listBadge);
    listHeader->addStretch();
    listHeader->addWidget(m_selectAllButton);
    listHeader->addWidget(m_deselectAllButton);
    listHeader->addWidget(m_clearListButton);

    listLayout->addLayout(listHeader);
    listLayout->addWidget(buildVideoList(), 1);

    connect(m_selectAllButton, &QPushButton::clicked, this, &MainWindow::selectAllRows);
    connect(m_deselectAllButton, &QPushButton::clicked, this, &MainWindow::deselectAllRows);
    connect(m_clearListButton, &QPushButton::clicked, this, [this] {
        clearVideoRows();
        m_hasLastScanResult = false;
        m_hiddenArchivedCount = 0;
        m_showingDemoData = false;
        m_emptyListLabel->setText(
            "Chưa có video nào trong danh sách.\n"
            "Hãy dán đường dẫn video / hồ sơ TikTok hoặc nhập Channel ID rồi bấm 'Quét danh sách'.");
        m_listBadge->setVisible(false);
        refreshSummary();
        appendLog("Đã xóa danh sách video hiển thị.");
    });

    auto *logCard = new QFrame(splitter);
    logCard->setObjectName("surfaceCard");
    logCard->setMinimumHeight(105);
    auto *logLayout = new QVBoxLayout(logCard);
    logLayout->setContentsMargins(15, 10, 15, 10);
    logLayout->setSpacing(6);

    auto *logHeaderRow = new QHBoxLayout;
    logHeaderRow->setSpacing(8);
    auto *logHeader = new QLabel("NHẬT KÝ HOẠT ĐỘNG", logCard);
    logHeader->setObjectName("sectionLabel");

    auto *openLogBtn = new QPushButton("Mở thư mục log", logCard);
    openLogBtn->setObjectName("smallButton");
    openLogBtn->setCursor(Qt::PointingHandCursor);
    openLogBtn->setToolTip("Mở thư mục lưu nhật ký xoay vòng trên ổ đĩa");

    auto *clearLogBtn = new QPushButton("Xóa khung nhìn", logCard);
    clearLogBtn->setObjectName("smallButton");
    clearLogBtn->setCursor(Qt::PointingHandCursor);

    logHeaderRow->addWidget(logHeader);
    logHeaderRow->addStretch();
    logHeaderRow->addWidget(openLogBtn);
    logHeaderRow->addWidget(clearLogBtn);

    m_logView = new QPlainTextEdit(logCard);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(500);

    logLayout->addLayout(logHeaderRow);
    logLayout->addWidget(m_logView, 1);

    connect(openLogBtn, &QPushButton::clicked, this, &MainWindow::openLogDirectory);
    connect(clearLogBtn, &QPushButton::clicked, m_logView, &QPlainTextEdit::clear);

    splitter->addWidget(listCard);
    splitter->addWidget(logCard);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({340, 120});

    layout->addWidget(splitter, 1);
    return content;
}

QWidget *MainWindow::buildVideoList()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *host = new QWidget(scroll);
    host->setObjectName("scrollContentHost");
    m_videoListLayout = new QVBoxLayout(host);
    m_videoListLayout->setContentsMargins(2, 2, 4, 2);
    m_videoListLayout->setSpacing(8);

    m_emptyListLabel = new QLabel(
        "Chưa có video nào trong danh sách.\n"
        "Hãy dán đường dẫn video / hồ sơ TikTok hoặc nhập Channel ID rồi bấm 'Quét danh sách'.",
        host);
    m_emptyListLabel->setObjectName("emptyListLabel");
    m_emptyListLabel->setAlignment(Qt::AlignCenter);
    m_emptyListLabel->setWordWrap(true);
    m_emptyListLabel->setVisible(false);

    m_videoListLayout->addWidget(m_emptyListLabel);
    m_videoListLayout->addStretch();

    scroll->setWidget(host);
    return scroll;
}

void MainWindow::syncInteractiveStates()
{
    const bool scanBusy = m_scanService && m_scanService->isBusy();
    const auto qStatus = m_downloadQueue
        ? m_downloadQueue->status()
        : DownloadQueueService::QueueStatus::Idle;
    const bool queueActive = m_downloadQueue && m_downloadQueue->isActive();

    m_scanButton->setEnabled(!scanBusy && !queueActive);
    m_scanButton->setText(scanBusy ? "Đang quét…" : "Quét danh sách");
    m_stopScanButton->setEnabled(scanBusy);

    m_urlEdit->setEnabled(!scanBusy && !queueActive);
    m_pasteButton->setEnabled(!scanBusy && !queueActive);
    m_channelIdEdit->setEnabled(!scanBusy && !queueActive);
    m_resolveChannelButton->setEnabled(!scanBusy && !queueActive);
    m_scanLimit->setEnabled(!scanBusy && !queueActive);

    m_outputDirEdit->setEnabled(!queueActive);
    m_chooseFolderButton->setEnabled(!queueActive);
    m_cookieCombo->setEnabled(!scanBusy && !queueActive);
    m_channelFolderCheck->setEnabled(!queueActive);
    m_archiveCheck->setEnabled(!queueActive);
    m_noiseCheck->setEnabled(!queueActive);
    updateAudioControlsState();

    for (auto *row : m_rows) {
        row->setCheckboxEnabled(!queueActive);
    }

    if (scanBusy) {
        m_overallProgress->setRange(0, 0);
    } else if (m_overallProgress->maximum() == 0) {
        m_overallProgress->setRange(0, 1000);
        m_overallProgress->setValue(0);
    }

    m_pauseButton->setEnabled(qStatus == DownloadQueueService::QueueStatus::Running);
    m_resumeButton->setEnabled(qStatus == DownloadQueueService::QueueStatus::Paused);
    m_stopButton->setEnabled(qStatus == DownloadQueueService::QueueStatus::Running
                             || qStatus == DownloadQueueService::QueueStatus::Pausing
                             || qStatus == DownloadQueueService::QueueStatus::Paused);

    refreshSummary();
}

CookieBrowser MainWindow::currentCookieBrowser() const
{
    if (!m_cookieCombo) {
        return CookieBrowser::None;
    }
    return cookieBrowserFromKey(m_cookieCombo->currentData().toString());
}

DownloadOptions MainWindow::collectDownloadOptions() const
{
    DownloadOptions opts;
    opts.outputRoot = m_outputDirEdit->text().trimmed();
    opts.createChannelFolder = m_channelFolderCheck->isChecked();
    opts.archiveEnabled = m_archiveCheck->isChecked();
    opts.cookieBrowser = currentCookieBrowser();
    opts.formatSelector = QStringLiteral("mp4/best");
    opts.audioNoiseEnabled = m_noiseCheck->isChecked();
    opts.noiseType = m_noiseTypeCombo->currentData().toString();
    opts.noiseAmplitude = m_noiseLevel->value() / 1000.0;
    return opts;
}

void MainWindow::chooseOutputFolder()
{
    const QString selected = QFileDialog::getExistingDirectory(
        this, "Chọn thư mục lưu", m_outputDirEdit->text());
    if (!selected.isEmpty()) {
        const QString nativePath = QDir::toNativeSeparators(selected);
        m_outputDirEdit->setText(nativePath);
        saveCurrentSettings();
        appendLog("Đã chọn thư mục lưu: " + nativePath);
        if (m_hasLastScanResult && !(m_downloadQueue && m_downloadQueue->isActive())) {
            populateScannedVideos(m_lastScanResult, true);
        }
    }
}

void MainWindow::openOutputFolder()
{
    const QString rawPath = m_outputDirEdit->text().trimmed();
    if (rawPath.isEmpty()) {
        appendLog("Đường dẫn thư mục lưu đang trống.", LogLevel::Warn);
        return;
    }

    const QFileInfo info(rawPath);
    if (!info.exists() || !info.isDir()) {
        appendLog("Thư mục lưu chưa tồn tại trên ổ đĩa: " + rawPath, LogLevel::Warn);
        const auto answer = QMessageBox::question(
            this,
            "Thư mục chưa tồn tại",
            QString("Thư mục \"%1\" chưa tồn tại.\nBạn có muốn tạo thư mục này và mở ngay không?")
                .arg(QDir::toNativeSeparators(rawPath)),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes);
        if (answer != QMessageBox::Yes) {
            return;
        }
        if (!QDir().mkpath(rawPath)) {
            appendLog("Không thể tạo thư mục: " + rawPath, LogLevel::Error);
            QMessageBox::critical(this, "Lỗi tạo thư mục",
                                  "Không thể tạo thư mục tại đường dẫn đã chọn.");
            return;
        }
        appendLog("Đã tạo thư mục lưu mới: " + QDir::toNativeSeparators(rawPath));
    }

    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(QDir::cleanPath(rawPath)))) {
        appendLog("Không thể mở thư mục lưu: " + rawPath, LogLevel::Error);
    } else {
        appendLog("Đã mở thư mục lưu đầu ra.");
    }
}

void MainWindow::openLogDirectory()
{
    const QString logDir = m_logRotator.logDirectory();
    QDir().mkpath(logDir);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(logDir))) {
        appendLog("Không thể mở thư mục nhật ký: " + logDir, LogLevel::Warn);
    }
}

void MainWindow::pasteUrl()
{
    const QString text = QApplication::clipboard()->text().trimmed();
    if (text.isEmpty()) {
        appendLog("Clipboard hiện không chứa văn bản URL.", LogLevel::Warn);
        return;
    }
    m_urlEdit->setText(text);
    m_urlEdit->setFocus();
    saveCurrentSettings();
    appendLog("Đã dán nội dung từ clipboard vào ô URL.");
}

void MainWindow::copyVideoUrl(const QString &url, const QString &videoId)
{
    QApplication::clipboard()->setText(url);
    const QString label = videoId.isEmpty() ? url : QString("ID: %1").arg(videoId);
    appendLog(QString("Đã sao chép URL video (%1) vào clipboard.").arg(label));
}

void MainWindow::showRowErrorDetails(const QString &title,
                                     const QString &url,
                                     const QString &userError,
                                     const QString &technicalDetail)
{
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle("Chi tiết lỗi tác vụ");
    box.setText(userError);
    box.setInformativeText(QString("Video: %1\nURL: %2").arg(title, url));
    if (!technicalDetail.trimmed().isEmpty()) {
        box.setDetailedText(technicalDetail);
    }
    box.exec();
}

void MainWindow::clearVideoRows()
{
    for (auto *row : m_rows) {
        m_videoListLayout->removeWidget(row);
        row->deleteLater();
    }
    m_rows.clear();
    if (m_emptyListLabel) {
        m_emptyListLabel->setVisible(true);
    }
    refreshSummary();
}

void MainWindow::addDemoRows()
{
    clearVideoRows();
    m_showingDemoData = true;
    m_listBadge->setText("Dữ liệu mẫu");

    struct DemoEntry {
        QString title;
        QString url;
        QString id;
    };

    const QList<DemoEntry> demo = {
        {
            "Video mẫu – kiểm tra bố cục tiến trình và thao tác Copy URL",
            "https://www.tiktok.com/@example/video/1000000000001",
            "1000000000001"
        },
        {
            "Video mẫu – tiêu đề tiếng Việt rất dài kèm nhãn #tiktok #xuhuong #kiemtragiaodien để xác minh tự động cắt gọn không vỡ khung ngang",
            "https://www.tiktok.com/@example/video/1000000000002",
            "1000000000002"
        },
        {
            "Video mẫu – hàng đợi chờ tải và hậu kỳ âm thanh FFmpeg",
            "https://www.tiktok.com/@example/video/1000000000003",
            "1000000000003"
        }
    };

    if (m_emptyListLabel) {
        m_emptyListLabel->setVisible(false);
    }

    for (int i = 0; i < demo.size(); ++i) {
        auto *row = new VideoRowWidget(i + 1, demo[i].title, demo[i].url, demo[i].id, this);
        row->setState(VideoRowWidget::State::Demo);
        connect(row, &VideoRowWidget::selectionChanged, this, &MainWindow::refreshSummary);
        connect(row, &VideoRowWidget::copyUrlRequested, this, &MainWindow::copyVideoUrl);
        connect(row, &VideoRowWidget::errorDetailsRequested, this, &MainWindow::showRowErrorDetails);
        m_videoListLayout->insertWidget(m_videoListLayout->count() - 1, row);
        m_rows.append(row);
    }

    refreshSummary();
}

void MainWindow::populateScannedVideos(const ScanResult &result, bool logArchiveFilter)
{
    clearVideoRows();
    m_showingDemoData = false;
    m_lastScanResult = result;
    m_hasLastScanResult = true;
    m_hiddenArchivedCount = 0;

    if (result.usedSingleVideoFallback) {
        m_listBadge->setText("URL đơn dự phòng");
        m_listBadge->setVisible(true);
    } else if (!result.uploaderName.isEmpty()) {
        m_listBadge->setText(QString("@%1").arg(
            result.uploaderName.startsWith(QLatin1Char('@'))
                ? result.uploaderName.mid(1)
                : result.uploaderName));
        m_listBadge->setVisible(true);
    } else {
        m_listBadge->setVisible(false);
    }

    QSet<QString> archivedIds;
    if (m_archiveCheck && m_archiveCheck->isChecked()) {
        archivedIds = ArchiveRepository::loadArchivedIds(
            m_outputDirEdit->text().trimmed(),
            result.uploaderName,
            result.resolvedChannelId);
    }

    // Combine all encountered videos (archived + new) so toggling 'Bỏ qua video đã tải' works seamlessly
    QList<VideoItem> allKnownVideos;
    allKnownVideos.reserve(result.archivedVideos.size() + result.videos.size());
    allKnownVideos.append(result.archivedVideos);
    allKnownVideos.append(result.videos);

    QList<VideoItem> visibleVideos;
    visibleVideos.reserve(allKnownVideos.size());
    for (const VideoItem &item : allKnownVideos) {
        if (m_archiveCheck && m_archiveCheck->isChecked()
            && !item.id.isEmpty() && archivedIds.contains(item.id)) {
            ++m_hiddenArchivedCount;
            continue;
        }
        visibleVideos.append(item);
    }

    if (m_emptyListLabel) {
        if (visibleVideos.isEmpty() && m_hiddenArchivedCount > 0) {
            m_emptyListLabel->setText(
                result.reachedChannelEnd
                    ? QString("Đã kiểm tra toàn bộ %1 video trên kênh – tất cả đều đã tải trước đó, không còn video mới.\n"
                              "Bỏ tích 'Bỏ qua video đã tải' ở Sidebar nếu bạn muốn xem lại danh sách cũ.")
                          .arg(m_hiddenArchivedCount)
                    : QString("Đã kiểm tra %1 video gần nhất nhưng tất cả đều đã tải trước đó.\n"
                              "Bỏ tích 'Bỏ qua video đã tải' nếu muốn hiển thị lại.")
                          .arg(m_hiddenArchivedCount));
        } else {
            m_emptyListLabel->setText(
                "Chưa có video nào trong danh sách.\n"
                "Hãy dán đường dẫn video / hồ sơ TikTok hoặc nhập Channel ID rồi bấm 'Quét danh sách'.");
        }
        m_emptyListLabel->setVisible(visibleVideos.isEmpty());
    }

    for (int i = 0; i < visibleVideos.size(); ++i) {
        auto *row = new VideoRowWidget(i + 1, visibleVideos[i], this);
        connect(row, &VideoRowWidget::selectionChanged, this, &MainWindow::refreshSummary);
        connect(row, &VideoRowWidget::copyUrlRequested, this, &MainWindow::copyVideoUrl);
        connect(row, &VideoRowWidget::errorDetailsRequested, this, &MainWindow::showRowErrorDetails);
        m_videoListLayout->insertWidget(m_videoListLayout->count() - 1, row);
        m_rows.append(row);
    }

    if (logArchiveFilter && m_hiddenArchivedCount > 0) {
        appendLog(QString("Đã tự động ẩn %1 video đã tải trước đó (downloaded.txt / thư mục lưu); còn %2 video mới.")
                      .arg(m_hiddenArchivedCount)
                      .arg(visibleVideos.size()));
    }

    m_overallProgress->setRange(0, 1000);
    m_overallProgress->setValue(0);
    m_speedLabel->setText("Tốc độ: --");
    m_etaLabel->setText("ETA: --");
    m_elapsedLabel->setText("Thời gian: 00:00");

    refreshSummary();
}

void MainWindow::selectAllRows()
{
    for (auto *row : m_rows) {
        row->setSelected(true, false);
    }
    refreshSummary();
}

void MainWindow::deselectAllRows()
{
    for (auto *row : m_rows) {
        row->setSelected(false, false);
    }
    refreshSummary();
}

void MainWindow::refreshSummary()
{
    const int total = static_cast<int>(m_rows.size());
    int selected = 0;
    for (const auto *row : m_rows) {
        if (row->isSelected()) {
            ++selected;
        }
    }

    const QString prefix = m_showingDemoData ? QStringLiteral("Dữ liệu mẫu") : QStringLiteral("Video mới");
    if (m_hiddenArchivedCount > 0) {
        m_summaryLabel->setText(
            QString("%1: %2  •  Đã bỏ qua (đã tải): %3  •  Đã chọn: %4")
                .arg(prefix).arg(total).arg(m_hiddenArchivedCount).arg(selected));
    } else {
        m_summaryLabel->setText(
            QString("Đã quét: %1 video  •  Đã chọn: %2").arg(total).arg(selected));
    }

    const bool scanBusy = m_scanService && m_scanService->isBusy();
    const bool queueActive = m_downloadQueue && m_downloadQueue->isActive();

    if (m_downloadButton) {
        m_downloadButton->setEnabled(!scanBusy && !queueActive && selected > 0);
        if (queueActive) {
            m_downloadButton->setText("Đang xử lý hàng đợi…");
        } else {
            m_downloadButton->setText(selected > 0
                                          ? QString("Tải mục đã chọn (%1)").arg(selected)
                                          : QString("Tải mục đã chọn"));
        }
    }
    if (m_selectAllButton) {
        m_selectAllButton->setEnabled(!queueActive && total > 0 && selected < total);
    }
    if (m_deselectAllButton) {
        m_deselectAllButton->setEnabled(!queueActive && selected > 0);
    }
    if (m_clearListButton) {
        m_clearListButton->setEnabled(!scanBusy && !queueActive && total > 0);
    }
}

void MainWindow::updateAudioControlsState()
{
    const bool queueActive = m_downloadQueue && m_downloadQueue->isActive();
    const bool noiseChecked = m_noiseCheck && m_noiseCheck->isChecked();
    const bool subEnabled = !queueActive && noiseChecked;

    if (m_noiseTypeLabel) {
        m_noiseTypeLabel->setEnabled(subEnabled);
    }
    if (m_noiseTypeCombo) {
        m_noiseTypeCombo->setEnabled(subEnabled);
    }
    if (m_noiseAmplitudeTitle) {
        m_noiseAmplitudeTitle->setEnabled(subEnabled);
    }
    if (m_noiseLevel) {
        m_noiseLevel->setEnabled(subEnabled);
    }
    if (m_noiseValue) {
        m_noiseValue->setEnabled(subEnabled);
    }

    if (m_audioSummaryLabel) {
        if (!noiseChecked) {
            m_audioSummaryLabel->setText("Âm thanh: Giữ nguyên gốc");
        } else {
            const QString typeKey = m_noiseTypeCombo->currentData().toString();
            const QString amp = QString::number(m_noiseLevel->value() / 1000.0, 'f', 3);
            m_audioSummaryLabel->setText(QString("Âm thanh: %1 noise (%2)").arg(typeKey, amp));
        }
    }
}

void MainWindow::startScanRequest()
{
    if (!m_scanService || m_scanService->isBusy()
        || (m_downloadQueue && m_downloadQueue->isActive())) {
        return;
    }

    const QString url = m_urlEdit->text().trimmed();
    const QString channel = m_channelIdEdit->text().trimmed();
    if (url.isEmpty() && channel.isEmpty()) {
        appendLog("Yêu cầu quét bị từ chối: chưa nhập link TikTok hoặc Channel ID.", LogLevel::Warn);
        QMessageBox::warning(this, "Thiếu thông tin đầu vào",
                             "Vui lòng nhập link TikTok hoặc Channel ID / secUid trước khi quét.");
        m_urlEdit->setFocus();
        return;
    }

    saveCurrentSettings();

    ScanRequest req;
    req.rawUrl = url;
    req.manualChannelId = channel;
    req.maxVideos = m_scanLimit->value();
    req.cookieBrowser = currentCookieBrowser();
    req.skipDownloaded = m_archiveCheck && m_archiveCheck->isChecked();
    req.outputRoot = m_outputDirEdit->text().trimmed();

    m_statusLabel->setText("Đang khởi tạo tiến trình quét…");
    appendLog(QString("Bắt đầu quét (%1: %2, cookies: %3).")
                  .arg(req.skipDownloaded ? "cần tìm tối đa video mới" : "giới hạn",
                       QString::number(req.maxVideos),
                       cookieBrowserDisplayName(req.cookieBrowser)));

    m_manualResolveRequested = false;
    m_scanService->startScan(req);
    syncInteractiveStates();
}

void MainWindow::stopActiveScan()
{
    if (!m_scanService || !m_scanService->isBusy()) {
        return;
    }
    m_statusLabel->setText("Đang dừng tiến trình quét…");
    appendLog("Người dùng yêu cầu dừng quét.", LogLevel::Warn);
    m_scanService->cancel();
}

void MainWindow::requestStandaloneChannelResolve()
{
    if (!m_scanService || m_scanService->isBusy()
        || (m_downloadQueue && m_downloadQueue->isActive())) {
        return;
    }

    const QString url = m_urlEdit->text().trimmed();
    if (url.isEmpty()) {
        appendLog("Chưa nhập URL TikTok để phân giải Channel ID.", LogLevel::Warn);
        QMessageBox::warning(this, "Thiếu đường dẫn TikTok",
                             "Vui lòng dán đường dẫn video hoặc hồ sơ TikTok vào ô URL trước khi lấy Channel ID.");
        m_urlEdit->setFocus();
        return;
    }

    m_manualResolveRequested = true;
    m_scanService->resolveChannelIdOnly(url, currentCookieBrowser());
    syncInteractiveStates();
}

void MainWindow::onYtDlpVersionChecked(bool ok, const QString &versionOrError, const QString &binaryPath)
{
    if (ok) {
        m_statusLabel->setText(QString("Sẵn sàng – yt-dlp %1").arg(versionOrError));
        appendLog(QString("Đã xác nhận yt-dlp phiên bản %1 (%2).")
                      .arg(versionOrError, QDir::toNativeSeparators(binaryPath)));
    } else {
        m_statusLabel->setText("Chưa tìm thấy yt-dlp");
        appendLog(versionOrError + " Giao diện vẫn hoạt động bình thường.", LogLevel::Warn);
    }
}

void MainWindow::onFfmpegVersionChecked(bool ok, const QString &versionOrError, const QString &binaryPath)
{
    if (ok) {
        appendLog(QString("Đã xác nhận FFmpeg sẵn sàng (%1): %2")
                      .arg(QDir::toNativeSeparators(binaryPath), versionOrError));
    } else {
        appendLog(versionOrError + " Nếu bật trộn nhiễu âm thanh, hãy đặt ffmpeg cạnh ứng dụng hoặc trong PATH.",
                  LogLevel::Warn);
    }
}

void MainWindow::onScanFinished(const ScanResult &result)
{
    saveCurrentSettings();

    if (result.ok) {
        populateScannedVideos(result);

        if (result.usedSingleVideoFallback) {
            m_statusLabel->setText("Đã thêm 1 video (chế độ dự phòng URL đơn)");
            appendLog(result.userMessage, LogLevel::Warn);
            if (!result.technicalDetail.isEmpty()) {
                appendLog("Chi tiết dự phòng: " + result.technicalDetail, LogLevel::Warn);
            }
        } else {
            if (m_rows.isEmpty() && m_hiddenArchivedCount > 0) {
                m_statusLabel->setText(
                    QString("Không có video mới (%1 video đã tải trước đó)").arg(m_hiddenArchivedCount));
            } else if (m_hiddenArchivedCount > 0) {
                m_statusLabel->setText(
                    QString("Quét xong – %1 video mới (đã ẩn %2 video cũ)")
                        .arg(m_rows.size()).arg(m_hiddenArchivedCount));
            } else {
                m_statusLabel->setText(
                    QString("Quét hoàn tất – %1 video sẵn sàng").arg(m_rows.size()));
            }
            appendLog(result.userMessage);
            if (result.skippedDuplicates > 0) {
                appendLog(QString("Đã loại bỏ %1 mục video trùng lặp.")
                              .arg(result.skippedDuplicates));
            }
        }
        syncInteractiveStates();
        return;
    }

    syncInteractiveStates();

    if (result.errorCode == ScanErrorCode::Cancelled) {
        m_statusLabel->setText("Đã dừng quét");
        appendLog(result.userMessage, LogLevel::Warn);
        return;
    }

    m_statusLabel->setText("Quét không thành công");
    appendLog(result.userMessage, LogLevel::Error);
    if (!result.technicalDetail.isEmpty()) {
        appendLog("Chi tiết kỹ thuật: " + result.technicalDetail, LogLevel::Warn);
    }

    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle("Không thể quét danh sách");
    box.setText(result.userMessage);
    if (!result.technicalDetail.isEmpty()) {
        box.setDetailedText(result.technicalDetail);
    }
    box.exec();
}

void MainWindow::startDownloadQueue()
{
    if (!m_downloadQueue || m_downloadQueue->isActive()
        || (m_scanService && m_scanService->isBusy())) {
        return;
    }

    if (m_showingDemoData) {
        appendLog("Từ chối tải dữ liệu mẫu: vui lòng quét link TikTok thật trước.", LogLevel::Warn);
        QMessageBox::information(
            this,
            "Dữ liệu mẫu minh họa",
            "Danh sách hiện tại là dữ liệu mẫu kiểm thử giao diện.\n"
            "Vui lòng dán đường dẫn TikTok thật và bấm 'Quét danh sách' trước khi tải.");
        m_urlEdit->setFocus();
        return;
    }

    if (m_outputDirEdit->text().trimmed().isEmpty()) {
        appendLog("Chưa chọn thư mục lưu đầu ra.", LogLevel::Warn);
        QMessageBox::warning(this, "Thiếu thư mục lưu",
                             "Vui lòng chọn thư mục lưu trước khi bắt đầu tải.");
        return;
    }

    saveCurrentSettings();

    QList<DownloadTask> tasks;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (!m_rows[i]->isSelected()) {
            continue;
        }
        DownloadTask task;
        task.rowIndex = i;
        task.video = m_rows[i]->videoItem();
        tasks.append(task);
    }

    if (tasks.isEmpty()) {
        QMessageBox::information(this, "Chưa chọn video",
                                 "Vui lòng chọn ít nhất một video trong danh sách để tải.");
        return;
    }

    m_overallProgress->setRange(0, 1000);
    m_overallProgress->setValue(0);
    m_speedLabel->setText("Tốc độ: --");
    m_etaLabel->setText("ETA: --");
    m_elapsedLabel->setText("Thời gian: 00:00");

    if (!m_downloadQueue->startQueue(tasks, collectDownloadOptions())) {
        QMessageBox::warning(
            this,
            "Không thể bắt đầu tải",
            "Không thể khởi tạo hàng đợi tải. Hãy kiểm tra thư mục đầu ra và yt-dlp.exe trong nhật ký.");
        return;
    }

    syncInteractiveStates();
}

void MainWindow::pauseDownloadQueue()
{
    if (m_downloadQueue) {
        m_downloadQueue->pause();
    }
}

void MainWindow::resumeDownloadQueue()
{
    if (m_downloadQueue) {
        m_downloadQueue->resume();
    }
}

void MainWindow::confirmAndStopDownloadQueue()
{
    if (!m_downloadQueue || !m_downloadQueue->isActive()) {
        return;
    }

    const auto answer = QMessageBox::question(
        this,
        "Xác nhận dừng hàng đợi",
        "Bạn có chắc chắn muốn dừng hàng đợi đang tải không?\n"
        "Các file tải dở (.part) và file video gốc sẽ được giữ nguyên an toàn.",
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        m_downloadQueue->stop();
    }
}

void MainWindow::onQueueStatusChanged(DownloadQueueService::QueueStatus status,
                                      const QString &message)
{
    Q_UNUSED(status);
    m_statusLabel->setText(message);
    syncInteractiveStates();
}

void MainWindow::onTaskUpdated(int rowIndex, const DownloadTask &task)
{
    if (rowIndex < 0 || rowIndex >= m_rows.size()) {
        return;
    }

    VideoRowWidget *row = m_rows[rowIndex];
    const VideoRowWidget::State rowState = mapDownloadStateToRowState(task.state);

    QString detail;
    switch (task.state) {
    case DownloadState::Downloading: {
        QStringList metrics;
        if (task.progress.speedBytesPerSecond > 0.0) {
            metrics.append(ProgressInfo::formatSpeed(task.progress.speedBytesPerSecond));
        }
        if (task.progress.etaSeconds >= 0) {
            metrics.append(QString("ETA %1").arg(
                ProgressInfo::formatDurationSeconds(task.progress.etaSeconds)));
        }
        detail = metrics.join(QStringLiteral(" • "));
        break;
    }
    case DownloadState::Paused:
        detail = QStringLiteral("Đã lưu tạm (.part) – sẵn sàng tiếp tục");
        break;
    case DownloadState::ProcessingAudio:
        detail = QStringLiteral("Đang trộn nhiễu âm thanh FFmpeg…");
        break;
    case DownloadState::Completed:
        detail = task.skippedByArchive
            ? QStringLiteral("Đã có trong archive (bỏ qua)")
            : QFileInfo(task.finalOutputPath).fileName();
        break;
    case DownloadState::Failed:
        detail = task.errorMessage;
        break;
    case DownloadState::Stopping:
    case DownloadState::Stopped:
        detail = QStringLiteral("Đã dừng");
        break;
    case DownloadState::Queued:
    case DownloadState::Preparing:
        break;
    }

    row->setState(rowState, detail);
    if (task.state == DownloadState::Failed) {
        row->setErrorInfo(task.errorMessage, task.technicalDetail);
    }
    row->setProgress(task.progress.percent);
}

void MainWindow::onAggregateProgressChanged(const QueueAggregateProgress &summary)
{
    if (m_overallProgress->maximum() == 1000) {
        const int scaled = qBound(0, qRound(summary.overallPercent * 10.0), 1000);
        m_overallProgress->setValue(scaled);
    }

    m_speedLabel->setText(QString("Tốc độ: %1")
                              .arg(ProgressInfo::formatSpeed(summary.currentSpeedBytesPerSec)));
    m_etaLabel->setText(QString("ETA: %1")
                            .arg(ProgressInfo::formatDurationSeconds(summary.currentEtaSeconds)));
    m_elapsedLabel->setText(QString("Thời gian: %1")
                                .arg(ProgressInfo::formatDurationSeconds(summary.elapsedSeconds)));
}

void MainWindow::showLicenseNoticesDialog()
{
    QDialog dlg(this);
    dlg.setWindowTitle("Giấy phép & Phần mềm bên thứ ba");
    dlg.resize(680, 480);

    auto *layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    auto *viewer = new QPlainTextEdit(&dlg);
    viewer->setReadOnly(true);
    const QString text = EmbeddedRuntimeExtractor::readEmbeddedLicenseNotices();
    viewer->setPlainText(text.isEmpty()
                             ? QStringLiteral("Không tìm thấy tệp THIRD_PARTY_NOTICES.txt.")
                             : text);
    layout->addWidget(viewer, 1);

    auto *btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto *closeBtn = new QPushButton("Đóng", &dlg);
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    dlg.exec();
}

void MainWindow::toggleTheme()
{
    applyTheme(!m_darkMode);
    saveCurrentSettings();
    appendLog(QString("Đã chuyển sang chế độ giao diện %1.")
                  .arg(m_darkMode ? "Tối (Dark)" : "Sáng (Light)"));
}

void MainWindow::appendLog(const QString &message, LogLevel level)
{
    QString tag = "INFO ";
    switch (level) {
    case LogLevel::Info:
        tag = "INFO ";
        break;
    case LogLevel::Warn:
        tag = "WARN ";
        break;
    case LogLevel::Error:
        tag = "ERROR";
        break;
    }

    m_logRotator.appendEntry(tag.trimmed(), message);

    if (!m_logView) {
        return;
    }

    const QString line = QString("[%1] [%2] %3")
                             .arg(QDateTime::currentDateTime().toString("HH:mm:ss"), tag, message);
    m_logView->appendPlainText(line);
}

void MainWindow::applyTheme(bool dark)
{
    m_darkMode = dark;
    const ThemeTokens tokens = makeTokens(dark);

    qApp->setPalette(makeAppPalette(tokens, dark));
    setStyleSheet(buildStyleSheet(tokens));

    if (m_themeButton) {
        m_themeButton->setText(dark ? "Giao diện sáng" : "Giao diện tối");
    }
}
