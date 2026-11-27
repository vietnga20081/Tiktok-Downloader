#pragma once

#include <QString>

struct VideoItem {
    QString id;
    QString title;
    QString webpageUrl;
    QString uploader;
    QString uploadDate;
    int durationSeconds{0};
    bool selected{true};
    bool isFallbackSingleUrl{false};
};
