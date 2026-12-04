#pragma once
#include <QString>

namespace Video
{
// Checks of the player without a screen: sample media in many codecs made in
// `folder` with ffmpeg (H.264, HEVC with 5.1 and two sound tracks, subtitles
// and chapters, VP9, AV1, MPEG-2, MP3, FLAC), then opening, seeking, frame
// steps both ways, A–B loops, tracks, subtitles beside the video and added
// later, saved frames and clips, thumbnails, black-bar finding, the folder as
// a playlist, the picture settings, and the walls (a local playlist that
// points at the web isn't followed). Returns 0 when everything passed.
int runSelfTest(const QString &folder);
}
