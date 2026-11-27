#include "services/AudioProcessingService.h"
#include "infrastructure/JsonParser.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QRegularExpression>
#include <QtGlobal>

AudioProcessingService::AudioProcessingService(IFfmpegRunner *customRunner, QObject *parent)
    : QObject(parent)
    , m_runner(customRunner)
{
    if (!m_runner) {
        m_runner = new FfmpegProcess(this);
    }
    connect(m_runner, &IFfmpegRunner::finished,
            this, &AudioProcessingService::onRunnerFinished);
}

RuntimeLocator &AudioProcessingService::runtimeLocator()
{
    return m_locator;
}

const RuntimeLocator &AudioProcessingService::runtimeLocator() const
{
    return m_locator;
}

bool AudioProcessingService::isBusy() const
{
    return m_step != Step::Idle;
}

QString AudioProcessingService::normalizeNoiseType(const QString &rawType)
{
    const QString lower = rawType.trimmed().toLower();
    if (lower == QLatin1String("pink")) {
        return QStringLiteral("pink");
    }
    if (lower == QLatin1String("brown")) {
        return QStringLiteral("brown");
    }
    return QStringLiteral("white");
}

double AudioProcessingService::clampNoiseAmplitude(double rawAmplitude)
{
    return qBound(0.0, rawAmplitude, 0.15);
}

bool AudioProcessingService::containsAudioStreamInProbeOutput(const QString &ffmpegOutput)
{
    static const QRegularExpression audioStreamRe(
        QStringLiteral(R"re(Stream\s+#\d+:\d+[^\r\n]*:\s*Audio\s*:)re"),
        QRegularExpression::CaseInsensitiveOption);
    return audioStreamRe.match(ffmpegOutput).hasMatch();
}

QString AudioProcessingService::buildFilterComplex(const QString &noiseType, double amplitude)
{
    const QString color = normalizeNoiseType(noiseType);
    const double clampedAmp = clampNoiseAmplitude(amplitude);

    if (clampedAmp <= 0.00001) {
        // Amplitude 0.000: clean pass-through to AAC 128k without adding noise floor
        return QStringLiteral("[0:a]anull[aout]");
    }

    const QString ampText = QString::number(clampedAmp, 'f', 4);
    return QString(
               "anoisesrc=color=%1:amplitude=%2[noise];"
               "[0:a][noise]amix=inputs=2:duration=first:dropout_transition=0:normalize=0[aout]")
        .arg(color, ampText);
}

QStringList AudioProcessingService::buildProbeArgs(const QString &inputFilePath)
{
    return {
        QStringLiteral("-hide_banner"),
        QStringLiteral("-nostdin"),
        QStringLiteral("-i"),
        QDir::toNativeSeparators(inputFilePath)
    };
}

QStringList AudioProcessingService::buildNoiseMixArgs(const QString &inputFilePath,
                                                      const QString &tempOutputFilePath,
                                                      const QString &noiseType,
                                                      double amplitude)
{
    return {
        QStringLiteral("-hide_banner"),
        QStringLiteral("-nostdin"),
        QStringLiteral("-y"),
        QStringLiteral("-i"),
        QDir::toNativeSeparators(inputFilePath),
        QStringLiteral("-filter_complex"),
        buildFilterComplex(noiseType, amplitude),
        QStringLiteral("-map"),
        QStringLiteral("0:v:0"),
        QStringLiteral("-map"),
        QStringLiteral("[aout]"),
        QStringLiteral("-c:v"),
        QStringLiteral("copy"),
        QStringLiteral("-c:a"),
        QStringLiteral("aac"),
        QStringLiteral("-b:a"),
        QStringLiteral("128k"),
        QStringLiteral("-movflags"),
        QStringLiteral("+faststart"),
        QDir::toNativeSeparators(tempOutputFilePath)
    };
}

void AudioProcessingService::checkFfmpegVersion(int timeoutMs)
{
    if (isBusy()) {
        return;
    }

    const BinaryLocation loc = m_locator.locateFfmpeg();
    if (!loc.found) {
        const QString msg = QStringLiteral(
            "Không tìm thấy ffmpeg.exe trong thư mục ứng dụng, runtime cache hoặc PATH.");
        QMetaObject::invokeMethod(this, [this, msg] {
            emit ffmpegVersionChecked(false, msg, QString());
        }, Qt::QueuedConnection);
        return;
    }

    m_step = Step::VersionCheck;
    m_activeBinaryPath = loc.executablePath;

    ProcessRunSpec spec;
    spec.executable = loc.executablePath;
    spec.arguments = {QStringLiteral("-version")};
    spec.timeoutMs = qMax(2000, timeoutMs);
    m_runner->start(spec);
}

void AudioProcessingService::processVideoNoise(const QString &inputFilePath,
                                               const QString &noiseType,
                                               double amplitude,
                                               int timeoutMs)
{
    if (isBusy()) {
        return;
    }

    const QFileInfo inputInfo(inputFilePath.trimmed());
    if (!inputInfo.exists() || !inputInfo.isFile() || inputInfo.size() <= 0) {
        AudioProcessResult err;
        err.errorCode = AudioErrorCode::InputMissing;
        err.originalFilePreserved = false;
        err.userMessage = QStringLiteral("Không tìm thấy file video gốc để xử lý âm thanh.");
        QMetaObject::invokeMethod(this, [this, err] {
            emit finished(err);
        }, Qt::QueuedConnection);
        return;
    }

    const BinaryLocation loc = m_locator.locateFfmpeg();
    if (!loc.found) {
        AudioProcessResult err;
        err.errorCode = AudioErrorCode::FfmpegNotFound;
        err.outputFilePath = inputInfo.absoluteFilePath();
        err.originalFilePreserved = true;
        err.userMessage = QString(
            "Không tìm thấy ffmpeg.exe để trộn nhiễu âm thanh. Đã giữ nguyên file video gốc: %1")
                              .arg(inputInfo.fileName());
        err.technicalDetail = QString("Đã tìm tại: %1").arg(loc.searchedLocations.join(", "));
        QMetaObject::invokeMethod(this, [this, err] {
            emit finished(err);
        }, Qt::QueuedConnection);
        return;
    }

    m_activeBinaryPath = loc.executablePath;
    m_inputFilePath = inputInfo.absoluteFilePath();
    m_noiseType = normalizeNoiseType(noiseType);
    m_amplitude = clampNoiseAmplitude(amplitude);
    m_timeoutMs = qMax(5000, timeoutMs);

    const QString ext = inputInfo.suffix().isEmpty() ? QStringLiteral("mp4") : inputInfo.suffix();
    m_tempOutputFilePath = QDir(inputInfo.absolutePath()).filePath(
        QString(".%1.ttd_audio_tmp.%2").arg(inputInfo.completeBaseName(), ext));
    cleanupTempFile();

    // Step 1: Probe input container streams to confirm an audio stream exists
    m_step = Step::ProbingInputAudio;
    ProcessRunSpec probeSpec;
    probeSpec.executable = m_activeBinaryPath;
    probeSpec.arguments = buildProbeArgs(m_inputFilePath);
    probeSpec.timeoutMs = 15000;
    m_runner->start(probeSpec);
}

void AudioProcessingService::cancel()
{
    if (!isBusy()) {
        return;
    }
    m_runner->cancel();
}

void AudioProcessingService::cleanupTempFile()
{
    if (!m_tempOutputFilePath.isEmpty() && QFile::exists(m_tempOutputFilePath)) {
        QFile::remove(m_tempOutputFilePath);
    }
}

void AudioProcessingService::onRunnerFinished(const ProcessRunResult &runResult)
{
    const Step completedStep = m_step;
    m_step = Step::Idle;

    const QString stdOutText = QString::fromUtf8(runResult.stdOut).trimmed();
    const QString stdErrText = JsonParser::sanitizeLogText(QString::fromUtf8(runResult.stdErr).trimmed());
    const QString combinedProbeOutput = stdErrText + QLatin1Char('\n') + stdOutText;

    if (completedStep == Step::VersionCheck) {
        if (runResult.started && !runResult.cancelled && !runResult.timedOut
            && runResult.exitCode == 0 && !stdOutText.isEmpty()) {
            const QString firstLine = stdOutText.section(QLatin1Char('\n'), 0, 0).trimmed();
            emit ffmpegVersionChecked(true, firstLine, m_activeBinaryPath);
        } else {
            emit ffmpegVersionChecked(
                false,
                !stdErrText.isEmpty() ? stdErrText : QStringLiteral("Không thể kiểm tra phiên bản FFmpeg."),
                m_activeBinaryPath);
        }
        return;
    }

    const QFileInfo origInfo(m_inputFilePath);

    if (runResult.cancelled) {
        cleanupTempFile();
        AudioProcessResult cancelled;
        cancelled.errorCode = AudioErrorCode::Cancelled;
        cancelled.outputFilePath = m_inputFilePath;
        cancelled.originalFilePreserved = origInfo.exists() && origInfo.size() > 0;
        cancelled.userMessage = QString(
            "Đã dừng xử lý âm thanh; giữ nguyên file video gốc: %1")
                                    .arg(origInfo.fileName());
        emit finished(cancelled);
        return;
    }

    if (!runResult.started) {
        cleanupTempFile();
        AudioProcessResult startErr;
        startErr.errorCode = AudioErrorCode::FfmpegNotFound;
        startErr.outputFilePath = m_inputFilePath;
        startErr.originalFilePreserved = origInfo.exists() && origInfo.size() > 0;
        startErr.userMessage = QString(
            "Không thể khởi chạy FFmpeg; đã giữ nguyên file video gốc: %1")
                                   .arg(origInfo.fileName());
        startErr.technicalDetail = runResult.errorString;
        emit finished(startErr);
        return;
    }

    if (runResult.timedOut) {
        cleanupTempFile();
        AudioProcessResult timeoutErr;
        timeoutErr.errorCode = AudioErrorCode::TimedOut;
        timeoutErr.outputFilePath = m_inputFilePath;
        timeoutErr.originalFilePreserved = origInfo.exists() && origInfo.size() > 0;
        timeoutErr.userMessage = QString(
            "Quá thời gian xử lý âm thanh FFmpeg; đã giữ nguyên file video gốc: %1")
                                     .arg(origInfo.fileName());
        timeoutErr.technicalDetail = stdErrText;
        emit finished(timeoutErr);
        return;
    }

    // Step 1 finished: check whether input video contains an Audio stream
    // Note: `ffmpeg -i <input>` with no output exits with code 1 while printing stream metadata to stderr!
    if (completedStep == Step::ProbingInputAudio) {
        if (!containsAudioStreamInProbeOutput(combinedProbeOutput)) {
            AudioProcessResult noAudio;
            noAudio.errorCode = AudioErrorCode::NoAudioStream;
            noAudio.outputFilePath = m_inputFilePath;
            noAudio.originalFilePreserved = origInfo.exists() && origInfo.size() > 0;
            noAudio.userMessage = QString(
                "Video không có luồng âm thanh (Audio stream) để trộn nhiễu; đã giữ nguyên file gốc: %1")
                                      .arg(origInfo.fileName());
            noAudio.technicalDetail = stdErrText;
            emit finished(noAudio);
            return;
        }

        // Launch Step 2: Mix noise with video stream copy + AAC 128k
        m_step = Step::MixingNoise;
        ProcessRunSpec mixSpec;
        mixSpec.executable = m_activeBinaryPath;
        mixSpec.arguments = buildNoiseMixArgs(
            m_inputFilePath, m_tempOutputFilePath, m_noiseType, m_amplitude);
        mixSpec.timeoutMs = m_timeoutMs;
        m_runner->start(mixSpec);
        return;
    }

    // Step 2 finished: verify FFmpeg exit code, output file validity, and swap safely
    if (completedStep == Step::MixingNoise) {
        const QFileInfo tempInfo(m_tempOutputFilePath);
        if (runResult.exitCode != 0 || !tempInfo.exists() || tempInfo.size() <= 0) {
            cleanupTempFile();
            AudioProcessResult mixErr;
            mixErr.errorCode = (runResult.exitCode != 0)
                ? AudioErrorCode::FilterExecutionFailed
                : AudioErrorCode::OutputVerificationFailed;
            mixErr.outputFilePath = m_inputFilePath;
            mixErr.originalFilePreserved = QFileInfo::exists(m_inputFilePath);
            mixErr.userMessage = QString(
                "Bộ lọc âm thanh FFmpeg thất bại (mã %1); đã giữ nguyên file video gốc: %2")
                                     .arg(runResult.exitCode)
                                     .arg(origInfo.fileName());
            mixErr.technicalDetail = stdErrText;
            emit finished(mixErr);
            return;
        }

        // Safe swap with rollback backup so original file can NEVER be lost
        const QString backupPath = m_inputFilePath + QStringLiteral(".ttd_orig_bak");
        if (QFile::exists(backupPath)) {
            QFile::remove(backupPath);
        }

        if (!QFile::rename(m_inputFilePath, backupPath)) {
            cleanupTempFile();
            AudioProcessResult swapErr;
            swapErr.errorCode = AudioErrorCode::SwapFailed;
            swapErr.outputFilePath = m_inputFilePath;
            swapErr.originalFilePreserved = QFileInfo::exists(m_inputFilePath);
            swapErr.userMessage = QString(
                "Không thể cập nhật file đầu ra (đang bị khóa bởi tiến trình khác); đã giữ nguyên file gốc: %1")
                                      .arg(origInfo.fileName());
            emit finished(swapErr);
            return;
        }

        if (!QFile::rename(m_tempOutputFilePath, m_inputFilePath)) {
            // Rollback backup immediately
            QFile::rename(backupPath, m_inputFilePath);
            cleanupTempFile();
            AudioProcessResult swapErr;
            swapErr.errorCode = AudioErrorCode::SwapFailed;
            swapErr.outputFilePath = m_inputFilePath;
            swapErr.originalFilePreserved = QFileInfo::exists(m_inputFilePath);
            swapErr.userMessage = QString(
                "Lỗi hoán đổi file âm thanh; đã khôi phục nguyên vẹn file gốc: %1")
                                      .arg(origInfo.fileName());
            emit finished(swapErr);
            return;
        }

        QFile::remove(backupPath);

        AudioProcessResult ok;
        ok.ok = true;
        ok.outputFilePath = m_inputFilePath;
        ok.originalFilePreserved = false;
        ok.userMessage = QString("Đã trộn nhiễu %1 (%2) thành công: %3")
                             .arg(m_noiseType,
                                  QString::number(m_amplitude, 'f', 3),
                                  origInfo.fileName());
        emit finished(ok);
    }
}
