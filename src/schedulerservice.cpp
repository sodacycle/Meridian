#include "schedulerservice.h"
#include "catalogservice.h"
#include "objectnames.h"
#include "plannerservice.h"
#include "worldclock.h"

#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace {
constexpr qint64 kMinute = 60000;
constexpr qint64 kHour   = 60 * kMinute;
constexpr qint64 kDay    = 24 * kHour;
constexpr int    kClockStart = 18 * 60;
constexpr int    kMostSaved = 20000;
constexpr qint64 kLatest = 100000LL * kDay;

qint64 floorMinute(double ms) { return static_cast<qint64>(std::floor(ms / kMinute)) * kMinute; }
qint64 ceilMinute(double ms)  { return static_cast<qint64>(std::ceil(ms / kMinute)) * kMinute; }
qint64 nearMinute(double ms)  { return static_cast<qint64>(std::llround(ms / kMinute)) * kMinute; }

qint64 clockMoment(const QDate &date, int minutes)
{
    const int total = kClockStart + minutes;
    const int days  = static_cast<int>(std::floor(total / 1440.0));
    const int rest  = total - days * 1440;
    const QDate day = date.addDays(days);
    const QTime time(rest / 60, rest % 60);
    const qint64 rough = QDateTime(day, time, QTimeZone::utc()).toMSecsSinceEpoch();
    return QDateTime(day, time, WorldClock::zoneAt(rough)).toMSecsSinceEpoch();
}

QDate shownDay(qint64 ms)
{
    return QDateTime::fromMSecsSinceEpoch(ms, WorldClock::zoneAt(ms)).date();
}
}

SchedulerService::SchedulerService(QObject *parent)
    : QObject(parent)
{
    load();
}

void SchedulerService::setPlace(double latitude, double longitude)
{
    if (latitude == m_latitude && longitude == m_longitude) return;
    m_latitude  = latitude;
    m_longitude = longitude;
    emit placeChanged();
}

void SchedulerService::setCatalog(QObject *catalog)
{
    auto *source = qobject_cast<CatalogService *>(catalog);
    if (m_catalog == source) return;
    if (m_catalog) m_catalog->disconnect(this);
    m_catalog = source;
    if (source) connect(source, &CatalogService::catalogLoaded, this, &SchedulerService::readNames);
    readNames();
}

void SchedulerService::readNames()
{
    m_names.clear();
    if (m_catalog && m_catalog->ready()) {
        for (const CatalogEntry &entry : m_catalog->entries()) {
            if (entry.commonName.trimmed().isEmpty()) continue;
            m_names.insert(entry.name, entry.commonName);
            for (const QString &other : m_catalog->otherNames(entry.name)) m_names.insert(other, entry.commonName);
        }
    }
    emit namesChanged();
}

QString SchedulerService::titleOf(const QString &objectName) const
{
    const auto common = m_names.constFind(objectName);
    if (common != m_names.cend()) return ObjectNames::title(objectName, *common);
    return QCoreApplication::translate("ObjectNames", objectName.toUtf8().constData());
}

QString SchedulerService::catalogNameOf(const QString &objectName) const
{
    return m_names.contains(objectName) && titleOf(objectName) != objectName ? objectName : QString();
}

void SchedulerService::toggleObject(const QString &dateStr, const QString &objectName)
{
    if (dateStr.isEmpty() || objectName.isEmpty()) return;
    QStringList &list = m_schedule[dateStr];
    const int idx = list.indexOf(objectName);
    if (idx >= 0) {
        list.removeAt(idx);
        const qint64 midnight = midnightOf(QDate::fromString(dateStr, Qt::ISODate));
        m_blocks.removeIf([&](const Block &block) {
            return block.object == objectName && belongs(block, dateStr, midnight);
        });
    } else {
        list.append(objectName);
    }

    if (list.isEmpty())
        m_schedule.remove(dateStr);

    save();
    emit scheduleChanged();
}

bool SchedulerService::isScheduled(const QString &dateStr, const QString &objectName) const
{
    auto it = m_schedule.constFind(dateStr);
    return it != m_schedule.constEnd() && it->contains(objectName);
}

QStringList SchedulerService::objectsForDate(const QString &dateStr) const
{
    return m_schedule.value(dateStr);
}

int SchedulerService::countForDate(const QString &dateStr) const
{
    return m_schedule.value(dateStr).size();
}

QStringList SchedulerService::plannedForDate(const QString &dateStr) const
{
    QStringList names = m_schedule.value(dateStr);
    if (m_blocks.isEmpty()) return names;
    const qint64 midnight = midnightOf(QDate::fromString(dateStr, Qt::ISODate));
    for (const Block &block : m_blocks)
        if (!names.contains(block.object) && belongs(block, dateStr, midnight))
            names << block.object;
    return names;
}

qint64 SchedulerService::midnightOf(const QDate &date) const
{
    if (!date.isValid()) return 0;
    if (!placed()) return clockMoment(date, 6 * 60);
    const qint64 shift = static_cast<qint64>(m_longitude / 15.0 * kHour);
    const qint64 day   = QDate(1970, 1, 1).daysTo(date) + 1;
    for (const int off : { 0, -1, 1 }) {
        const qint64 midnight = (day + off) * kDay - shift;
        if (shownDay(midnight - 6 * kHour) == date) return midnight;
    }
    return day * kDay - shift;
}

SchedulerService::Night SchedulerService::nightFor(const QString &dateStr) const
{
    Night night;
    const QDate date = QDate::fromString(dateStr, Qt::ISODate);
    if (!date.isValid()) return night;
    night.midnight = midnightOf(date);
    if (!placed()) {
        night.open = true;
        night.from  = night.dusk = clockMoment(date, 0);
        night.until = night.dawn = clockMoment(date, 12 * 60);
        return night;
    }
    const NightTimes sun = PlannerService::nightTimes(m_latitude, m_longitude, night.midnight - 6 * kHour, 0);
    if (!sun.dark) return night;
    night.from  = ceilMinute(sun.sunsetMs);
    night.until = floorMinute(sun.sunriseMs);
    night.dusk  = ceilMinute(sun.duskMs);
    night.dawn  = floorMinute(sun.dawnMs);
    night.open  = night.until > night.from;
    return night;
}

QVariantMap SchedulerService::nightOf(const QString &dateStr) const
{
    const Night night = nightFor(dateStr);
    const auto offset = [](qint64 ms) {
        return WorldClock::zoneAt(ms).offsetFromUtc(QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()));
    };
    return {
        { "open",        night.open },
        { "placed",      placed() },
        { "allDark",     night.open && night.until - night.from >= kDay - 2 * kMinute },
        { "clockChange", night.open && offset(night.from) != offset(night.until) },
        { "fromMs",      static_cast<double>(night.from) },
        { "untilMs",     static_cast<double>(night.until) },
    };
}

QVariantMap SchedulerService::check(const QString &dateStr, double startMs, double endMs) const
{
    const Night night = nightFor(dateStr);
    if (!night.open)
        return { { "ok", false }, { "reason", "noNight" }, { "startMs", 0.0 }, { "endMs", 0.0 } };

    qint64 start = nearMinute(startMs), end = nearMinute(endMs);
    QString reason;
    if (start >= night.until || (start >= night.from && end > night.until)) reason = QStringLiteral("late");
    else if (start < night.from || (end <= start && end < night.from)) reason = QStringLiteral("early");
    else if (end <= start)       reason = QStringLiteral("order");

    if (!reason.isEmpty()) {
        const qint64 length = end > start ? end - start : kHour;
        const qint64 first = std::clamp(start, night.from, night.until), last = std::clamp(end, night.from, night.until);
        if (last > first) {
            start = first;
            end   = last;
        } else {
            start = std::clamp(start, night.from, std::max(night.from, night.until - (end <= start ? kMinute : length)));
            end   = std::min(night.until, start + length);
        }
    }
    return { { "ok", reason.isEmpty() }, { "reason", reason },
             { "startMs", static_cast<double>(start) }, { "endMs", static_cast<double>(end) } };
}

QVariantMap SchedulerService::suggest(const QString &dateStr, double fromMs, double untilMs) const
{
    const Night night = nightFor(dateStr);
    if (!night.open) return { { "ok", false } };

    qint64 from = night.dusk, until = night.dawn;
    if (untilMs > fromMs) {
        const qint64 first = std::max(ceilMinute(fromMs), night.from), last = std::min(floorMinute(untilMs), night.until);
        if (last > first) {
            from  = first;
            until = last;
        }
    }
    const qint64 now = ceilMinute(static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    if (now > from && now < until) from = now;
    if (until <= from) {
        from  = night.from;
        until = night.until;
    }

    const qint64 whole = std::min(kHour, until - from);
    qint64 start = from, end = from + whole, cursor = from, widest = 0;
    const auto offer = [&](qint64 a, qint64 b) {
        if (widest >= whole || b - a <= widest) return;
        widest = b - a;
        start  = a;
        end    = std::min(b, a + whole);
    };
    for (const QVariant &row : timesForDate(dateStr)) {
        const QVariantMap taken = row.toMap();
        if (taken["outside"].toBool()) continue;
        offer(cursor, std::min(until, static_cast<qint64>(taken["startMs"].toDouble())));
        cursor = std::max(cursor, static_cast<qint64>(taken["endMs"].toDouble()));
    }
    offer(cursor, until);
    return { { "ok", true }, { "startMs", static_cast<double>(start) }, { "endMs", static_cast<double>(end) } };
}

QVariantMap SchedulerService::read(const QString &dateStr, const QString &text, double nearMs, bool utc) const
{
    const QVariantMap unread { { "ok", false }, { "reason", "text" }, { "ms", 0.0 } };
    const QDate date = QDate::fromString(dateStr, Qt::ISODate);
    if (!date.isValid()) return unread;

    static const QRegularExpression digits(QStringLiteral("(\\d{1,2})\\s*[:.,h\\x{6642}\\x{65F6}]\\s*(\\d{2})(?!\\d)|(?<!\\d)(\\d{1,2})(\\d{2})(?!\\d)"));
    QString plain;
    for (const QChar c : text.trimmed().toLower())
        plain += c.digitValue() >= 0 ? QChar('0' + c.digitValue()) : c;
    const QRegularExpressionMatch match = digits.match(plain);
    if (!match.hasMatch()) return unread;
    const bool joined = match.capturedStart(1) < 0;
    int hour = match.captured(joined ? 3 : 1).toInt();
    const int minute = match.captured(joined ? 4 : 2).toInt();
    if (hour > 24 || minute > 59 || (hour == 24 && minute > 0)) return unread;
    hour %= 24;

    const QLocale locale;
    const QString am = locale.amText().toLower(), pm = locale.pmText().toLower();
    QString rest = plain;
    rest.remove(match.capturedStart(0), match.capturedLength(0));
    const auto says = [&](const QString &word, const QString &letters) {
        const QString bare = QString(rest).remove(' ').remove('.').remove(QChar(0xA0)).remove(QChar(0x202F));
        return (!word.isEmpty() && rest.contains(word)) || bare == letters || bare == letters.left(1);
    };
    const bool afternoon = says(pm, QStringLiteral("pm"));
    const bool morning   = !afternoon && says(am, QStringLiteral("am"));
    if (!afternoon && !morning && !rest.trimmed().isEmpty() && rest.contains(QRegularExpression(QStringLiteral("[0-9]")))) return unread;

    QList<int> hours { hour };
    if (hour >= 1 && hour <= 12) {
        if (afternoon)    hours = { hour % 12 + 12 };
        else if (morning) hours = { hour % 12 };
        else if (locale.timeFormat(QLocale::ShortFormat).contains(QLatin1String("ap"), Qt::CaseInsensitive))
            hours = { hour % 12, hour % 12 + 12 };
    }

    const Night night = nightFor(dateStr);
    const qint64 centre = nearMinute(static_cast<double>(midnightOf(date)));
    qint64 best = 0, after = 0;
    double bestScore = 0.0;
    int smallest = 2 * 1440;
    constexpr qint64 kQuarter = 15 * kMinute;
    qint64 quarter = -1, shift = 0;
    for (qint64 ms = centre - 13 * kHour; ms <= centre + 13 * kHour; ms += kMinute) {
        if (!utc && ms / kQuarter != quarter) {
            quarter = ms / kQuarter;
            shift = 1000LL * WorldClock::zoneAt(ms).offsetFromUtc(QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()));
        }
        const int shown = static_cast<int>((ms + shift) / kMinute % 1440);
        for (const int wanted : hours) {
            const int gap = (shown - (wanted * 60 + minute) + 1440) % 1440;
            if (gap < smallest) {
                smallest = gap;
                after = ms;
            }
            if (gap != 0) continue;
            const bool inside = night.open && ms >= night.from && ms <= night.until;
            const double score = std::abs(static_cast<double>(ms) - nearMs) + (inside ? 0.0 : 10.0 * kDay);
            if (best == 0 || score < bestScore) {
                best = ms;
                bestScore = score;
            }
        }
    }
    if (best != 0) return { { "ok", true }, { "reason", "" }, { "ms", static_cast<double>(best) } };
    return { { "ok", false }, { "reason", "skipped" }, { "ms", static_cast<double>(after) } };
}

SchedulerService::Span SchedulerService::spanOf(const Block &block)
{
    if (block.end > block.start) return { block.start, block.end };
    const QDate date = QDate::fromString(block.date, Qt::ISODate);
    const qint64 start = clockMoment(date, block.clockStart);
    return { start, std::max(start + kMinute, clockMoment(date, block.clockEnd)) };
}

bool SchedulerService::belongs(const Block &block, const QString &dateStr, qint64 midnight) const
{
    if (block.end <= block.start) return block.date == dateStr;
    const qint64 middle = block.start + (block.end - block.start) / 2;
    return middle >= midnight - kDay / 2 && middle < midnight + kDay / 2;
}

QString SchedulerService::dateOf(const Block &block) const
{
    if (block.end <= block.start) return block.date;
    const QDate rough = shownDay(block.start);
    for (const int off : { 0, -1, 1 }) {
        const QString date = rough.addDays(off).toString(Qt::ISODate);
        if (belongs(block, date, midnightOf(rough.addDays(off)))) return date;
    }
    return block.date;
}

QVariantList SchedulerService::timesForDate(const QString &dateStr) const
{
    struct Row { const Block *block; Span saved; Span shown; bool outside; };
    QList<Row> rows;
    if (m_blocks.isEmpty()) return {};
    const Night night = nightFor(dateStr);
    for (const Block &block : m_blocks) {
        if (!belongs(block, dateStr, night.midnight)) continue;
        const Span saved = spanOf(block);
        const Span shown { std::max(saved.start, night.from), std::min(saved.end, night.until) };
        const bool outside = !night.open || shown.end <= shown.start;
        rows.append({ &block, saved, outside ? saved : shown, outside });
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        return a.shown.start != b.shown.start ? a.shown.start < b.shown.start : a.shown.end < b.shown.end;
    });

    QVariantList out;
    for (const Row &row : rows) {
        QStringList clashes;
        for (const Row &other : rows)
            if (&other != &row && !row.outside && !other.outside && other.shown.start < row.shown.end
                    && row.shown.start < other.shown.end && !clashes.contains(other.block->object))
                clashes << other.block->object;
        out.append(QVariantMap {
            { "id",           row.block->id },
            { "object",       row.block->object },
            { "startMs",      static_cast<double>(row.shown.start) },
            { "endMs",        static_cast<double>(row.shown.end) },
            { "savedStartMs", static_cast<double>(row.saved.start) },
            { "savedEndMs",   static_cast<double>(row.saved.end) },
            { "trimmed",      !row.outside && (row.shown.start != row.saved.start || row.shown.end != row.saved.end) },
            { "outside",      row.outside },
            { "clashes",      clashes },
        });
    }
    return out;
}

int SchedulerService::addTime(const QString &dateStr, const QString &objectName, double startMs, double endMs)
{
    if (objectName.isEmpty() || !check(dateStr, startMs, endMs)["ok"].toBool()) return 0;
    Block block;
    block.id     = m_nextId++;
    block.object = objectName;
    block.date   = dateStr;
    block.start  = nearMinute(startMs);
    block.end    = nearMinute(endMs);
    m_blocks.append(block);
    QStringList &list = m_schedule[dateStr];
    if (!list.contains(objectName)) list.append(objectName);
    save();
    emit scheduleChanged();
    return block.id;
}

bool SchedulerService::changeTime(int id, double startMs, double endMs)
{
    for (Block &block : m_blocks) {
        if (block.id != id) continue;
        const QString date = dateOf(block);
        if (!check(date, startMs, endMs)["ok"].toBool()) return false;
        const qint64 start = nearMinute(startMs), end = nearMinute(endMs);
        if (block.start == start && block.end == end) return true;
        block.date  = date;
        block.start = start;
        block.end   = end;
        save();
        emit scheduleChanged();
        return true;
    }
    return false;
}

void SchedulerService::removeTime(int id)
{
    if (m_blocks.removeIf([id](const Block &block) { return block.id == id; }) == 0) return;
    save();
    emit scheduleChanged();
}

void SchedulerService::load()
{
    QSettings s;
    const int n = std::min(s.beginReadArray("scheduler"), kMostSaved);
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        const QString date    = s.value("date").toString();
        const QStringList objs = s.value("objects").toStringList();
        if (!date.isEmpty() && !objs.isEmpty())
            m_schedule[date] = objs;
    }
    s.endArray();

    const int bn = std::min(s.beginReadArray("scheduler_blocks"), kMostSaved);
    for (int i = 0; i < bn; ++i) {
        s.setArrayIndex(i);
        Block block;
        block.object     = s.value("object").toString();
        block.date       = s.value("date").toString();
        block.clockStart = s.value("start").toInt();
        block.clockEnd   = s.value("end").toInt();
        block.start      = s.value("startMs").toLongLong();
        block.end        = s.value("endMs").toLongLong();
        if (block.object.isEmpty() || !QDate::fromString(block.date, Qt::ISODate).isValid()
                || std::abs(double(block.clockStart)) > 2880 || std::abs(double(block.clockEnd)) > 2880
                || block.start < 0 || block.end < 0 || block.end > kLatest
                || (block.end <= block.start && block.clockEnd <= block.clockStart))
            continue;
        block.id = m_nextId++;
        m_blocks.append(block);
    }
    s.endArray();
}

void SchedulerService::save() const
{
    QSettings s;
    s.beginWriteArray("scheduler");
    int i = 0;
    for (auto it = m_schedule.constBegin(); it != m_schedule.constEnd(); ++it) {
        s.setArrayIndex(i++);
        s.setValue("date",    it.key());
        s.setValue("objects", it.value());
    }
    s.endArray();

    s.remove("scheduler_blocks");
    s.beginWriteArray("scheduler_blocks");
    int bi = 0;
    for (const Block &block : m_blocks) {
        s.setArrayIndex(bi++);
        int first = block.clockStart, last = block.clockEnd;
        if (block.end > block.start) {
            const qint64 base = clockMoment(QDate::fromString(block.date, Qt::ISODate), 0);
            first = static_cast<int>((block.start - base) / kMinute);
            last  = static_cast<int>((block.end - base) / kMinute);
            s.setValue("startMs", block.start);
            s.setValue("endMs",   block.end);
        }
        s.setValue("date",   block.date);
        s.setValue("object", block.object);
        s.setValue("start",  first);
        s.setValue("end",    last);
    }
    s.endArray();
}
