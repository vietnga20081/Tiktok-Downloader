#pragma once

#include "infrastructure/FfmpegProcess.h"
#include "infrastructure/RuntimeLocator.h"

#include <QObject>
#include <QString>
#include <QStringList>

enum class AudioErrorCode {
    None,
    FfmpegNotFound,
    InputMissing,
    NoAudioStream,
    Cancelled,
    TimedOut,
    FilterExecutionFailed,
    OutputVerificationFailed,
    SwapFailed
};

struct AudioProcessResult {
    bool ok{false};
    AudioErrorCode errorCode{AudioErrorCode::None};
    QString outputFilePath;
    QString userMessage;
    QString technicalDetail;
    bool originalFilePreserved{true};
};

class AudioProcessingService final : public QObject
{
    Q_OBJECT
public:
    explicit AudioProcessingService(IFfmpegRunner *customRunner = nullptr,
                                    QObject *parent = nullptr);

    RuntimeLocator &runtimeLocator();
    const RuntimeLocator &runtimeLocator() const;

    bool isBusy() const;

    void checkFfmpegVersion(int timeoutMs = 6000);
    void processVideoNoise(const QString &inputFilePath,
                           const QString &noiseType,
                           double amplitude,
                           int timeoutMs = 300000);
    void cancel();

    static QString normalizeNoiseType(const QString &rawType);
    static double clampNoiseAmplitude(double rawAmplitude);
    static bool containsAudioStreamInProbeOutput(const QString &ffmpegOutput);
    static QString buildFilterComplex(const QString &noiseType, double amplitude);
    static QStringList buildProbeArgs(const QString &inputFilePath);
    static QStringList buildNoiseMixArgs(const QString &inputFilePath,
                                         const QString &tempOutputFilePath,
                                         const QString &noiseType,
                                         double amplitude);

signals:
    void ffmpegVersionChecked(bool ok, const QString &versionOrError, const QString &binaryPath);
    void finished(const AudioProcessResult &result);

private slots:
    void onRunnerFinished(const ProcessRunResult &runResult);

private:
    enum class Step {
        Idle,
        VersionCheck,
        ProbingInputAudio,
        MixingNoise
    };

    void cleanupTempFile();

    RuntimeLocator m_locator;
    IFfmpegRunner *m_runner{};

    Step m_step{Step::Idle};
    QString m_activeBinaryPath;
    QString m_inputFilePath;
    QString m_tempOutputFilePath;
    QString m_noiseType;
    double m_amplitude{0.03};
    int m_timeoutMs{300000};
};
