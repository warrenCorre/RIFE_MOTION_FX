// The frame rate of a clip, read from its MP4 or MOV file, because Resolve does not pass it on (D-019).
#pragma once

#include <istream>

namespace rmfx {

struct MediaRate {
    long long frames;
    double averageFps;  // of all frames; phones record at a slightly uneven rate
};

// Reads only the file's index, not the pictures. False when the file is of another kind, damaged, or has no video.
bool readMediaRate(std::istream& file, MediaRate& rate);

// The rate at which the host runs the clip. For uneven clips that may be a round number or the average; the length of the
// slowed clip, `rangeFrames`, tells them apart. 0 means the length is unknown.
double chooseClipRate(const MediaRate& media, double speedPercent, double timelineFps, double rangeFrames);

}  // namespace rmfx
