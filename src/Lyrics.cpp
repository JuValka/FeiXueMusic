#include "Lyrics.h"

#include <QRegularExpression>
#include <QVariantMap>
#include <algorithm>

namespace {

const QRegularExpression &timeRe()
{
    // [mm:ss] / [mm:ss.xx] / [mm:ss,xxx]，分钟最多三位
    static const QRegularExpression re(QStringLiteral("\\[(\\d{1,3}):(\\d{2})(?:[.,](\\d{1,3}))?\\]"));
    return re;
}

const QRegularExpression &offsetRe()
{
    // [offset:-500]：LRC 惯例，正值表示歌词应比音频更早出现
    static const QRegularExpression re(QStringLiteral("\\[offset:\\s*(-?\\d+)\\s*\\]"),
                                       QRegularExpression::CaseInsensitiveOption);
    return re;
}

const QRegularExpression &tagRe()
{
    // [ti:] [ar:] [al:] [by:] [offset:] 等元信息标签
    static const QRegularExpression re(QStringLiteral("\\[[a-zA-Z]+:[^\\]]*\\]"));
    return re;
}

} // namespace

namespace Lyrics {

QVariantList parseLrc(const QString &text)
{
    QVariantList out;
    if (text.isEmpty())
        return out;

    const auto &tre = timeRe();
    const auto &gre = tagRe();

    /* 整体时间偏移：上游不少歌词带 [offset:xxx]（毫秒），不处理就会整篇错位 */
    double offsetSec = 0.0;
    const QRegularExpressionMatch offMatch = offsetRe().match(text);
    if (offMatch.hasMatch())
        offsetSec = offMatch.captured(1).toDouble() / 1000.0;
    const QStringList rawLines = text.split(QLatin1Char('\n'));

    for (const QString &line : rawLines) {
        QRegularExpressionMatchIterator it = tre.globalMatch(line);
        QList<double> stamps;
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const int min = m.captured(1).toInt();
            const int sec = m.captured(2).toInt();
            QString frac = m.captured(3);
            double ms = 0.0;
            if (!frac.isEmpty()) {
                if (frac.size() == 1)
                    frac += QStringLiteral("00");
                else if (frac.size() == 2)
                    frac += QLatin1Char('0');
                ms = frac.left(3).toInt();
            }
            stamps << (min * 60 + sec + ms / 1000.0 - offsetSec);
        }
        if (stamps.isEmpty())
            continue;

        QString content = line;
        content.remove(tre);
        content.remove(gre);
        content.remove(offsetRe());
        content = content.trimmed();
        if (content.isEmpty())
            continue;

        for (double t : stamps) {
            QVariantMap m;
            m.insert(QStringLiteral("time"), t);
            m.insert(QStringLiteral("text"), content);
            out.append(m);
        }
    }

    /* 偏移后可能出现负时间（offset 过大），夹到 0 保证第一条能被高亮 */
    for (int i = 0; i < out.size(); ++i) {
        QVariantMap m = out.at(i).toMap();
        if (m.value(QStringLiteral("time")).toDouble() < 0.0) {
            m.insert(QStringLiteral("time"), 0.0);
            out[i] = m;
        }
    }

    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("time")).toDouble()
               < b.toMap().value(QStringLiteral("time")).toDouble();
    });
    return out;
}

int indexForTime(const QVariantList &lines, double seconds)
{
    int idx = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const double t = lines.at(i).toMap().value(QStringLiteral("time")).toDouble();
        if (seconds + 0.15 >= t)
            idx = i;
        else
            break;
    }
    return idx;
}

} // namespace Lyrics
