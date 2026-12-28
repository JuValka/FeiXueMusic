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
            stamps << (min * 60 + sec + ms / 1000.0);
        }
        if (stamps.isEmpty())
            continue;

        QString content = line;
        content.remove(tre);
        content.remove(gre);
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
