#include "worldclock.h"

#include <QDateTime>
#include <QLocale>
#include <QSettings>
#include <cmath>

namespace {
constexpr double kFarHours = 3.5;
const QString kComputer = QStringLiteral("computer");
}

QPointer<WorldClock> WorldClock::s_active;
QHash<QString, QString> WorldClock::s_nights;

WorldClock::WorldClock(QObject *parent)
    : QObject(parent)
    , m_choice(QSettings().value(QStringLiteral("app/timeZone")).toString())
    , m_zone(chosenZone(m_choice))
{
    s_active = this;
    s_nights.clear();
}

void WorldClock::setChoice(const QString &choice)
{
    if (m_choice == choice) return;
    m_choice = choice;
    m_zone = chosenZone(choice);
    s_nights.clear();
    QSettings().setValue(QStringLiteral("app/timeZone"), choice);
    emit changed();
}

void WorldClock::setPlace(double latitude, double longitude)
{
    const bool placed = latitude != 0.0 || longitude != 0.0;
    if (placed == m_placed && longitude == m_longitude) return;
    m_placed = placed;
    m_longitude = longitude;
    s_nights.clear();
    emit changed();
}

QStringList WorldClock::zones() const
{
    QStringList names;
    const auto ids = QTimeZone::availableTimeZoneIds();
    for (const QByteArray &id : ids) {
        const QString name = QString::fromLatin1(id);
        if (name.contains('/') && !name.startsWith(QLatin1String("Etc/")) && !name.startsWith(QLatin1String("SystemV/"))
                && !name.startsWith(QLatin1String("US/")) && !name.startsWith(QLatin1String("posix")))
            names << name;
    }
    names.sort();
    return names;
}

QTimeZone WorldClock::chosenZone(const QString &choice)
{
    return choice.isEmpty() || choice == kComputer ? QTimeZone() : QTimeZone(choice.toLatin1());
}

QTimeZone WorldClock::zoneFor(const QString &choice, bool placed, double longitude,
                              const QTimeZone &computer, qint64 ms)
{
    if (const QTimeZone chosen = chosenZone(choice); chosen.isValid()) return chosen;
    if (choice == kComputer || !placed) return computer;
    const double here = computer.standardTimeOffset(QDateTime::fromMSecsSinceEpoch(ms)) / 3600.0;
    double apart = std::fmod(longitude / 15.0 - here + 36.0, 24.0) - 12.0;
    if (std::abs(apart) <= kFarHours) return computer;
    return QTimeZone(static_cast<int>(std::lround(longitude / 15.0)) * 3600);
}

QTimeZone WorldClock::zoneAt(qint64 ms)
{
    if (s_active && s_active->m_zone.isValid()) return s_active->m_zone;
    const QTimeZone computer = QTimeZone::systemTimeZone();
    return s_active ? zoneFor(s_active->m_choice, s_active->m_placed, s_active->m_longitude, computer, ms) : computer;
}

std::function<QTimeZone(qint64)> WorldClock::zoneReader()
{
    const QTimeZone computer = QTimeZone::systemTimeZone();
    if (!s_active) return [computer](qint64) { return computer; };
    if (s_active->m_zone.isValid()) return [zone = s_active->m_zone](qint64) { return zone; };
    return [computer, choice = s_active->m_choice, placed = s_active->m_placed, longitude = s_active->m_longitude](qint64 ms) {
        return zoneFor(choice, placed, longitude, computer, ms);
    };
}

QString WorldClock::nightOf(const QString &utc)
{
    const QString key = utc.left(15);
    if (key.size() < 13) return {};
    if (const auto known = s_nights.constFind(key); known != s_nights.cend()) return *known;
    const QDateTime when(QDate::fromString(key.left(10), Qt::ISODate), QTime(key.mid(11, 2).toInt(), key.mid(14, 1).toInt() * 10), QTimeZone::utc());
    if (!when.isValid()) return {};
    const QString night = when.toTimeZone(zoneAt(when.toMSecsSinceEpoch())).addSecs(-12 * 3600).date().toString(Qt::ISODate);
    s_nights.insert(key, night);
    return night;
}

bool WorldClock::estimated() const
{
    if (!m_choice.isEmpty() || !m_placed) return false;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    return zoneAt(now) != QTimeZone::systemTimeZone();
}

QString WorldClock::label() const
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const int minutes = zoneAt(now.toMSecsSinceEpoch()).offsetFromUtc(now) / 60;
    if (minutes == 0) return QStringLiteral("UTC");
    QString text = QStringLiteral("UTC") + (minutes < 0 ? QChar(0x2212) : QChar('+')) + QString::number(std::abs(minutes) / 60);
    if (minutes % 60) text += ':' + QString::number(std::abs(minutes) % 60).rightJustified(2, '0');
    return text;
}

QString WorldClock::time(double ms, bool utc) const
{
    if (!(ms > 0.0 && ms < 8.64e15)) return QString(QChar(0x2014));
    const qint64 rounded = std::llround(ms / 60000.0) * 60000;
    if (utc)
        return QDateTime::fromMSecsSinceEpoch(rounded, QTimeZone::utc()).time().toString(QStringLiteral("HH:mm"));
    return QLocale().toString(QDateTime::fromMSecsSinceEpoch(rounded, zoneAt(rounded)).time(), QLocale::ShortFormat);
}

QString WorldClock::day(double ms) const
{
    const qint64 at = static_cast<qint64>(ms);
    return QDateTime::fromMSecsSinceEpoch(at, zoneAt(at)).date().toString(Qt::ISODate);
}
