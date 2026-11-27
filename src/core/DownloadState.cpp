#include "core/DownloadState.h"

bool DownloadStateMachine::canTransition(DownloadState from, DownloadState to)
{
    if (from == to) {
        return true;
    }

    switch (from) {
    case DownloadState::Queued:
        return to == DownloadState::Preparing
               || to == DownloadState::Stopping
               || to == DownloadState::Stopped;

    case DownloadState::Preparing:
        return to == DownloadState::Downloading
               || to == DownloadState::Paused
               || to == DownloadState::Completed
               || to == DownloadState::Failed
               || to == DownloadState::Stopping;

    case DownloadState::Downloading:
        return to == DownloadState::Paused
               || to == DownloadState::ProcessingAudio
               || to == DownloadState::Completed
               || to == DownloadState::Failed
               || to == DownloadState::Stopping;

    case DownloadState::Paused:
        return to == DownloadState::Preparing
               || to == DownloadState::Downloading
               || to == DownloadState::Stopping
               || to == DownloadState::Stopped;

    case DownloadState::ProcessingAudio:
        return to == DownloadState::Completed
               || to == DownloadState::Failed
               || to == DownloadState::Stopping;

    case DownloadState::Stopping:
        return to == DownloadState::Stopped
               || to == DownloadState::Failed;

    case DownloadState::Stopped:
    case DownloadState::Failed:
        // Allow explicit re-queue when user starts a new download run
        return to == DownloadState::Queued;

    case DownloadState::Completed:
        return false;
    }

    return false;
}

bool DownloadStateMachine::transition(DownloadState &current, DownloadState next)
{
    if (!canTransition(current, next)) {
        return false;
    }
    current = next;
    return true;
}

bool DownloadStateMachine::isTerminal(DownloadState state)
{
    return state == DownloadState::Completed
           || state == DownloadState::Failed
           || state == DownloadState::Stopped;
}

bool DownloadStateMachine::isActive(DownloadState state)
{
    return state == DownloadState::Preparing
           || state == DownloadState::Downloading
           || state == DownloadState::ProcessingAudio
           || state == DownloadState::Stopping;
}

QString DownloadStateMachine::toDisplayLabel(DownloadState state)
{
    switch (state) {
    case DownloadState::Queued:
        return QStringLiteral("Chờ tải");
    case DownloadState::Preparing:
        return QStringLiteral("Đang chuẩn bị");
    case DownloadState::Downloading:
        return QStringLiteral("Đang tải");
    case DownloadState::Paused:
        return QStringLiteral("Tạm dừng");
    case DownloadState::ProcessingAudio:
        return QStringLiteral("Xử lý âm thanh");
    case DownloadState::Stopping:
        return QStringLiteral("Đang dừng");
    case DownloadState::Stopped:
        return QStringLiteral("Đã dừng");
    case DownloadState::Completed:
        return QStringLiteral("Hoàn tất");
    case DownloadState::Failed:
        return QStringLiteral("Lỗi");
    }
    return QStringLiteral("Chờ tải");
}
