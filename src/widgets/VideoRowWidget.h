#pragma once

#include "core/VideoItem.h"

#include <QString>
#include <QWidget>

class QCheckBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QShowEvent;

class VideoRowWidget final : public QWidget
{
    Q_OBJECT
public:
    enum class State {
        Demo,
        Queued,
        Preparing,
        Downloading,
        Paused,
        ProcessingAudio,
        Completed,
        Failed,
        Stopped
    };

    explicit VideoRowWidget(int index,
                            const QString &title,
                            const QString &url,
                            const QString &videoId,
                            QWidget *parent = nullptr);

    explicit VideoRowWidget(int index,
                            const VideoItem &item,
                            QWidget *parent = nullptr);

    bool isSelected() const;
    void setSelected(bool selected, bool notify = true);
    void setCheckboxEnabled(bool enabled);
    const VideoItem &videoItem() const;

    QString videoUrl() const;
    QString videoId() const;
    State state() const;

    void setState(State state, const QString &detail = QString());
    void setErrorInfo(const QString &userError, const QString &technicalDetail = QString());
    void setProgress(double percent, const QString &statusDetail = QString());
    void setProgress(int percent, const QString &status);

signals:
    void selectionChanged();
    void copyUrlRequested(const QString &url, const QString &videoId);
    void errorDetailsRequested(const QString &title,
                               const QString &url,
                               const QString &userError,
                               const QString &technicalDetail);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void initUi(const QString &rawTitle, bool initialSelected);
    void updateElidedTexts();
    static QString stateKey(State state);
    static QString defaultStateLabel(State state);
    static QString compactUrlDisplay(const QString &url);
    static QString buildMetadataLine(const VideoItem &item);

    QCheckBox *m_checkBox{};
    QLabel *m_titleLabel{};
    QLabel *m_statusBadge{};
    QPushButton *m_errorDetailButton{};
    QPushButton *m_copyButton{};
    QLabel *m_metaLabel{};
    QLabel *m_percentLabel{};
    QProgressBar *m_progressBar{};

    QString m_fullTitle;
    QString m_baseMeta;
    QString m_detailText;
    QString m_userError;
    QString m_technicalDetail;
    QString m_url;
    QString m_videoId;
    VideoItem m_item;
    State m_state{State::Demo};
};
