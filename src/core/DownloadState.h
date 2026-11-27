#pragma once

#include <QString>

enum class DownloadState {
    Queued,
    Preparing,
    Downloading,
    Paused,
    ProcessingAudio,
    Stopping,
    Stopped,
    Completed,
    Failed
};

class DownloadStateMachine final
{
public:
    static bool canTransition(DownloadState from, DownloadState to);
    static bool transition(DownloadState &current, DownloadState next);
    static bool isTerminal(DownloadState state);
    static bool isActive(DownloadState state);
    static QString toDisplayLabel(DownloadState state);
};
