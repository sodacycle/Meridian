#include "photogallerymodel.h"
#include "phototime.h"
#include "fitsscanner.h"
#include "language.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QTimeZone>
#include <algorithm>
#include <cmath>

PhotoGalleryModel::PhotoGalleryModel(QObject *parent)
    : QAbstractListModel(parent)
{
    if (Language *language = Language::instance())
        connect(language, &Language::changed, this, &PhotoGalleryModel::retranslate);
}

void PhotoGalleryModel::setScanner(QObject *scanner)
{
    if (m_scanner == scanner) return;
    if (m_scanner)
        disconnect(m_scanner, nullptr, this, nullptr);
    m_scanner = scanner;
    if (auto *source = qobject_cast<FitsScanner *>(scanner)) {
        connect(source, &FitsScanner::scanCompleted,        this, &PhotoGalleryModel::load);
        connect(source, &FitsScanner::partialScanCompleted, this, &PhotoGalleryModel::load);
        connect(source, &FitsScanner::photosForgotten,      this, &PhotoGalleryModel::load);
    }
    emit scannerChanged();
}

int PhotoGalleryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> PhotoGalleryModel::roleNames() const
{
    return {
        { TargetNameRole,  "targetName"  },
        { PhotoCountRole,  "photoCount"  },
        { TotalTimeRole,   "totalTime"   },
        { LastNightRole,   "lastNight"   },
        { PreviewPathRole, "previewPath" },
    };
}

QVariant PhotoGalleryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const Item &item = m_items.at(index.row());
    switch (role) {
    case TargetNameRole:  return item.name;
    case PhotoCountRole:  return item.photoCount;
    case TotalTimeRole:   return plainDuration(item.seconds);
    case LastNightRole:   return plainNight(item.lastStart);
    case PreviewPathRole: return item.previewPath;
    default:              return {};
    }
}

int PhotoGalleryModel::rowOf(const QString &targetName) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).name == targetName)
            return i;
    return -1;
}

QVariantMap PhotoGalleryModel::get(int row) const
{
    QVariantMap out;
    if (row < 0 || row >= m_items.size()) return out;
    const QHash<int, QByteArray> roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        out.insert(QString::fromLatin1(it.value()), data(index(row), it.key()));
    return out;
}

QStringList PhotoGalleryModel::photosOf(const QString &targetName) const
{
    QList<QPair<QString, QString>> photos = m_items.value(rowOf(targetName)).photos;
    std::stable_sort(photos.begin(), photos.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList paths;
    paths.reserve(photos.size());
    for (const auto &photo : std::as_const(photos)) paths << photo.second;
    return paths;
}

QString PhotoGalleryModel::plainDuration(double seconds)
{
    if (!(seconds > 0.0)) return {};
    const qint64 total = std::llround(seconds);
    if (total < 60)
        return tr("%1 sec").arg(total);
    const qint64 minutes = std::llround(seconds / 60.0);
    if (minutes < 60)
        return tr("%1 min").arg(minutes);
    return minutes % 60 ? tr("%1 h %2 min").arg(minutes / 60).arg(minutes % 60)
                        : tr("%1 h").arg(minutes / 60);
}

QString PhotoGalleryModel::plainNight(const QString &utcStart)
{
    const QDateTime start = PhotoTime::fromUtcText(utcStart.left(19));
    if (!start.isValid()) return {};
    const QDate night = start.toLocalTime().addSecs(-12 * 3600).date();
    return QLocale().toString(night, tr("d MMM yyyy", "Date pattern: d is the day, MMM the short month name, yyyy the year"));
}

void PhotoGalleryModel::retranslate()
{
    if (!m_items.isEmpty())
        emit dataChanged(index(0), index(count() - 1), { TotalTimeRole, LastNightRole });
}

void PhotoGalleryModel::load(const QVariantList &files, const QVariantList &targets)
{
    QList<Item> items;
    QHash<QString, int> rows;
    items.reserve(targets.size());
    for (const QVariant &v : targets) {
        const QVariantMap map = v.toMap();
        Item item;
        item.name       = map.value(QStringLiteral("Target")).toString();
        item.photoCount = map.value(QStringLiteral("FITS Count")).toInt();
        item.seconds    = map.value(QStringLiteral("Total Integration Time s")).toDouble();
        rows.insert(item.name, items.size());
        items.append(item);
    }

    for (const QVariant &v : files) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("Frame Type")).toString() != QLatin1String("LIGHT")) continue;
        const int row = rows.value(map.value(QStringLiteral("Target")).toString(), -1);
        if (row < 0) continue;
        Item &item = items[row];
        const QString path  = map.value(QStringLiteral("Path")).toString();
        QString start = map.value(QStringLiteral("Start Time UTC")).toString();
        if (start.isEmpty() || !start.at(0).isDigit())
            start.clear();
        if (start > item.lastStart)
            item.lastStart = start;
        if (!path.isEmpty()) item.photos.append({ start, path });
        item.bytes += map.value(QStringLiteral("File Size")).toLongLong();
        if (!item.place) {
            bool okRa = false, okDec = false;
            const double ra  = map.value(QStringLiteral("RA")).toString().toDouble(&okRa);
            const double dec = map.value(QStringLiteral("DEC")).toString().toDouble(&okDec);
            if (okRa && okDec) item.place = QPointF(ra, dec);
        }
        const bool rejected = map.value(QStringLiteral("Rejected")).toBool();
        if (!rejected && !path.isEmpty() && (item.previewPath.isEmpty() || start > item.previewStart)) {
            item.previewPath  = path;
            item.previewStart = start;
        }
    }

    std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        return a.lastStart > b.lastStart;
    });

    beginResetModel();
    m_items = items;
    m_hasResult = true;
    endResetModel();
    emit countChanged();
}
