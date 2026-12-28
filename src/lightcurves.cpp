#include "lightcurves.h"
#include "exportservice.h"
#include "pathrules.h"
#include "workers.h"
#include "worldclock.h"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLocale>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

using namespace LightCurve;

namespace {

constexpr double kSamePlace = 60.0 / 3600.0;

bool samePlace(double ra, double dec, const Row &row)
{
    if (!std::isfinite(ra) || !std::isfinite(dec) || !std::isfinite(row.ra) || !std::isfinite(row.dec)) return true;
    double apart = std::fmod(std::abs(ra - row.ra), 360.0);
    if (apart > 180.0) apart = 360.0 - apart;
    return std::hypot(apart * std::cos(dec * 3.14159265358979 / 180.0), dec - row.dec) < kSamePlace;
}

const LightCurves::Night *nightIn(const LightCurves::Star &star, const QString &date)
{
    for (const LightCurves::Night &night : star.nights)
        if (night.date == date) return &night;
    return nullptr;
}

}

LightCurves::LightCurves(QObject *parent) : QObject(parent), m_shelf(new Shelf) {}

LightCurves::~LightCurves()
{
    m_stop.storeRelaxed(1);
    m_job.waitForFinished();
}

void LightCurves::setFiles(const QStringList &files)
{
    m_files = files;
    if (m_reading) {
        m_again = true;
        m_stop.storeRelaxed(1);
        return;
    }
    start();
}

void LightCurves::start()
{
    m_again = false;
    m_stop.storeRelaxed(0);
    m_reading = true;
    emit readingChanged();
    auto *watcher = new QFutureWatcher<Found>(this);
    connect(watcher, &QFutureWatcher<Found>::finished, this, [this, watcher] {
        Found found = watcher->result();
        watcher->deleteLater();
        if (m_again) { start(); return; }
        m_found = std::move(found);
        m_reading = false;
        emit changed();
        emit readingChanged();
    });
    m_job = QtConcurrent::run(&Workers::jobs(), [this, files = m_files, shelf = m_shelf, zones = WorldClock::zoneReader(), limits = m_limits] { return gather(files, *shelf, zones, limits, m_stop); });
    watcher->setFuture(m_job);
}

LightCurves::Found LightCurves::gather(const QStringList &files, Shelf &shelf, const Zones &zones, const Limits &limits, const QAtomicInt &stop)
{
    Found out;
    Shelf kept;
    struct Growing { QSharedPointer<Star> star; double ra = kUnknown, dec = kUnknown; QSet<qint64> times; };
    QHash<QString, QList<Growing>> byName;
    QStringList order;

    for (const QString &path : files) {
        if (stop.loadRelaxed()) { out.stopped = true; return out; }
        const QFileInfo info(path);
        if (!info.isFile()) continue;
        Kept entry { info.size(), info.lastModified(), {} };
        if (const auto before = shelf.constFind(path); before != shelf.cend() && before->size == entry.size && before->time == entry.time)
            entry.contents = before->contents;
        else
            entry.contents = read(path, &stop);
        if (stop.loadRelaxed()) { out.stopped = true; return out; }
        kept.insert(path, entry);

        const Contents &contents = entry.contents;
        if (contents.kind == Contents::Kind::WholePhoto) ++out.photoLists;
        if (contents.kind == Contents::Kind::Unreadable || contents.kind == Contents::Kind::TooBig
            || (contents.kind == Contents::Kind::Log && contents.rows.isEmpty() && contents.unusable > 0))
            out.unreadable << path;
        if (contents.kind != Contents::Kind::Log) continue;

        for (const Row &row : contents.rows) {
            const QString name = row.name.isEmpty() ? info.completeBaseName() : row.name;
            QList<Growing> &same = byName[name.toCaseFolded()];
            auto mine = std::find_if(same.begin(), same.end(), [&](const Growing &one) { return samePlace(one.ra, one.dec, row); });
            if (mine == same.end()) {
                Growing fresh;
                fresh.star.reset(new Star);
                fresh.star->name = same.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name).arg(same.size() + 1);
                fresh.star->key = QStringLiteral("%1|%2").arg(name.toCaseFolded()).arg(same.size());
                same << fresh;
                mine = same.end() - 1;
                out.stars << mine->star;
            }
            if (!std::isfinite(mine->ra) || !std::isfinite(mine->dec)) { mine->ra = row.ra; mine->dec = row.dec; }
            mine->star->variable |= row.variable;
            mine->star->reference |= row.reference;
            const qint64 time = std::llround(row.point.jd * 864000.0);
            if (mine->times.contains(time)) { ++mine->star->repeated; continue; }
            mine->times.insert(time);
            mine->star->points << row.point;
        }
    }
    shelf = kept;
    for (const auto &star : std::as_const(out.stars)) divide(*star, zones, limits);
    std::stable_sort(out.stars.begin(), out.stars.end(), [](const auto &a, const auto &b) { return a->points.last().jd > b->points.last().jd; });
    return out;
}

void LightCurves::divide(Star &star, const Zones &zones, const Limits &limits)
{
    std::sort(star.points.begin(), star.points.end(), [](const Point &a, const Point &b) { return a.jd < b.jd; });
    star.nights.clear();
    for (const Point &point : std::as_const(star.points)) {
        const qint64 ms = msOf(point.jd);
        const QString date = QDateTime::fromMSecsSinceEpoch(ms, zones(ms)).addSecs(-12 * 3600).date().toString(Qt::ISODate);
        if (star.nights.isEmpty() || star.nights.last().date != date) star.nights << Night { date, {}, {} };
        star.nights.last().points << point;
    }
    for (Night &night : star.nights) night.verdict = judge(night.points, limits);
}

void LightCurves::retranslate()
{
    if (m_reading) m_again = true;
    const Zones zones = WorldClock::zoneReader();
    for (auto &star : m_found.stars) {
        QSharedPointer<Star> fresh(new Star(*star));
        divide(*fresh, zones, m_limits);
        star = fresh;
    }
    emit changed();
}

QSharedPointer<const LightCurves::Star> LightCurves::star(const QString &key) const
{
    for (const auto &star : m_found.stars)
        if (star->key == key) return star;
    return {};
}

QVariantList LightCurves::stars() const
{
    QVariantList out;
    for (const auto &star : m_found.stars)
        out << QVariantMap { { "key", star->key }, { "name", star->name }, { "nights", int(star->nights.size()) }, { "points", int(star->points.size()) },
                             { "last", dateText(star->nights.last().date) }, { "variable", star->variable }, { "reference", star->reference } };
    return out;
}

QVariantList LightCurves::nights(const QString &key) const
{
    QVariantList out;
    if (const auto found = star(key))
        for (auto night = found->nights.crbegin(); night != found->nights.crend(); ++night)
            out << QVariantMap { { "date", night->date }, { "text", dateText(night->date) }, { "points", int(night->points.size()) } };
    return out;
}

int LightCurves::weakPoints(const QString &key, const QString &night) const
{
    const auto found = star(key);
    if (!found) return 0;
    const QList<Point> &points = pointsIn(*found, night);
    return int(std::count_if(points.cbegin(), points.cend(), [this](const Point &point) { return weakness(point, m_limits) != Weakness::None; }));
}

bool LightCurves::levelsDiffer(const QString &key) const
{
    const auto found = star(key);
    if (!found || found->nights.size() < 2) return false;
    double least = 100.0, most = -100.0, noise = 0.0;
    for (const Night &night : found->nights) {
        QList<double> values;
        for (const Point &point : night.points)
            if (weakness(point, m_limits) == Weakness::None) values << point.magnitude;
        if (values.size() < 3) continue;
        const double level = median(values);
        least = std::min(least, level);
        most = std::max(most, level);
        noise = std::max(noise, night.verdict.noise);
    }
    return most - least > std::max(0.05, 3.0 * noise);
}

QString LightCurves::summary(const QString &key, const QString &date) const
{
    const auto found = star(key);
    if (!found) return {};
    const Night *night = date.isEmpty() ? (found->nights.size() == 1 ? &found->nights.first() : nullptr) : nightIn(*found, date);
    using Shape = Verdict::Shape;
    if (!night) {
        const int all = int(found->nights.size());
        const int moved = int(std::count_if(found->nights.cbegin(), found->nights.cend(), [](const Night &one) { return one.verdict.shape > Shape::Steady; }));
        const bool any = std::any_of(found->nights.cbegin(), found->nights.cend(), [](const Night &one) { return one.verdict.shape != Shape::TooFew; });
        if (!any) return tr("There are too few good measurements to say whether the brightness changed. About 15 minutes without a break is the least.");
        if (moved == 0) return tr("No clear change within any of the %1 nights.").arg(all);
        if (moved == all) return tr("The brightness changed clearly within each of the %1 nights. Choose a night to read more.").arg(all);
        return moved == 1 ? tr("The brightness changed clearly within 1 of the %1 nights. Choose a night to read more.").arg(all)
                          : tr("The brightness changed clearly within %1 of the %2 nights. Choose a night to read more.").arg(moved).arg(all);
    }
    const QString from = timeText(night->points.first().jd), to = timeText(night->points.last().jd);
    const QString size = QLocale().toString(night->verdict.size, 'f', 2);
    switch (night->verdict.shape) {
    case Shape::TooFew:
        return tr("There are too few good measurements to say whether the brightness changed. About 15 minutes without a break is the least.");
    case Shape::Steady:
        return tr("No clear change between %1 and %2. The differences are not larger than the measuring error.").arg(from, to);
    case Shape::Fainter:
        return tr("Between %1 and %2 this star became fainter by about %3 magnitudes.").arg(from, to, size);
    case Shape::Brighter:
        return tr("Between %1 and %2 this star became brighter by about %3 magnitudes.").arg(from, to, size);
    case Shape::Dip:
        return tr("Between %1 and %2 this star became fainter by about %3 magnitudes and then brighter again.").arg(from, to, size);
    case Shape::Peak:
        return tr("Between %1 and %2 this star became brighter by about %3 magnitudes and then fainter again.").arg(from, to, size);
    case Shape::UpAndDown:
        return tr("Between %1 and %2 this star became fainter and brighter several times, by up to about %3 magnitudes.").arg(from, to, size);
    }
    return {};
}

const QList<Point> &LightCurves::pointsIn(const Star &star, const QString &night)
{
    const Night *only = night.isEmpty() ? nullptr : nightIn(star, night);
    return only ? only->points : star.points;
}

void LightCurves::setLimits(double signal, double error)
{
    const Limits limits { signal, error > 0.0 ? error : std::numeric_limits<double>::infinity() };
    if (limits == m_limits) return;
    m_limits = limits;
    if (m_reading) m_again = true;
    for (auto &star : m_found.stars) {
        QSharedPointer<Star> fresh(new Star(*star));
        for (Night &night : fresh->nights) night.verdict = judge(night.points, m_limits);
        star = fresh;
    }
    if (hasStars()) emit changed();
}

int LightCurves::pointCount(const QString &key, const QString &night) const
{
    const auto found = star(key);
    return found ? int(pointsIn(*found, night).size()) : 0;
}

QVariantMap LightCurves::row(const QString &key, const QString &night, int index) const
{
    const auto found = star(key);
    if (!found) return {};
    const QList<Point> &points = pointsIn(*found, night);
    if (index < 0 || index >= points.size()) return {};
    const Point &point = points.at(index);
    const QLocale locale;
    const qint64 ms = msOf(point.jd);
    const QDateTime when = QDateTime::fromMSecsSinceEpoch(ms, WorldClock::zoneAt(ms));
    const auto number = [&](double value, int places) { return std::isfinite(value) ? locale.toString(value, 'f', places) : QStringLiteral("\u2013"); };
    return { { "date", locale.toString(when.date(), QLocale::ShortFormat) }, { "time", when.time().toString(QStringLiteral("HH:mm:ss")) },
             { "magnitude", number(point.magnitude, 3) }, { "error", number(point.error, 3) }, { "signal", number(point.signal, 0) },
             { "weak", weakness(point, m_limits) != Weakness::None } };
}

QString LightCurves::tableText(const QString &key, const QString &night) const
{
    const auto found = star(key);
    if (!found) return {};
    QString text = ExportService::csvRow({ "Star", "Start UTC", "Start JD", "Magnitude", "Error", "Signal to noise", "X", "Y", "Less reliable" });
    const auto number = [](double value, int places) { return std::isfinite(value) ? QString::number(value, 'f', places) : QString(); };
    for (const Point &point : pointsIn(*found, night))
        text += ExportService::csvRow({ found->name, QDateTime::fromMSecsSinceEpoch(msOf(point.jd), QTimeZone::utc()).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                                        number(point.jd, 6), number(point.magnitude, 4), number(point.error, 4), number(point.signal, 1), number(point.x, 2), number(point.y, 2),
                                        weakness(point, m_limits) == Weakness::None ? "no" : "yes" });
    return text;
}

QString LightCurves::vstarText(const QString &key, const QString &night) const
{
    const auto found = star(key);
    if (!found) return {};
    QString text = QStringLiteral("# %1\n# Measured by the Seestar app, saved by Meridian\n# Julian date at the start of the exposure, magnitude, error\n").arg(found->name.simplified());
    int left = 0;
    for (const Point &point : pointsIn(*found, night)) {
        if (weakness(point, m_limits) != Weakness::None) { ++left; continue; }
        text += QString::number(point.jd, 'f', 6) + ' ' + QString::number(point.magnitude, 'f', 4);
        if (std::isfinite(point.error)) text += ' ' + QString::number(point.error, 'f', 4);
        text += '\n';
    }
    if (left > 0) text += QStringLiteral("# %1 less reliable measurements left out\n").arg(left);
    return text;
}

bool LightCurves::onTelescope(const QString &path) const
{
    return PathRules::inside(path, m_telescope);
}

QString LightCurves::savedText(bool written, const QString &path) const
{
    if (onTelescope(path)) return tr("Nothing can be saved on the telescope. Choose a folder on this computer.");
    return written ? tr("Saved: %1").arg(QDir::toNativeSeparators(path))
                   : tr("It could not be saved. Check that the drive is connected and has enough free space.");
}

QString LightCurves::askWhere(const QString &title, const QString &key, const QString &night, const QString &ending, const QString &filter) const
{
    const auto found = star(key);
    if (!found) return {};
    QString folder = QSettings().value("lightcurves/folder").toString();
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (folder.isEmpty()) folder = QDir::homePath();
    QString name;
    for (const QChar c : found->name) name += c.isLetterOrNumber() || QStringLiteral(" -_+().").contains(c) ? c : QChar('_');
    name = name.simplified();
    while (name.startsWith('.')) name.remove(0, 1);
    if (name.isEmpty()) name = QStringLiteral("star");
    const QString dates = !night.isEmpty() ? night : found->nights.size() == 1 ? found->nights.first().date : QString();
    if (!dates.isEmpty()) name += ' ' + dates;
    QString path = QFileDialog::getSaveFileName(nullptr, title, QDir(folder).filePath(name + ending), filter);
    if (path.isEmpty()) return {};
    if (!path.endsWith(ending, Qt::CaseInsensitive)) {
        const QString stem = path;
        path = stem + ending;
        for (int copy = 2; QFileInfo::exists(path); ++copy) path = QStringLiteral("%1 %2%3").arg(stem).arg(copy).arg(ending);
    }
    if (!onTelescope(path)) QSettings().setValue("lightcurves/folder", QFileInfo(path).absolutePath());
    return path;
}

QString LightCurves::write(const QString &path, const QString &kind, const QString &key, const QString &night) const
{
    if (!star(key)) return {};
    if (m_files.contains(QFileInfo(path).absoluteFilePath())) return tr("That is one of your measurement files. Choose another name.");
    return savedText(!onTelescope(path) && ExportService::writeText(path, kind == QLatin1String("vstar") ? vstarText(key, night) : tableText(key, night)), path);
}

QString LightCurves::chooseAndWrite(const QString &kind, const QString &key, const QString &night)
{
    const bool vstar = kind == QLatin1String("vstar");
    const QString path = vstar ? askWhere(tr("Save for VStar"), key, night, QStringLiteral(".txt"), tr("Text for VStar (*.txt)"))
                               : askWhere(tr("Save the table"), key, night, QStringLiteral(".csv"), tr("Table for a spreadsheet (*.csv)"));
    return path.isEmpty() ? QString() : write(path, kind, key, night);
}

qint64 LightCurves::msOf(double jd)
{
    return std::llround((jd - 2440587.5) * 86400000.0);
}

QString LightCurves::dateText(const QString &night, bool withYear)
{
    const QDate date = QDate::fromString(night, Qt::ISODate);
    const QLocale locale;
    return locale.toString(date, withYear ? tr("d MMM yyyy", "Date pattern: d is the day, MMM the short month name, yyyy the year")
                                          : tr("d MMM", "Date pattern without the year: d is the day, MMM the short month name"));
}

QString LightCurves::timeText(double jd)
{
    const qint64 ms = std::llround(msOf(jd) / 60000.0) * 60000;
    return QLocale().toString(QDateTime::fromMSecsSinceEpoch(ms, WorldClock::zoneAt(ms)).time(), QLocale::ShortFormat);
}
