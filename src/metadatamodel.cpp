#include "metadatamodel.h"
#include "phototime.h"
#include "worldclock.h"
#include <QDateTime>
#include <QFile>
#include <QSet>
#include <cmath>
#include <algorithm>

MetadataTableModel::MetadataTableModel(QObject *parent) : QAbstractListModel(parent) {}

int MetadataTableModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return static_cast<int>(m_view.size());
}

QHash<int, QByteArray> MetadataTableModel::roleNames() const
{
    return {
        {RowRole, "rowData"}
    };
}

QVariant MetadataTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_view.size())
        return {};
    if (role == RowRole || role == Qt::DisplayRole)
        return m_allRows.at(m_view.at(index.row()));
    return {};
}

void MetadataTableModel::setData(const QVariantList &rows, const QStringList &columns)
{
    beginResetModel();
    m_columns = columns;
    m_allRows.clear();
    m_allRows.reserve(rows.size());
    m_removed.removeIf([](const QString &path) { return QFile::exists(path); });
    const QSet<QString> removed(m_removed.cbegin(), m_removed.cend());
    m_rowOf.clear();
    m_rowOf.reserve(rows.size());
    for (const auto &r : rows) {
        const QVariantMap row = r.toMap();
        const QString path = row.value("Path").toString();
        if (removed.contains(path)) continue;
        m_rowOf.insert(path, int(m_allRows.size()));
        m_allRows.append(row);
    }
    m_view.resize(m_allRows.size());
    for (int i = 0; i < m_allRows.size(); ++i)
        m_view[i] = i;
    applySort();
    endResetModel();
    ++m_revision;
    emit viewChanged();
    emit photosChanged();
}

void MetadataTableModel::clear()
{
    beginResetModel();
    m_allRows.clear();
    m_rowOf.clear();
    m_view.clear();
    m_columns.clear();
    m_sortColumn.clear();
    endResetModel();
    ++m_revision;
    emit viewChanged();
    emit photosChanged();
}

void MetadataTableModel::applySort()
{
    if (m_sortColumn.isEmpty())
        return;
    const QString col = m_sortColumn;
    const bool asc = m_sortAscending;
    std::stable_sort(m_view.begin(), m_view.end(), [&](int a, int b) {
        const QString va = m_allRows.at(a).value(col).toString();
        const QString vb = m_allRows.at(b).value(col).toString();
        bool ok1 = false, ok2 = false;
        const double na = va.toDouble(&ok1);
        const double nb = vb.toDouble(&ok2);
        const int order = ok1 && ok2 ? (na < nb ? -1 : na > nb ? 1 : 0)
                        : ok1 != ok2 ? (ok1 ? -1 : 1)
                                     : va.compare(vb, Qt::CaseInsensitive);
        return asc ? order < 0 : order > 0;
    });
}

void MetadataTableModel::sortByColumn(const QString &column, bool ascending)
{
    m_sortColumn = column;
    m_sortAscending = ascending;
    beginResetModel();
    applySort();
    endResetModel();
}

void MetadataTableModel::rebuildView(const std::function<bool(const QVariantMap &)> &keep)
{
    m_keep = keep;
    beginResetModel();
    m_view.clear();
    for (int i = 0; i < m_allRows.size(); ++i) {
        if (!keep || keep(m_allRows.at(i)))
            m_view.append(i);
    }
    applySort();
    endResetModel();
    emit viewChanged();
}

void MetadataTableModel::filterByCatalog(const QString &catalog)
{
    auto matchesCatalog = [catalog](const QVariantMap &row) -> bool {
        QString name = row.value("Target").toString().toUpper().trimmed();
        name.remove("MOSAIC").remove("PANEL").replace("-", " ");
        name = name.simplified();
        auto starts = [&](const QString &prefix) { return name.startsWith(prefix); };
        if (catalog == "Messier") return starts("M ");
        if (catalog == "NGC") return starts("NGC");
        if (catalog == "IC") return starts("IC");
        if (catalog == "Caldwell") return starts("CALDWELL");
        if (catalog == "Sharpless") return starts("SH") || starts("SH2");
        if (catalog == "Barnard") return starts("BARNARD") || starts("B ");
        if (catalog == "LDN") return starts("LDN");
        if (catalog == "LBN") return starts("LBN");
        if (catalog == "Abell") return starts("ABELL");
        if (catalog == "PGC") return starts("PGC");
        if (catalog == "UGC") return starts("UGC");
        if (catalog == "Other") {
            return !starts("M ") && !starts("NGC") && !starts("IC") &&
                   !starts("CALDWELL") && !starts("SH") && !starts("SH2") &&
                   !starts("BARNARD") && !starts("B ") && !starts("LDN") &&
                   !starts("LBN") && !starts("ABELL") && !starts("PGC") && !starts("UGC");
        }
        return false;
    };
    rebuildView(matchesCatalog);
}

void MetadataTableModel::filterByTarget(const QString &target)
{
    rebuildView([target](const QVariantMap &row) {
        return row.value("Target").toString() == target;
    });
}

void MetadataTableModel::filterByTargetAndDate(const QString &target, const QString &date)
{
    rebuildView([target, date](const QVariantMap &row) {
        return row.value("Target").toString() == target
            && WorldClock::nightOf(row.value("Start Time UTC").toString()) == date;
    });
}

void MetadataTableModel::showAll()
{
    rebuildView(nullptr);
}

void MetadataTableModel::removeByPath(const QString &path)
{
    removeByPaths({ path });
}

void MetadataTableModel::removeByPaths(const QStringList &paths)
{
    QSet<QString> gone;
    for (const QString &path : paths)
        if (rowOf(path) >= 0) gone.insert(path);
    if (gone.isEmpty())
        return;
    beginResetModel();
    m_removed.append(gone.values());
    m_allRows.removeIf([&](const QVariantMap &row) { return gone.contains(row.value("Path").toString()); });
    m_rowOf.clear();
    for (int i = 0; i < m_allRows.size(); ++i)
        m_rowOf.insert(m_allRows.at(i).value("Path").toString(), i);
    m_view.clear();
    for (int i = 0; i < m_allRows.size(); ++i)
        if (!m_keep || m_keep(m_allRows.at(i)))
            m_view.append(i);
    applySort();
    endResetModel();
    ++m_revision;
    emit viewChanged();
    emit photosChanged();
}

int MetadataTableModel::rowOf(const QString &path) const
{
    return path.isEmpty() ? -1 : m_rowOf.value(path, -1);
}

QList<int> MetadataTableModel::rowsLike(const QString &path) const
{
    QList<int> rows;
    const int chosen = rowOf(path);
    if (chosen < 0) return rows;
    static const char *const keys[] = { "Target", "Filter Used", "Exposure Time s", "Binning", "Gain", "Camera Model", "Telescope" };
    QStringList wanted;
    for (const char *key : keys)
        wanted << m_allRows.at(chosen).value(key).toString();
    for (int i = 0; i < m_allRows.size(); ++i) {
        bool same = true;
        for (int k = 0; same && k < wanted.size(); ++k)
            same = m_allRows.at(i).value(keys[k]).toString() == wanted.at(k);
        if (same) rows << i;
    }
    return rows;
}

bool MetadataTableModel::hasPhoto(const QString &path) const
{
    return rowOf(path) >= 0;
}

QString MetadataTableModel::targetOf(const QString &path) const
{
    const int row = rowOf(path);
    return row < 0 ? QString() : m_allRows.at(row).value("Target").toString();
}

QStringList MetadataTableModel::pathsLike(const QString &path) const
{
    QStringList paths;
    for (const int row : rowsLike(path))
        paths << m_allRows.at(row).value("Path").toString();
    return paths;
}

QVariantMap MetadataTableModel::placesLike(const QString &path) const
{
    return pointingsForPaths(pathsLike(path));
}

QStringList MetadataTableModel::rejectedPaths() const
{
    QStringList paths;
    for (const QVariantMap &row : m_allRows)
        if (row.value("Rejected").toBool())
            paths << row.value("Path").toString();
    return paths;
}

QVariantMap MetadataTableModel::nightTotals() const
{
    struct Totals { double seconds = 0; int photos = 0; QSet<QString> cameras, filters, telescopes; };
    QHash<QString, QHash<QString, Totals>> nights;
    const auto note = [](QSet<QString> &names, const QString &name) {
        if (!name.isEmpty() && name != QLatin1String("Unknown")) names.insert(name);
    };
    for (const QVariantMap &row : m_allRows) {
        if (row.value("Frame Type").toString() != QLatin1String("LIGHT")) continue;
        const double seconds = row.value("Total Exposure Time s").toDouble();
        const QString day = WorldClock::nightOf(row.value("Start Time UTC").toString());
        const QString target = row.value("Target").toString();
        if (day.isEmpty() || target.isEmpty()) continue;
        Totals &totals = nights[day][target];
        totals.seconds += seconds;
        totals.photos  += std::max(1, row.value("Number of Subs").toInt());
        note(totals.cameras, row.value("Camera Model").toString());
        note(totals.filters, row.value("Filter Used").toString());
        note(totals.telescopes, row.value("Telescope").toString());
    }
    QVariantMap out;
    for (auto night = nights.cbegin(); night != nights.cend(); ++night) {
        QVariantMap targets;
        for (auto it = night->cbegin(); it != night->cend(); ++it)
            targets.insert(it.key(), QVariantMap { { "seconds", it->seconds }, { "photos", it->photos },
                                                   { "cameras", QStringList(it->cameras.values()) },
                                                   { "filters", QStringList(it->filters.values()) },
                                                   { "telescopes", QStringList(it->telescopes.values()) } });
        out.insert(night.key(), targets);
    }
    return out;
}

QVariantList MetadataTableModel::objectPlaces() const
{
    const auto known = [](const QString &text) { return !text.trimmed().isEmpty() && text != QLatin1String("Unknown"); };
    QVariantList places;
    QSet<QString> seen;
    for (const QVariantMap &row : m_allRows) {
        const QString name = row.value("Target").toString();
        if (!known(name) || seen.contains(name) || row.value("Frame Type").toString() != QLatin1String("LIGHT")) continue;
        const QString ra = row.value("RA").toString(), dec = row.value("DEC").toString();
        if (!known(ra) || !known(dec)) continue;
        seen.insert(name);
        places.append(QVariantMap { { "name", name }, { "ra", ra }, { "dec", dec } });
    }
    return places;
}

QVariantMap MetadataTableModel::historyOf(const QString &target) const
{
    QHash<double, int> lengths;
    QHash<QString, double> nights;
    QString last;
    for (const QVariantMap &row : m_allRows) {
        if (row.value("Target").toString() != target || row.value("Frame Type").toString() != QLatin1String("LIGHT")) continue;
        const double length = row.value("Exposure Time s").toDouble();
        if (length > 0) ++lengths[length];
        const QString day = WorldClock::nightOf(row.value("Start Time UTC").toString());
        if (day.isEmpty()) continue;
        nights[day] += row.value("Total Exposure Time s").toDouble();
        last = std::max(last, day);
    }
    QVariantList exposures;
    for (auto it = lengths.cbegin(); it != lengths.cend(); ++it)
        exposures.append(QVariantMap { { "seconds", it.key() }, { "count", it.value() } });
    return { { "exposures", exposures }, { "lastDate", last }, { "lastSeconds", last.isEmpty() ? 0.0 : nights.value(last) } };
}

QStringList MetadataTableModel::viewPaths() const
{
    QStringList paths;
    paths.reserve(m_view.size());
    for (int idx : m_view) {
        const QString p = m_allRows.at(idx).value("Path").toString();
        if (!p.isEmpty())
            paths.append(p);
    }
    return paths;
}

QStringList MetadataTableModel::allPaths() const
{
    QStringList paths;
    paths.reserve(m_allRows.size());
    for (const QVariantMap &row : m_allRows)
        paths << row.value("Path").toString();
    return paths;
}

QStringList MetadataTableModel::pathsForTarget(const QString &target) const
{
    QStringList paths;
    for (const QVariantMap &row : m_allRows) {
        if (row.value("Target").toString() == target && row.value("Frame Type").toString() == QLatin1String("LIGHT")) {
            const QString p = row.value("Path").toString();
            if (!p.isEmpty())
                paths.append(p);
        }
    }
    return paths;
}

QStringList MetadataTableModel::calibrationPaths() const
{
    static const QSet<QString> kinds { "DARK", "FLAT", "BIAS" };
    QStringList paths;
    for (const QVariantMap &row : m_allRows) {
        const QString path = row.value("Path").toString();
        if (!path.isEmpty() && kinds.contains(row.value("Frame Type").toString()) && !row.value("Rejected").toBool())
            paths.append(path);
    }
    return paths;
}

QVariantList MetadataTableModel::framesForTarget(const QString &target) const
{
    QVariantList frames;
    for (const QVariantMap &row : m_allRows) {
        const QString path = row.value("Path").toString();
        if (path.isEmpty() || row.value("Target").toString() != target || row.value("Frame Type").toString() != QLatin1String("LIGHT"))
            continue;
        const QString started = row.value("Start Time UTC").toString();
        frames.append(QVariantMap { { "path", path }, { "name", row.value("File").toString() },
                                    { "started", started }, { "night", WorldClock::nightOf(started) },
                                    { "filter", row.value("Filter Used").toString() } });
    }
    std::stable_sort(frames.begin(), frames.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("started").toString() < b.toMap().value("started").toString();
    });
    return frames;
}

QStringList MetadataTableModel::nightAround(const QStringList &paths, const QString &photo) const
{
    const QSet<QString> wanted(paths.cbegin(), paths.cend());
    QList<std::pair<QDateTime, QString>> found;
    QDateTime centre;
    QStringList untimed;
    qint64 clock = 0;
    for (const QVariantMap &row : m_allRows) {
        const QString path = row.value("Path").toString();
        if (!wanted.contains(path)) continue;
        const QDateTime when = PhotoTime::fromUtcText(row.value("Start Time UTC").toString().left(19));
        if (!when.isValid()) { untimed << path; continue; }
        if (path == photo) centre = when;
        if (const QDateTime name = PhotoTime::inName(path); name.isValid()) clock = name.secsTo(when);
        found.append({ when, path });
    }
    for (const QString &path : std::as_const(untimed)) {
        const QDateTime name = PhotoTime::inName(path);
        if (!name.isValid()) continue;
        if (path == photo) centre = name.addSecs(clock);
        found.append({ name.addSecs(clock), path });
    }
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    if (!centre.isValid() && !found.isEmpty()) centre = found.last().first;
    QStringList night;
    for (const auto &[when, path] : std::as_const(found))
        if (std::abs(centre.secsTo(when)) <= 12 * 3600) night << path;
    return night;
}

QStringList MetadataTableModel::withoutTime(const QStringList &paths) const
{
    const QSet<QString> wanted(paths.cbegin(), paths.cend());
    QStringList untimed;
    for (const QVariantMap &row : m_allRows) {
        const QString path = row.value("Path").toString();
        if (wanted.contains(path) && !PhotoTime::fromUtcText(row.value("Start Time UTC").toString().left(19)).isValid() && !PhotoTime::inName(path).isValid())
            untimed << path;
    }
    return untimed;
}

QVariantMap MetadataTableModel::pointingsForPaths(const QStringList &paths) const
{
    QSet<QString> wanted(paths.cbegin(), paths.cend());
    QVariantMap out;
    for (const QVariantMap &row : m_allRows) {
        const QString p = row.value("Path").toString();
        if (p.isEmpty() || !wanted.contains(p))
            continue;
        bool okRa = false, okDec = false;
        const double ra  = row.value("RA").toString().toDouble(&okRa);
        const double dec = row.value("DEC").toString().toDouble(&okDec);
        if (!okRa || !okDec)
            continue;
        QVariantMap c;
        c["ra"]  = ra;
        c["dec"] = dec;
        out[p] = c;
    }
    return out;
}

TargetSummaryModel::TargetSummaryModel(QObject *parent) : QAbstractListModel(parent) {}

int TargetSummaryModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_entries.size();
}

QHash<int, QByteArray> TargetSummaryModel::roleNames() const
{
    return {
        {TargetRole, "targetName"},
        {FitsCountRole, "fitsCount"},
        {FilesWithExposureRole, "filesWithExposure"},
        {IntegrationTimeRole, "integrationTime"}
    };
}

QVariant TargetSummaryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const auto &e = m_entries[index.row()];
    switch (role) {
    case TargetRole: return e.value("Target");
    case FitsCountRole: return e.value("FITS Count");
    case FilesWithExposureRole: return e.value("Files With Exposure");
    case IntegrationTimeRole: return e.value("Total Integration Time");
    default: return {};
    }
}

void TargetSummaryModel::setEntries(const QVariantList &entries)
{
    beginResetModel();
    m_entries.clear();
    for (const auto &e : entries)
        m_entries.append(e.toMap());
    endResetModel();
}

void TargetSummaryModel::sortBy(const QString &column, bool ascending)
{
    beginResetModel();
    std::stable_sort(m_entries.begin(), m_entries.end(),
        [&](const QVariantMap &a, const QVariantMap &b) {
            int order;
            if (column == QLatin1String("Target")) {
                order = a.value("Target").toString().compare(b.value("Target").toString(), Qt::CaseInsensitive);
            } else if (column == QLatin1String("FITS Count")) {
                order = a.value("FITS Count").toInt() - b.value("FITS Count").toInt();
            } else {
                const double x = a.value("Total Integration Time s").toDouble(), y = b.value("Total Integration Time s").toDouble();
                order = x < y ? -1 : x > y ? 1 : 0;
            }
            return ascending ? order < 0 : order > 0;
        });
    endResetModel();
}

static QString normalizeTargetName(const QString &name)
{
    QString n = name.toUpper().simplified();
    n.remove(QLatin1Char(' '));
    return n;
}

double TargetSummaryModel::integrationSecondsForTarget(const QString &targetName) const
{
    const QString key = normalizeTargetName(targetName);
    for (const auto &e : m_entries) {
        if (normalizeTargetName(e.value("Target").toString()) == key)
            return e.value("Total Integration Time s").toDouble();
    }
    return 0.0;
}

int TargetSummaryModel::sessionCountForTarget(const QString &targetName) const
{
    const QString key = normalizeTargetName(targetName);
    for (const auto &e : m_entries) {
        if (normalizeTargetName(e.value("Target").toString()) == key)
            return e.value("FITS Count").toInt();
    }
    return 0;
}

CalibrationSummaryModel::CalibrationSummaryModel(QObject *parent) : QAbstractListModel(parent) {}

int CalibrationSummaryModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_entries.size();
}

QHash<int, QByteArray> CalibrationSummaryModel::roleNames() const
{
    return {
        {FrameTypeRole, "frameType"},
        {ExposureTimeRole, "exposureTime"},
        {GainRole, "gain"},
        {BinningRole, "binning"},
        {SensorTempRole, "sensorTemp"},
        {CountRole, "count"},
        {MostRecentRole, "mostRecent"}
    };
}

QVariant CalibrationSummaryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const auto &e = m_entries[index.row()];
    switch (role) {
    case FrameTypeRole: return e.value("Frame Type");
    case ExposureTimeRole: return e.value("Exposure Time s");
    case GainRole: return e.value("Gain");
    case BinningRole: return e.value("Binning");
    case SensorTempRole: return e.value("Sensor Temp C");
    case CountRole: return e.value("Count");
    case MostRecentRole: return e.value("Most Recent");
    default: return {};
    }
}

void CalibrationSummaryModel::setEntries(const QVariantList &entries)
{
    beginResetModel();
    m_entries.clear();
    for (const auto &e : entries)
        m_entries.append(e.toMap());
    endResetModel();
}

CatalogModel::CatalogModel(QObject *parent) : QAbstractListModel(parent) {}

int CatalogModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_catalogs.size();
}

QHash<int, QByteArray> CatalogModel::roleNames() const
{
    return {
        {CatalogNameRole, "catalogName"},
        {CatalogCountRole, "catalogCount"}
    };
}

QVariant CatalogModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_catalogs.size()) return {};
    const auto &c = m_catalogs[index.row()];
    switch (role) {
    case CatalogNameRole: return c.name;
    case CatalogCountRole: return c.count;
    default: return {};
    }
}

void CatalogModel::clear()
{
    beginResetModel();
    m_catalogs.clear();
    endResetModel();
}

void CatalogModel::buildFromTargets(const QVariantList &targetSummary)
{
    beginResetModel();
    m_catalogs.clear();

    QMap<QString, int> counts = {
        {"Messier", 0}, {"NGC", 0}, {"IC", 0}, {"Caldwell", 0},
        {"Sharpless", 0}, {"Barnard", 0}, {"LDN", 0}, {"LBN", 0},
        {"Abell", 0}, {"PGC", 0}, {"UGC", 0}, {"Other", 0}
    };

    auto classify = [](const QString &name) -> QString {
        QString n = name.toUpper().trimmed();
        n.remove("MOSAIC").remove("PANEL").replace("-", " ");
        n = n.simplified();
        if (n.startsWith("M ")) return "Messier";
        if (n.startsWith("NGC")) return "NGC";
        if (n.startsWith("IC")) return "IC";
        if (n.startsWith("CALDWELL")) return "Caldwell";
        if (n.startsWith("SH2") || n.startsWith("SH ")) return "Sharpless";
        if (n.startsWith("BARNARD") || n.startsWith("B ")) return "Barnard";
        if (n.startsWith("LDN")) return "LDN";
        if (n.startsWith("LBN")) return "LBN";
        if (n.startsWith("ABELL")) return "Abell";
        if (n.startsWith("PGC")) return "PGC";
        if (n.startsWith("UGC")) return "UGC";
        return "Other";
    };

    for (const auto &entry : targetSummary) {
        QVariantMap map = entry.toMap();
        QString target = map.value("Target").toString();
        QString cat = classify(target);
        counts[cat]++;
    }

    for (auto it = counts.begin(); it != counts.end(); ++it)
        m_catalogs.append({it.key(), it.value()});

    endResetModel();
}
