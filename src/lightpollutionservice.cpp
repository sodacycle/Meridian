#include "lightpollutionservice.h"
#include "coarselocation.h"
#include <QFile>
#include <QSettings>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr double kSamePlaceKm = 5.0;
constexpr double kEarthKm     = 6371.0;
constexpr double kReachKm     = 250.0;
constexpr double kReachDegrees = 2.3;
constexpr int    kColumns     = 13500;
constexpr int    kRows        = 6750;
constexpr int    kBlockRows   = 125;
constexpr int    kBlocks      = kRows / kBlockRows;

double kilometres(double lat1, double lon1, double lat2, double lon2)
{
    const double rad = std::acos(-1.0) / 180.0;
    const double a = std::pow(std::sin((lat2 - lat1) * rad / 2), 2)
        + std::cos(lat1 * rad) * std::cos(lat2 * rad) * std::pow(std::sin((lon2 - lon1) * rad / 2), 2);
    return 2 * kEarthKm * std::asin(std::min(1.0, std::sqrt(a)));
}

}

LightPollutionService::LightPollutionService(QObject *parent)
    : QObject(parent)
{
    read();
}

QStringList LightPollutionService::labels() const
{
    return {
        tr("Far from every town, the darkest sky there is"),
        tr("Lonely countryside"),
        tr("Countryside"),
        tr("Village"),
        tr("Small town, or the edge of a town"),
        tr("Suburb"),
        tr("Bright suburb, close to a city"),
        tr("City"),
        tr("Centre of a big city"),
    };
}

double LightPollutionService::skyBrightness(double latitude, double longitude)
{
    QFile file;
    for (const char *path : { ":/qt/qml/Meridian/src/night-lights.bin", ":/src/night-lights.bin" }) {
        file.setFileName(QString::fromLatin1(path));
        if (file.open(QIODevice::ReadOnly)) break;
    }
    if (!file.isOpen()) return 0.0;
    const QByteArray places = file.read((kBlocks + 1) * 4);
    if (places.size() != (kBlocks + 1) * 4) return 0.0;
    const auto place = [&](int block) { return qint64(qFromLittleEndian<quint32>(places.constData() + block * 4)); };

    std::array<double, 256> strength;
    for (int i = 0; i < 256; ++i) strength[size_t(i)] = std::pow(i / 255.0, 8.503);

    const double rowSize = 180.0 / kRows, columnSize = 360.0 / kColumns;
    const int reach  = int(kReachDegrees / rowSize) + 1;
    const int middle = int((90.0 - latitude) / rowSize);
    const int across = int((longitude + 180.0) / columnSize);
    const double narrowest = std::cos(std::min(89.0, std::abs(latitude) + kReachDegrees) * std::acos(-1.0) / 180.0);
    const int sideways = std::min(kColumns / 2 - 1, int(kReachDegrees / narrowest / columnSize) + 1);

    double light = 0.0;
    QByteArray block;
    int loaded = -1;
    for (int row = std::max(0, middle - reach); row <= std::min(kRows - 1, middle + reach); ++row) {
        if (const int wanted = row / kBlockRows; wanted != loaded) {
            loaded = wanted;
            if (!file.seek(place(wanted))) return 0.0;
            block = qUncompress(file.read(place(wanted + 1) - place(wanted)));
            if (block.size() != qsizetype(kBlockRows) * kColumns) return 0.0;
        }
        const char *line = block.constData() + qsizetype(row % kBlockRows) * kColumns;
        const double lineLatitude = 90.0 - (row + 0.5) * rowSize;
        const double cell = std::cos(lineLatitude * std::acos(-1.0) / 180.0) * std::pow(rowSize * 111.2, 2);
        for (int step = -sideways; step <= sideways; ++step) {
            const int column = ((across + step) % kColumns + kColumns) % kColumns;
            const uchar shine = uchar(line[column]);
            if (shine == 0) continue;
            const double away = std::max(1.0, kilometres(latitude, longitude, lineLatitude, (column + 0.5) * columnSize - 180.0));
            if (away > kReachKm) continue;
            light += 1.499 * cell * strength[shine] * std::pow(away * away + 0.1976, -0.7925) * std::exp(-away / 93.24);
        }
    }
    return 22.0 - 2.5 * std::log10(1.0 + light);
}

int LightPollutionService::bortleFor(double brightness)
{
    int bortle = 1;
    for (const double limit : { 21.99, 21.89, 21.69, 21.25, 20.49, 19.50, 18.94, 18.38 }) bortle += brightness < limit;
    return bortle;
}

void LightPollutionService::setPlace(double latitude, double longitude)
{
    m_latitude  = latitude;
    m_longitude = longitude;
    show();
}

void LightPollutionService::show()
{
    const qsizetype at = nearest();
    const bool placed = m_latitude != 0.0 || m_longitude != 0.0;
    int bortle = at < 0 ? 0 : m_places.at(at).bortle;
    if (at < 0 && placed)
        if (const double brightness = skyBrightness(m_latitude, m_longitude); brightness > 0.0) bortle = bortleFor(brightness);
    const bool estimated = at < 0 && bortle > 0;
    if (bortle == m_bortle && estimated == m_estimated) return;
    m_bortle = bortle;
    m_estimated = estimated;
    emit dataChanged();
}

void LightPollutionService::choose(int bortle)
{
    if (bortle < 0 || bortle > 9 || (m_latitude == 0.0 && m_longitude == 0.0)) return;
    const qsizetype at = nearest();
    if (at >= 0 && bortle > 0) m_places[at].bortle = bortle;
    else if (at >= 0)          m_places.removeAt(at);
    else if (bortle > 0)       m_places << Place { coarseCoordinate(m_latitude).toDouble(), coarseCoordinate(m_longitude).toDouble(), bortle };
    write();
    show();
}

qsizetype LightPollutionService::nearest() const
{
    qsizetype best = -1;
    double closest = kSamePlaceKm;
    for (qsizetype i = 0; i < m_places.size(); ++i) {
        const double away = kilometres(m_latitude, m_longitude, m_places.at(i).latitude, m_places.at(i).longitude);
        if (away > closest) continue;
        closest = away;
        best = i;
    }
    return best;
}

void LightPollutionService::read()
{
    QSettings settings;
    const int count = std::min(settings.beginReadArray(QStringLiteral("skyDarkness")), 10000);
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        const Place place { settings.value("latitude").toDouble(), settings.value("longitude").toDouble(), settings.value("bortle").toInt() };
        if (place.bortle >= 1 && place.bortle <= 9) m_places << place;
    }
    settings.endArray();
}

void LightPollutionService::write() const
{
    QSettings settings;
    settings.remove(QStringLiteral("skyDarkness"));
    settings.beginWriteArray(QStringLiteral("skyDarkness"), int(m_places.size()));
    for (int i = 0; i < m_places.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("latitude", m_places.at(i).latitude);
        settings.setValue("longitude", m_places.at(i).longitude);
        settings.setValue("bortle", m_places.at(i).bortle);
    }
    settings.endArray();
}
