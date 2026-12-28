#include "objectorder.h"
#include "language.h"
#include "movingobjectsmodel.h"
#include "photogallerymodel.h"
#include "plannerservice.h"

#include <QDateTime>
#include <QLocale>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kUnknownMag = 99.0;
constexpr double kLowestAlt  = 15.0;
constexpr double kSunMag     = -26.7;
constexpr double kMessier    = 1000.0;
constexpr double kNamed      = 2000.0;
constexpr double kListed     = 3000.0;
constexpr double kHidden     = -90.0;
constexpr qint64 kHourMs     = 3600000;

const char *const kBestKnown[] = {
    "MOON", "SUN", "SATURN", "JUPITER", "MARS", "VENUS", "MERCURY", "URANUS", "NEPTUNE",
    "M31", "M42", "M45", "M51", "M13", "M1", "M16", "M57", "M104", "M33", "IC434", "M8", "M27", "NGC7000", "M81", "M82",
    "M101", "M20", "M17", "NGC2237", "NGC2244", "NGC7293", "NGC6960", "NGC6992", "M44", "NGC3372", "NGC5139", "M87",
    "M64", "M83", "M63", "NGC869", "NGC884", "NGC253", "NGC5128", "NGC1499", "IC1805", "IC1848", "NGC2264", "NGC6888",
    "IC5070", "NGC7635", "NGC7023", "IC5146", "NGC281", "IC1396", "NGC2024", "NGC891", "NGC4565", "M78", "M97", "M106",
    "M22", "M3", "M5", "M92", "M15", "M4", "M11", "M7", "M6", "M24", "M35", "M66", "M65", "NGC3628", "M74", "M77", "IC443",
    "NGC2359", "NGC6543", "NGC2392", "NGC4038", "NGC2070", "NGC292", "NGC104", "NGC4631", "NGC6946", "NGC7331", "NGC2403",
    "M110", "M32", "M43", "IC405", "NGC2174", "IC2118",
};

QString keyOf(const QString &name)
{
    QString key = name.toUpper();
    key.removeIf([](QChar c) { return c.isSpace() || c == u'_' || c == u'/'; });
    if (key == QLatin1String("LUNAR")) return QStringLiteral("MOON");
    if (key == QLatin1String("SOLAR")) return QStringLiteral("SUN");
    return key;
}

double julianDay(qint64 ms) { return ms / 86400000.0 + 2440587.5; }

}

ObjectOrder::ObjectOrder(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    sort(0);
    if (Language *language = Language::instance())
        connect(language, &Language::changed, this, [this] {
            if (rowCount() > 0) emit dataChanged(index(0, 0), index(rowCount() - 1, 0), { FactRole });
        });
}

QStringList ObjectOrder::orders()
{
    return { QStringLiteral("newest"), QStringLiteral("photos"), QStringLiteral("space"),
             QStringLiteral("tonight"), QStringLiteral("known"), QStringLiteral("bright") };
}

QObject *ObjectOrder::gallery() const { return m_gallery; }

void ObjectOrder::setGallery(QObject *gallery)
{
    auto *source = qobject_cast<PhotoGalleryModel *>(gallery);
    if (m_gallery == source) return;
    if (m_gallery) disconnect(m_gallery, nullptr, this, nullptr);
    m_gallery = source;
    if (source) connect(source, &QAbstractItemModel::modelReset, this, &ObjectOrder::listChanged);
    listChanged();
    setSourceModel(source);
    emit galleryChanged();
}

void ObjectOrder::setCatalog(QObject *catalog)
{
    auto *source = qobject_cast<CatalogService *>(catalog);
    if (m_catalog == source) return;
    if (m_catalog) disconnect(m_catalog, nullptr, this, nullptr);
    m_catalog = source;
    m_known.clear();
    if (source) connect(source, &CatalogService::catalogLoaded, this, [this] { m_known.clear(); listChanged(); outdate(); });
    emit inputChanged();
    listChanged();
    outdate();
}

void ObjectOrder::setOrder(const QString &order)
{
    const QString wanted = orders().contains(order) ? order : orders().constFirst();
    if (m_order == wanted) return;
    m_order = wanted;
    outdate();
    emit orderChanged();
}

void ObjectOrder::setLatitude(double v)
{
    if (m_latitude == v) return;
    m_latitude = v;
    emit inputChanged();
    forgetSky();
}

void ObjectOrder::setLongitude(double v)
{
    if (m_longitude == v) return;
    m_longitude = v;
    emit inputChanged();
    forgetSky();
}

void ObjectOrder::setViewSectors(const QVariantList &v)
{
    if (m_viewSectors == v) return;
    m_viewSectors = v;
    emit inputChanged();
    if (m_viewFilterEnabled) forgetSky();
}

void ObjectOrder::setViewMinAltitude(double v)
{
    if (m_viewMinAltitude == v) return;
    m_viewMinAltitude = v;
    emit inputChanged();
    if (m_viewFilterEnabled) forgetSky();
}

void ObjectOrder::setViewFilterEnabled(bool v)
{
    if (m_viewFilterEnabled == v) return;
    m_viewFilterEnabled = v;
    emit inputChanged();
    forgetSky();
}

QHash<int, QByteArray> ObjectOrder::roleNames() const
{
    QHash<int, QByteArray> names = m_gallery ? m_gallery->roleNames() : QHash<int, QByteArray>();
    names.insert(FactRole, "fact");
    return names;
}

QVariant ObjectOrder::data(const QModelIndex &index, int role) const
{
    if (role != FactRole) return QSortFilterProxyModel::data(index, role);
    return index.isValid() ? factFor(mapToSource(index).row()) : QString();
}

void ObjectOrder::refresh() { refreshAt(0); }

void ObjectOrder::refreshAt(qint64 nowMs)
{
    m_nowMs = nowMs;
    if (m_order != QLatin1String("tonight") && m_order != QLatin1String("bright")) return;
    const QList<double> before = m_ranks;
    measure();
    if (m_ranks != before) invalidate();
    if (rowCount() > 0) emit dataChanged(index(0, 0), index(rowCount() - 1, 0), { FactRole });
}

void ObjectOrder::outdate()
{
    m_measured = false;
    invalidate();
    if (rowCount() > 0) emit dataChanged(index(0, 0), index(rowCount() - 1, 0), { FactRole });
}

void ObjectOrder::forgetSky()
{
    m_skyLearned = false;
    if (m_order == QLatin1String("tonight")) outdate();
}

void ObjectOrder::listChanged()
{
    m_learned = false;
    m_measured = false;
    if (!m_gallery || !m_comets.isEmpty()) return;
    learn();
    if (std::any_of(m_facts.cbegin(), m_facts.cend(), [](const Fact &fact) { return fact.body == Unplaced || (fact.body == Fixed && fact.fame == kLast); })) {
        readComets();
        if (!m_comets.isEmpty()) m_learned = false;
    }
}

bool ObjectOrder::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    if (!m_measured) measure();
    const double a = m_ranks.value(left.row(), kLast), b = m_ranks.value(right.row(), kLast);
    return a == b ? left.row() < right.row() : a < b;
}

void ObjectOrder::readCatalog() const
{
    if (!m_known.isEmpty() || !m_catalog) return;
    for (const CatalogEntry &entry : m_catalog->entries()) {
        const QStringList others = m_catalog->otherNames(entry.name);
        for (const QString &name : others + QStringList { entry.name }) {
            const QString key = keyOf(name);
            if (m_known.contains(key)) continue;
            CatalogEntry known = entry;
            if (key == QLatin1String("M45")) known.mag = 1.6;
            else if (key == QLatin1String("NGC253")) known.mag = 7.2;
            else if (key == QLatin1String("NGC4565")) known.mag = 9.6;
            m_known.insert(key, known);
        }
    }
}

void ObjectOrder::readComets() const
{
    ++m_cometReads;
    m_comets.clear();
    for (const SolarSystem::Comet &comet : MovingObjectsModel::keptComets()) m_comets.insert(keyOf(comet.name), comet);
}

void ObjectOrder::learn() const
{
    if (m_learned) return;
    m_learned = true;
    readCatalog();

    static const QHash<QString, int> places = [] {
        QHash<QString, int> all;
        for (int i = 0; i < int(std::size(kBestKnown)); ++i) all.insert(QString::fromLatin1(kBestKnown[i]), i);
        return all;
    }();
    static const QStringList planets = [] {
        QStringList all;
        for (const QString &name : SolarSystem::planets()) all << keyOf(name);
        return all;
    }();

    QList<Fact> facts(m_gallery ? m_gallery->count() : 0);
    for (int row = 0; row < facts.size(); ++row) {
        Fact &fact = facts[row];
        fact.key = keyOf(m_gallery->nameAt(row));
        const auto known = m_known.constFind(fact.key);
        if (fact.key == QLatin1String("MOON")) fact.body = Moon;
        else if (fact.key == QLatin1String("SUN")) {
            fact.body = Sun;
            fact.mag = kSunMag;
        } else if (planets.contains(fact.key)) fact.body = Planet;
        else if (m_comets.contains(fact.key)) fact.body = Comet;
        else if (known != m_known.cend()) {
            fact.body    = Fixed;
            fact.raHours = known->raHours;
            fact.decDeg  = known->decDeg;
            fact.mag     = known->mag;
        } else if (const auto place = m_gallery->placeAt(row)) {
            fact.body    = Fixed;
            fact.raHours = place->x() / 15.0;
            fact.decDeg  = place->y();
        }

        if (const auto place = places.constFind(fact.key); place != places.cend()) fact.fame = *place;
        else if (known != m_known.cend()) {
            const QStringList others = m_catalog->otherNames(known->name);
            for (const QString &name : others + QStringList { known->name })
                if (const auto other = places.constFind(keyOf(name)); other != places.cend()) fact.fame = std::min(fact.fame, double(*other));
            if (fact.fame == kLast)
                fact.fame = known->mag + (!others.isEmpty() ? kMessier : !known->commonName.isEmpty() ? kNamed : kListed);
        }
    }
    if (facts == m_facts) return;
    m_facts = facts;
    m_skyLearned = false;
    m_magsMs = 0;
}

SolarSystem::Spot ObjectOrder::spotOf(const Fact &fact, double day) const
{
    if (fact.body == Moon) return SolarSystem::moon(day);
    if (fact.body == Comet) return SolarSystem::comet(m_comets.value(fact.key), day);
    if (fact.body == Planet)
        for (const QString &name : SolarSystem::planets())
            if (keyOf(name) == fact.key) return SolarSystem::planet(name, day).value_or(SolarSystem::Spot());
    SolarSystem::Spot spot;
    spot.raHours = fact.raHours;
    spot.decDeg  = fact.decDeg;
    spot.mag     = fact.mag;
    return spot;
}

void ObjectOrder::learnSky() const
{
    if (m_skyLearned && m_measuredMs >= m_skyFromMs && m_measuredMs <= m_skyUntilMs) return;
    if (m_skyLearned && !m_comets.isEmpty()) {
        readComets();
        m_learned = false;
        learn();
    }
    ++m_skyRuns;
    const PlannerService sky(nullptr);
    m_night = TonightPicksModel::nightFor(sky, m_measuredMs, m_latitude, m_longitude, 0);
    m_skyLearned = true;
    m_skyFromMs  = m_measuredMs;
    m_skyUntilMs = m_night.darkMs.isEmpty() ? m_measuredMs + kHourMs : m_night.darkMs.constLast();
    m_heights = QList<QList<double>>(m_facts.size());
    if (m_night.darkMs.isEmpty()) return;

    const double day = julianDay(m_night.darkMs.at(m_night.darkMs.size() / 2));
    const double lowest = m_viewFilterEnabled ? std::max(kLowestAlt, m_viewMinAltitude) : kLowestAlt;
    QList<double> starTimes;
    for (const qint64 ms : std::as_const(m_night.darkMs)) starTimes.append(sky.lst(sky.toJD(double(ms)), m_longitude));

    for (int row = 0; row < m_facts.size(); ++row) {
        const Fact &fact = m_facts.at(row);
        if (fact.body == Unplaced || fact.body == Sun) continue;
        const SolarSystem::Spot spot = spotOf(fact, day);
        QList<double> &heights = m_heights[row];
        heights.reserve(starTimes.size());
        for (const double time : std::as_const(starTimes)) {
            const double alt = sky.altitudeDeg(spot.raHours, spot.decDeg, m_latitude, time);
            bool seen = alt >= lowest;
            if (seen && m_viewFilterEnabled && m_viewSectors.size() == 8)
                seen = m_viewSectors.at(int(std::lround(sky.azimuthDeg(spot.raHours, spot.decDeg, m_latitude, time) / 45.0)) % 8).toBool();
            heights.append(seen ? alt : kHidden);
        }
    }
}

void ObjectOrder::learnBrightness() const
{
    if (m_magsMs > 0 && std::abs(m_measuredMs - m_magsMs) < 12 * kHourMs) return;
    ++m_skyRuns;
    m_magsMs = m_measuredMs;
    m_mags.clear();
    for (const Fact &fact : std::as_const(m_facts)) m_mags.append(spotOf(fact, julianDay(m_measuredMs)).mag);
}

void ObjectOrder::measure() const
{
    m_measured = true;
    m_measuredMs = m_nowMs > 0 ? m_nowMs : QDateTime::currentMSecsSinceEpoch();
    const int count = m_gallery ? m_gallery->count() : 0;
    m_ranks = QList<double>(count, kLast);
    m_bestMs = QList<qint64>(count, 0);
    if (count == 0 || m_order == QLatin1String("newest")) return;

    if (m_order == QLatin1String("photos") || m_order == QLatin1String("space")) {
        const bool space = m_order == QLatin1String("space");
        for (int row = 0; row < count; ++row)
            if (const double amount = space ? double(m_gallery->bytesAt(row)) : m_gallery->photosAt(row); amount > 0) m_ranks[row] = -amount;
        return;
    }

    learn();
    if (m_order == QLatin1String("known")) {
        for (int row = 0; row < count; ++row) m_ranks[row] = m_facts.at(row).fame;
    } else if (m_order == QLatin1String("bright")) {
        learnBrightness();
        for (int row = 0; row < count; ++row)
            if (m_mags.at(row) < kUnknownMag) m_ranks[row] = m_mags.at(row);
    } else if (hasPlace()) {
        learnSky();
        for (int row = 0; row < count; ++row) {
            const QList<double> &heights = m_heights.at(row);
            double top = kHidden;
            for (qsizetype i = 0; i < heights.size(); ++i) {
                if (m_night.darkMs.at(i) < m_measuredMs || heights.at(i) <= top) continue;
                top = heights.at(i);
                m_bestMs[row] = m_night.darkMs.at(i);
            }
            if (m_bestMs.at(row) > 0) m_ranks[row] = -top;
        }
    }
}

QString ObjectOrder::factFor(int sourceRow) const
{
    if (!m_gallery || sourceRow < 0) return {};
    if (!m_measured) measure();
    if (m_order == QLatin1String("space"))
        return m_gallery->bytesAt(sourceRow) > 0 ? tr("%1 of photos", "%1 is a size on disk, such as 4.2 GB").arg(QLocale().formattedDataSize(m_gallery->bytesAt(sourceRow), 1, QLocale::DataSizeSIFormat))
                               : tr("Size not known");
    if (m_order == QLatin1String("bright"))
        return m_mags.value(sourceRow, kUnknownMag) < kUnknownMag ? tr("Magnitude %1").arg(QLocale().toString(m_mags.at(sourceRow), 'f', 1)) : tr("Brightness not known");
    if (m_order == QLatin1String("tonight") && hasPlace())
        return m_bestMs.value(sourceRow) > 0 ? TonightPicksModel::bestText(m_bestMs.at(sourceRow), m_measuredMs)
             : m_viewFilterEnabled ? tr("Not in your view tonight") : tr("Not high enough tonight");
    const QString night = m_gallery->get(sourceRow).value(QStringLiteral("lastNight")).toString();
    return night.isEmpty() ? QString() : tr("Last on %1").arg(night);
}
