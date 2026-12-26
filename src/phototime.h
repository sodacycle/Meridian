#pragma once

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QString>
#include <QTimeZone>

namespace PhotoTime {

inline QDateTime fromUtcText(QString text, Qt::DateFormat format = Qt::ISODate)
{
    text = text.trimmed();
    if (text.size() > 10 && text.at(10) == QLatin1Char(' ')) text[10] = QLatin1Char('T');
    QDateTime when = QDateTime::fromString(text + QLatin1Char('Z'), format);
    if (!when.isValid()) when = QDateTime::fromString(text, format);
    if (!when.isValid()) return {};
    if (when.timeSpec() == Qt::LocalTime) return QDateTime(when.date(), when.time(), QTimeZone::utc());
    return when.toUTC();
}

inline QDateTime fromLocalClock(const QDate &date, const QTime &time)
{
    const QDateTime plain(date, time, QTimeZone::utc());
    if (!plain.isValid()) return {};
    constexpr qint64 kQuarter = 15 * 60;
    const qint64 seconds = plain.toSecsSinceEpoch();
    const qint64 start = seconds - ((seconds % kQuarter) + kQuarter) % kQuarter;
    static thread_local QHash<qint64, qint64> known;
    auto shift = known.constFind(start);
    if (shift == known.cend()) {
        const QDateTime quarter = QDateTime::fromSecsSinceEpoch(start, QTimeZone::utc());
        shift = known.insert(start, QDateTime(quarter.date(), quarter.time()).toSecsSinceEpoch() - start);
    }
    return plain.addSecs(*shift);
}

inline QDateTime inName(const QString &path)
{
    static const QRegularExpression pattern(QStringLiteral("(?<!\\d)(20\\d{6})[-_T]?(\\d{6})(?!\\d)"));
    const auto found = pattern.match(QFileInfo(path).completeBaseName());
    if (!found.hasMatch()) return {};
    const QDate date = QDate::fromString(found.captured(1), QStringLiteral("yyyyMMdd"));
    const QTime time = QTime::fromString(found.captured(2), QStringLiteral("HHmmss"));
    return date.isValid() && time.isValid() ? QDateTime(date, time, QTimeZone::utc()) : QDateTime();
}

}
