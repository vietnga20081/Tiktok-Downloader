#include "VideoRowWidget.h"

#include <QCheckBox>
#include <QCursor>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStringList>
#include <QStyle>
#include <QVBoxLayout>
#include <QtGlobal>

VideoRowWidget::VideoRowWidget(int index,
                               const QString &title,
                               const QString &url,
                               const QString &videoId,
                               QWidget *parent)
    : QWidget(parent)
    , m_fullTitle(QString("%1. %2").arg(index).arg(title))
    , m_url(url)
    , m_videoId(videoId)
    , m_state(State::Demo)
{
    m_item.id = videoId;
    m_item.title = title;
    m_item.webpageUrl = url;
    m_item.selected = true;

    const QString shortUrl = compactUrlDisplay(url);
    m_baseMeta = videoId.isEmpty()
        ? shortUrl
        : QString("ID: %1  •  %2").arg(videoId, shortUrl);

    initUi(title, true);
}

VideoRowWidget::VideoRowWidget(int index,
                               const VideoItem &item,
                               QWidget *parent)
    : QWidget(parent)
    , m_fullTitle(QString("%1. %2").arg(index).arg(item.title))
    , m_baseMeta(buildMetadataLine(item))
    , m_detailText(item.isFallbackSingleUrl ? QStringLiteral("URL đơn dự phòng") : QString())
    , m_url(item.webpageUrl)
    , m_videoId(item.id)
    , m_item(item)
    , m_state(State::Queued)
{
    initUi(item.title, item.selected);
}

void VideoRowWidget::initUi(const QString &rawTitle, bool initialSelected)
{
    setObjectName("videoRow");
    setAttribute(Qt::WA_StyledBackground, true);

    m_checkBox = new QCheckBox(this);
    m_checkBox->setChecked(initialSelected);
    m_checkBox->setCursor(Qt::PointingHandCursor);
    m_checkBox->setToolTip("Chọn / bỏ chọn video này");

    m_titleLabel = new QLabel(m_fullTitle, this);
    m_titleLabel->setObjectName("videoTitle");
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_titleLabel->setMinimumWidth(100);
    m_titleLabel->setToolTip(QString("%1\n%2").arg(rawTitle, m_url));

    m_statusBadge = new QLabel(defaultStateLabel(m_state), this);
    m_statusBadge->setObjectName("statusBadge");
    m_statusBadge->setAlignment(Qt::AlignCenter);
    m_statusBadge->setProperty("rowState", stateKey(m_state));

    m_errorDetailButton = new QPushButton("Chi tiết lỗi", this);
    m_errorDetailButton->setObjectName("dangerButton");
    m_errorDetailButton->setCursor(Qt::PointingHandCursor);
    m_errorDetailButton->setToolTip("Xem nguyên nhân lỗi và hướng xử lý");
    m_errorDetailButton->setVisible(false);

    m_copyButton = new QPushButton("Copy URL", this);
    m_copyButton->setObjectName("rowActionButton");
    m_copyButton->setCursor(Qt::PointingHandCursor);
    m_copyButton->setToolTip("Sao chép đường dẫn video vào clipboard");

    m_metaLabel = new QLabel(m_baseMeta, this);
    m_metaLabel->setObjectName("videoMeta");
    m_metaLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_metaLabel->setMinimumWidth(80);
    m_metaLabel->setToolTip(m_url);

    m_percentLabel = new QLabel("0.0%", this);
    m_percentLabel->setObjectName("percentLabel");
    m_percentLabel->setMinimumWidth(56);
    m_percentLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 1000);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedHeight(6);
    m_progressBar->setProperty("rowState", stateKey(m_state));

    auto *topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(8);
    topRow->addWidget(m_checkBox);
    topRow->addWidget(m_titleLabel, 1);
    topRow->addWidget(m_statusBadge);
    topRow->addWidget(m_errorDetailButton);
    topRow->addWidget(m_copyButton);

    auto *metaRow = new QHBoxLayout;
    metaRow->setContentsMargins(26, 0, 0, 0);
    metaRow->setSpacing(10);
    metaRow->addWidget(m_metaLabel, 1);
    metaRow->addWidget(m_percentLabel);

    auto *progressRow = new QHBoxLayout;
    progressRow->setContentsMargins(26, 0, 0, 0);
    progressRow->setSpacing(0);
    progressRow->addWidget(m_progressBar);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 11, 14, 11);
    layout->setSpacing(6);
    layout->addLayout(topRow);
    layout->addLayout(metaRow);
    layout->addLayout(progressRow);

    connect(m_checkBox, &QCheckBox::toggled,
            this, &VideoRowWidget::selectionChanged);
    connect(m_copyButton, &QPushButton::clicked, this, [this] {
        emit copyUrlRequested(m_url, m_videoId);
    });
    connect(m_errorDetailButton, &QPushButton::clicked, this, [this] {
        emit errorDetailsRequested(m_item.title, m_url, m_userError, m_technicalDetail);
    });
}

bool VideoRowWidget::isSelected() const
{
    return m_checkBox->isChecked();
}

void VideoRowWidget::setSelected(bool selected, bool notify)
{
    if (m_checkBox->isChecked() == selected) {
        return;
    }
    if (!notify) {
        const QSignalBlocker blocker(m_checkBox);
        m_checkBox->setChecked(selected);
        return;
    }
    m_checkBox->setChecked(selected);
}

void VideoRowWidget::setCheckboxEnabled(bool enabled)
{
    if (m_checkBox) {
        m_checkBox->setEnabled(enabled);
    }
}

const VideoItem &VideoRowWidget::videoItem() const
{
    return m_item;
}

QString VideoRowWidget::videoUrl() const
{
    return m_url;
}

QString VideoRowWidget::videoId() const
{
    return m_videoId;
}

VideoRowWidget::State VideoRowWidget::state() const
{
    return m_state;
}

void VideoRowWidget::setState(State state, const QString &detail)
{
    m_state = state;
    m_detailText = detail.trimmed();

    if (m_state != State::Failed) {
        m_userError.clear();
        m_technicalDetail.clear();
        if (m_errorDetailButton) {
            m_errorDetailButton->setVisible(false);
        }
    }

    const QString key = stateKey(state);
    m_statusBadge->setText(defaultStateLabel(state));
    m_statusBadge->setProperty("rowState", key);
    m_progressBar->setProperty("rowState", key);

    if (auto *s = style()) {
        s->unpolish(m_statusBadge);
        s->polish(m_statusBadge);
        s->unpolish(m_progressBar);
        s->polish(m_progressBar);
    }

    updateElidedTexts();
}

void VideoRowWidget::setErrorInfo(const QString &userError, const QString &technicalDetail)
{
    m_userError = userError.trimmed();
    m_technicalDetail = technicalDetail.trimmed();
    if (m_errorDetailButton) {
        m_errorDetailButton->setVisible(m_state == State::Failed && !m_userError.isEmpty());
    }
}

void VideoRowWidget::setProgress(double percent, const QString &statusDetail)
{
    const double bounded = qBound(0.0, percent, 100.0);
    m_progressBar->setValue(qRound(bounded * 10.0));
    m_percentLabel->setText(QString::number(bounded, 'f', 1) + "%");

    if (!statusDetail.isEmpty()) {
        m_detailText = statusDetail.trimmed();
        updateElidedTexts();
    }
}

void VideoRowWidget::setProgress(int percent, const QString &status)
{
    setProgress(static_cast<double>(percent), status);
}

void VideoRowWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateElidedTexts();
}

void VideoRowWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    updateElidedTexts();
}

void VideoRowWidget::updateElidedTexts()
{
    if (m_titleLabel) {
        const int availTitle = qMax(80, m_titleLabel->width() - 4);
        m_titleLabel->setText(
            m_titleLabel->fontMetrics().elidedText(m_fullTitle, Qt::ElideRight, availTitle));
    }

    if (m_metaLabel) {
        const QString combinedMeta = m_detailText.isEmpty()
            ? m_baseMeta
            : QString("%1  •  %2").arg(m_baseMeta, m_detailText);
        const int availMeta = qMax(80, m_metaLabel->width() - 4);
        m_metaLabel->setText(
            m_metaLabel->fontMetrics().elidedText(combinedMeta, Qt::ElideRight, availMeta));
    }
}

QString VideoRowWidget::stateKey(State state)
{
    switch (state) {
    case State::Demo:
        return "demo";
    case State::Queued:
        return "queued";
    case State::Preparing:
        return "preparing";
    case State::Downloading:
        return "downloading";
    case State::Paused:
        return "paused";
    case State::ProcessingAudio:
        return "audio";
    case State::Completed:
        return "completed";
    case State::Failed:
        return "failed";
    case State::Stopped:
        return "stopped";
    }
    return "queued";
}

QString VideoRowWidget::defaultStateLabel(State state)
{
    switch (state) {
    case State::Demo:
        return "Mẫu • Chờ tải";
    case State::Queued:
        return "Chờ tải";
    case State::Preparing:
        return "Đang chuẩn bị";
    case State::Downloading:
        return "Đang tải";
    case State::Paused:
        return "Tạm dừng";
    case State::ProcessingAudio:
        return "Xử lý âm thanh";
    case State::Completed:
        return "Hoàn tất";
    case State::Failed:
        return "Lỗi";
    case State::Stopped:
        return "Đã dừng";
    }
    return "Chờ tải";
}

QString VideoRowWidget::compactUrlDisplay(const QString &url)
{
    QString clean = url.trimmed();
    if (clean.startsWith("https://")) {
        clean.remove(0, 8);
    } else if (clean.startsWith("http://")) {
        clean.remove(0, 7);
    }
    if (clean.startsWith("www.")) {
        clean.remove(0, 4);
    }
    return clean;
}

QString VideoRowWidget::buildMetadataLine(const VideoItem &item)
{
    QStringList parts;
    if (!item.id.isEmpty()) {
        parts.append(QString("ID: %1").arg(item.id));
    }
    if (!item.uploader.isEmpty()) {
        const QString handle = item.uploader.startsWith(QLatin1Char('@'))
            ? item.uploader
            : QString("@%1").arg(item.uploader);
        parts.append(handle);
    }
    if (item.uploadDate.size() == 8) {
        parts.append(QString("%1-%2-%3")
                         .arg(item.uploadDate.mid(0, 4),
                              item.uploadDate.mid(4, 2),
                              item.uploadDate.mid(6, 2)));
    }
    if (item.durationSeconds > 0) {
        const int mins = item.durationSeconds / 60;
        const int secs = item.durationSeconds % 60;
        parts.append(QString("%1:%2")
                         .arg(mins, 2, 10, QLatin1Char('0'))
                         .arg(secs, 2, 10, QLatin1Char('0')));
    }
    parts.append(compactUrlDisplay(item.webpageUrl));
    return parts.join(QStringLiteral("  •  "));
}
