#pragma once

#include <QString>
#include <QVariantList>

/** LRC 歌词解析（与 js/lyrics.js 的 parseLyricText 行为一致） */
namespace Lyrics {

/** 返回 [{ time: double(秒), text: QString }...]，按时间升序 */
QVariantList parseLrc(const QString &text);

/** 当前播放时间对应的行下标，找不到返回 -1 */
int indexForTime(const QVariantList &lines, double seconds);

} // namespace Lyrics
