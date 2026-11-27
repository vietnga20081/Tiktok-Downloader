#pragma once

#include "core/DownloadState.h"
#include "core/ProgressInfo.h"
#include "core/VideoItem.h"

#include <QString>

struct DownloadTask {
    int rowIndex{0};
    VideoItem video;
    DownloadState state{DownloadState::Queued};
    ProgressInfo progress;
    QString targetDirectory;
    QString outputTemplate;
    QString capturedDestinationPath;
    QString finalOutputPath;
    QString errorMessage;
    QString technicalDetail;
    bool skippedByArchive{false};
};
