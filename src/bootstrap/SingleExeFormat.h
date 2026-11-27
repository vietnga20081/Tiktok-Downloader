#pragma once

#include <cstdint>

namespace ttd_bundle {

inline constexpr char kTrailerMagic[8] = {'T', 'T', 'D', '1', 'S', 'G', 'L', 'X'};
inline constexpr uint32_t kMaxBundleEntries = 2048;
inline constexpr uint32_t kMaxRelPathBytes = 512;

#pragma pack(push, 1)
struct BundleTrailer {
    char magic[8];
    uint64_t payloadOffset;
    uint64_t payloadSize;
    uint8_t payloadSha256[32];
};

struct BundleEntryHeader {
    uint32_t relPathBytes;
    uint64_t uncompressedSize;
    uint64_t compressedSize;
    uint8_t fileSha256[32];
};
#pragma pack(pop)

static_assert(sizeof(BundleTrailer) == 56, "BundleTrailer must be 56 bytes");
static_assert(sizeof(BundleEntryHeader) == 52, "BundleEntryHeader must be 52 bytes");

} // namespace ttd_bundle
