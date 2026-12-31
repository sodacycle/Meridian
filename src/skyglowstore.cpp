#include "skyglowstore.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace SkyGlowStore {

using namespace SkyGlow;

namespace {

constexpr quint32 kMark = 0x4d474c31;
constexpr int kVersion = 1;
constexpr int kResultVersion = 2;
constexpr int kMostPoints = 2000;
constexpr qint64 kLargest = 8LL * 1024 * 1024;

QString nameOf(const QByteArray &about) { return QString::fromLatin1(QCryptographicHash::hash(about, QCryptographicHash::Sha1).toHex()); }

QString stampOf(const QFileInfo &info) { return '|' + QString::number(info.size()) + '|' + QString::number(info.lastModified().toMSecsSinceEpoch()); }

QString resultFor(const QString &photo)
{
    const QFileInfo info(photo);
    return resultsFolder() + '/' + nameOf((info.absoluteFilePath() + stampOf(info)).toUtf8()) + QStringLiteral(".glow");
}

QString settingsFor(const QString &photo)
{
    const QFileInfo info(photo);
    return settingsFolder() + '/' + nameOf((info.fileName() + stampOf(info)).toUtf8()) + QStringLiteral(".json");
}

bool write(const QString &path, const QByteArray &bytes)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

template <typename T>
void put(QDataStream &to, const std::vector<T> &values)
{
    to << QByteArray(reinterpret_cast<const char *>(values.data()), qsizetype(values.size() * sizeof(T)));
}

template <typename T>
bool take(QDataStream &from, std::vector<T> &values, size_t wanted)
{
    QByteArray bytes;
    from >> bytes;
    if (from.status() != QDataStream::Ok || size_t(bytes.size()) != wanted * sizeof(T)) return false;
    values.resize(wanted);
    if (wanted) std::copy(bytes.cbegin(), bytes.cend(), reinterpret_cast<char *>(values.data()));
    return true;
}

void put(QDataStream &to, const Area &a)
{
    to << a.id << a.x << a.y << a.r << a.name << quint32(a.outline.size());
    for (const QPointF &p : a.outline) to << p;
}

bool take(QDataStream &from, Area &a)
{
    quint32 count = 0;
    from >> a.id >> a.x >> a.y >> a.r >> a.name >> count;
    if (from.status() != QDataStream::Ok || count > quint32(kMostPoints)) return false;
    a.outline.resize(count);
    for (QPointF &p : a.outline) from >> p;
    return from.status() == QDataStream::Ok;
}

void put(QDataStream &to, const Cells &c)
{
    to << c.width << c.height << c.channels << c.size << c.across << c.down << c.topFirst << c.object
       << c.sky.ok << c.sky.rotationKnown << c.sky.ra << c.sky.dec << c.sky.x << c.sky.y
       << c.sky.cd[0][0] << c.sky.cd[0][1] << c.sky.cd[1][0] << c.sky.cd[1][1];
    put(to, c.good);
    for (int k = 0; k < c.channels; ++k) {
        to << c.noise[k];
        put(to, c.middle[k]);
        put(to, c.average[k]);
        put(to, c.grain[k]);
    }
}

bool take(QDataStream &from, Cells &c)
{
    from >> c.width >> c.height >> c.channels >> c.size >> c.across >> c.down >> c.topFirst >> c.object
         >> c.sky.ok >> c.sky.rotationKnown >> c.sky.ra >> c.sky.dec >> c.sky.x >> c.sky.y
         >> c.sky.cd[0][0] >> c.sky.cd[0][1] >> c.sky.cd[1][0] >> c.sky.cd[1][1];
    if (from.status() != QDataStream::Ok || c.width < 1 || c.height < 1 || (c.channels != 1 && c.channels != 3)
        || c.size < 12 || c.across != c.width / c.size || c.down != c.height / c.size || c.across > 200 || c.down > 200) return false;
    const size_t count = size_t(c.across) * size_t(c.down);
    if (!take(from, c.good, count)) return false;
    for (int k = 0; k < c.channels; ++k) {
        from >> c.noise[k];
        if (!take(from, c.middle[k], count) || !take(from, c.average[k], count) || !take(from, c.grain[k], count)) return false;
    }
    return true;
}

void put(QDataStream &to, const Glow &g)
{
    to << int(g.chosen) << int(g.reason) << int(g.warning) << g.divide << g.step << g.nodesAcross << g.left << g.patchy << g.galaxies << g.latitude;
    for (int c = 0; c < 3; ++c) {
        for (const double part : g.surface[c]) to << part;
        to << g.middle[c] << quint32(g.nodes[c].size());
        put(to, g.nodes[c]);
    }
    to << quint32(g.points.size());
    for (const Spot &p : g.points) to << p.place.id << p.place.x << p.place.y << p.used << p.own;
    to << quint32(g.areas.size());
    for (const Zone &z : g.areas) { put(to, z.place); to << z.own; }
}

bool take(QDataStream &from, Glow &g, const Cells &cells)
{
    int chosen = 0, reason = 0, warning = 0;
    from >> chosen >> reason >> warning >> g.divide >> g.step >> g.nodesAcross >> g.left >> g.patchy >> g.galaxies >> g.latitude;
    if (chosen < int(Mode::Gentle) || chosen > int(Mode::Strong) || reason < 0 || reason > int(Reason::EnoughSky) || warning < 0 || warning > int(Warning::TooFewPoints)) return false;
    g.chosen = Mode(chosen);
    g.reason = Reason(reason);
    g.warning = Warning(warning);
    g.width = cells.width;
    g.height = cells.height;
    for (int c = 0; c < 3; ++c) {
        for (double &part : g.surface[c]) from >> part;
        quint32 count = 0;
        from >> g.middle[c] >> count;
        const bool sheet = c < cells.channels && g.chosen == Mode::Strong && g.nodesAcross > 0;
        if (sheet && g.step != cells.size / 2.0) return false;
        const size_t wanted = sheet ? size_t(std::ceil(cells.width / g.step) + 1) * size_t(std::ceil(cells.height / g.step) + 1) : 0;
        if (count != wanted || (sheet && g.nodesAcross != int(std::ceil(cells.width / g.step)) + 1) || !take(from, g.nodes[c], wanted)) return false;
    }
    quint32 count = 0;
    from >> count;
    if (from.status() != QDataStream::Ok || count > quint32(2 * kMostPoints)) return false;
    g.points.resize(count);
    for (Spot &p : g.points) from >> p.place.id >> p.place.x >> p.place.y >> p.used >> p.own;
    from >> count;
    if (from.status() != QDataStream::Ok || count > quint32(kMostPoints)) return false;
    g.areas.resize(count);
    for (Zone &z : g.areas) {
        if (!take(from, z.place)) return false;
        from >> z.own;
    }
    return from.status() == QDataStream::Ok;
}

void makeRoom(qint64 most)
{
    const QFileInfoList files = QDir(resultsFolder()).entryInfoList({ QStringLiteral("*.glow") }, QDir::Files | QDir::NoSymLinks, QDir::Time | QDir::Reversed);
    qint64 total = 0;
    for (const QFileInfo &file : files) total += file.size();
    for (const QFileInfo &file : files) {
        if (total <= most) return;
        if (QFile::remove(file.absoluteFilePath())) total -= file.size();
    }
}

double share(const QJsonObject &o, const char *key, double usual)
{
    const double v = o.value(QLatin1String(key)).toDouble(usual);
    return std::isfinite(v) ? std::clamp(v, 0.0, 1.0) : usual;
}

}

QString resultsFolder() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/sky-glow"); }

QString settingsFolder() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/sky-glow"); }

std::optional<Kept> find(const QString &photo)
{
    QFile file(resultFor(photo));
    if (file.size() > kLargest || !file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) return std::nullopt;
    const QByteArray bytes = file.readAll();
    QDataStream from(bytes);
    from.setVersion(QDataStream::Qt_6_6);
    quint32 mark = 0;
    int version = 0;
    QByteArray sum, body;
    from >> mark >> version >> sum >> body;
    if (from.status() != QDataStream::Ok || mark != kMark || version != kResultVersion || sum != QCryptographicHash::hash(body, QCryptographicHash::Sha1)) return std::nullopt;
    QDataStream inside(body);
    inside.setVersion(QDataStream::Qt_6_6);
    auto cells = std::make_shared<Cells>();
    if (!take(inside, *cells)) return std::nullopt;
    Kept kept { cells, {}, {} };
    bool more = false;
    inside >> more;
    if (more) {
        auto glow = std::make_shared<Glow>();
        inside >> kept.signature;
        if (take(inside, *glow, *cells)) kept.glow = glow;
    }
    file.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
    return kept;
}

bool keep(const QString &photo, const Kept &kept, qint64 most)
{
    if (!kept.cells || !kept.cells->usable()) return false;
    QByteArray body, bytes;
    QDataStream inside(&body, QIODevice::WriteOnly), to(&bytes, QIODevice::WriteOnly);
    inside.setVersion(QDataStream::Qt_6_6);
    to.setVersion(QDataStream::Qt_6_6);
    put(inside, *kept.cells);
    inside << bool(kept.glow);
    if (kept.glow) { inside << kept.signature; put(inside, *kept.glow); }
    to << kMark << kResultVersion << QCryptographicHash::hash(body, QCryptographicHash::Sha1) << body;
    if (!write(resultFor(photo), bytes)) return false;
    makeRoom(most);
    return true;
}

std::optional<Settings> settings(const QString &photo)
{
    QFile file(settingsFor(photo));
    if (file.size() > kLargest || !file.open(QIODevice::ReadOnly)) return std::nullopt;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    const QJsonObject o = document.object();
    if (!document.isObject() || o.value("version").toInt() != kVersion) return std::nullopt;
    const int mode = o.value("mode").toInt(-1);
    if (mode < 0 || mode > int(Mode::Strong)) return std::nullopt;
    Settings s;
    s.mode = Mode(mode);
    s.count = share(o, "count", s.count);
    s.tolerance = share(o, "tolerance", s.tolerance);
    s.smoothness = share(o, "smoothness", s.smoothness);
    s.amount = share(o, "amount", s.amount);
    s.straight = o.value("straight").toBool();
    s.divide = o.value("divide").toBool();
    s.sameShape = o.value("sameShape").toBool();
    const auto place = [](const QJsonValue &v) { return std::clamp(v.toDouble(), -1.0, 2.0); };
    for (const QJsonValue &v : o.value("points").toArray()) {
        const QJsonArray p = v.toArray();
        if (p.size() == 3 && s.points.size() < kMostPoints) s.points.push_back({ p[0].toInt(), std::clamp(p[1].toDouble(), 0.0, 1.0), std::clamp(p[2].toDouble(), 0.0, 1.0) });
    }
    for (const QJsonValue &v : o.value("removedPoints").toArray()) if (s.removedPoints.size() < 10000) s.removedPoints.push_back(v.toInt());
    for (const QJsonValue &v : o.value("areas").toArray()) {
        const QJsonObject a = v.toObject();
        if (s.areas.size() >= 200) break;
        Area area { a.value("id").toInt(), place(a.value("x")), place(a.value("y")), std::clamp(a.value("r").toDouble(), 0.0, 2.0), {}, {} };
        for (const QJsonValue &w : a.value("outline").toArray()) {
            const QJsonArray p = w.toArray();
            if (p.size() == 2 && area.outline.size() < kMostPoints) area.outline.push_back({ place(p[0]), place(p[1]) });
        }
        s.areas.push_back(area);
    }
    for (const QJsonValue &v : o.value("removedAreas").toArray()) s.removedAreas << v.toString();
    return s;
}

bool keepSettings(const QString &photo, const Settings &s)
{
    QJsonArray points, removed, areas;
    for (const Point &p : s.points) points.append(QJsonArray { p.id, p.x, p.y });
    for (const int id : s.removedPoints) removed.append(id);
    for (const Area &a : s.areas) {
        QJsonArray outline;
        for (const QPointF &p : a.outline) outline.append(QJsonArray { p.x(), p.y() });
        areas.append(QJsonObject { { "id", a.id }, { "x", a.x }, { "y", a.y }, { "r", a.r }, { "outline", outline } });
    }
    const QJsonObject o { { "version", kVersion }, { "mode", int(s.mode) }, { "count", s.count }, { "tolerance", s.tolerance }, { "smoothness", s.smoothness },
                          { "amount", s.amount }, { "straight", s.straight }, { "divide", s.divide }, { "sameShape", s.sameShape },
                          { "points", points }, { "removedPoints", removed }, { "areas", areas }, { "removedAreas", QJsonArray::fromStringList(s.removedAreas) } };
    return write(settingsFor(photo), QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void dropSettings(const QString &photo) { QFile::remove(settingsFor(photo)); }

}
