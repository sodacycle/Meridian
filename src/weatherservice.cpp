#include "weatherservice.h"
#include "coarselocation.h"
#include "webstore.h"
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QUrlQuery>
#include <QSettings>
#include <QTimeZone>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace {

QJsonObject readWeather(const std::optional<QByteArray> &answer)
{
    const QJsonObject read = answer ? QJsonDocument::fromJson(*answer).object() : QJsonObject();
    return read["hourly"].toObject()["time"].toArray().isEmpty() ? QJsonObject() : read;
}

qint64 freshFor(const QDate &last)
{
    const qint64 settled = last.isValid() ? last.addDays(10).startOfDay().secsTo(QDateTime::currentDateTime()) : 0;
    return std::max<qint64>(last.isValid() ? 6 * 3600 : 3600, settled);
}

}

WeatherService::WeatherService(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent)
    , m_network(network ? network : new QNetworkAccessManager(this))
{
    QSettings settings;
    m_celsius = settings.value("weather/useCelsius", true).toBool();
    m_latitude = settings.value("weather/latitude", 0).toDouble();
    m_longitude = settings.value("weather/longitude", 0).toDouble();
    if (!isPlace(m_latitude, m_longitude)) m_latitude = m_longitude = 0;
}

bool WeatherService::isCelsius() const { return m_celsius; }
double WeatherService::latitude() const { return m_latitude; }
double WeatherService::longitude() const { return m_longitude; }

void WeatherService::setLocation(double lat, double lon)
{
    if (lat != m_latitude || lon != m_longitude) {
        m_weatherCache.clear();
        m_asked.clear();
        m_shown.clear();
        ++m_place;
    }
    m_latitude = lat;
    m_longitude = lon;
    QSettings settings;
    settings.setValue("weather/latitude", lat);
    settings.setValue("weather/longitude", lon);
    emit locationChanged();
    emit weatherUpdated();
}

void WeatherService::toggleUnit()
{
    m_celsius = !m_celsius;
    QSettings settings;
    settings.setValue("weather/useCelsius", m_celsius);
    emit unitChanged();
    emit weatherUpdated();
}

void WeatherService::fetchWeatherForDateRange(const QString &startDate, const QString &endDate)
{
    fetchDays(QDate::fromString(startDate, Qt::ISODate), QDate::fromString(endDate, Qt::ISODate));
}

void WeatherService::fetchWeather(int year, int month)
{
    const QDate first(year, month, 1);
    if (first.isValid()) fetchDays(first, first.addMonths(1).addDays(-1));
}

void WeatherService::fetchDays(const QDate &start, const QDate &end)
{
    if ((m_latitude == 0 && m_longitude == 0) || !start.isValid() || !end.isValid() || start > end) return;

    const QDate today = QDate::currentDate();
    if (start < today)
        request(QUrl(QStringLiteral("https://archive-api.open-meteo.com/v1/archive")), end.addDays(1),
                { { QStringLiteral("start_date"), start.toString(Qt::ISODate) },
                  { QStringLiteral("end_date"), qMin(today, end.addDays(1)).toString(Qt::ISODate) } });
    if (end >= today || start.daysTo(today) < 7 || end.daysTo(today) < 7)
        request(QUrl(QStringLiteral("https://api.open-meteo.com/v1/forecast")), {},
                { { QStringLiteral("forecast_days"), QStringLiteral("16") } });
}

void WeatherService::request(QUrl url, const QDate &last, const QList<std::pair<QString, QString>> &days)
{
    QUrlQuery query;
    query.addQueryItem("latitude",  coarseCoordinate(m_latitude));
    query.addQueryItem("longitude", coarseCoordinate(m_longitude));
    query.addQueryItem("hourly",    "weather_code,cloud_cover,relative_humidity_2m,temperature_2m,wind_speed_10m,wind_direction_10m");
    query.addQueryItem("daily",     "weather_code,sunrise,sunset");
    query.addQueryItem("timezone",  "auto");
    for (const auto &[name, value] : days) query.addQueryItem(name, value);
    url.setQuery(query);

    QUrl whole = url;
    if (last.isValid()) {
        query.removeQueryItem("end_date");
        query.addQueryItem("end_date", last.toString(Qt::ISODate));
        whole.setQuery(query);
    }
    const QString key = whole.toString();
    if (m_asked.contains(key)) return;
    m_asked.insert(key);
    const bool fresh = WebStore::find(key, freshFor(last)).has_value();
    const QJsonObject known = fresh || !m_shown.contains(key) ? readWeather(WebStore::findAny(key)) : QJsonObject();
    const bool done = (fresh && !known.isEmpty()) || !WebStore::mayAsk(url);
    m_shown.insert(key);
    if (done || !known.isEmpty()) {
        QTimer::singleShot(0, this, [this, known, key, done, place = m_place] {
            if (place != m_place) return;
            if (done) m_asked.remove(key);
            parseWeatherResponse(known);
            emit weatherUpdated();
        });
        if (done) return;
    }
    QNetworkRequest ask(url);
    ask.setTransferTimeout(20000);
    QNetworkReply *reply = m_network->get(ask);
    const int place = m_place;
    connect(reply, &QNetworkReply::finished, this, [this, reply, place, key]() {
        reply->deleteLater();
        if (place != m_place) return;
        m_asked.remove(key);
        WebStore::listen(reply);
        const QByteArray answer = reply->readAll();
        QJsonObject read = reply->error() == QNetworkReply::NoError ? readWeather(answer) : QJsonObject();
        if (!read.isEmpty()) WebStore::keep(key, answer);
        else read = readWeather(WebStore::findAny(key));
        parseWeatherResponse(read);
        emit weatherUpdated();
    });
}

void WeatherService::parseWeatherResponse(const QJsonObject &data)
{
    static const double kPi = 3.14159265358979323846;

    const QJsonObject daily = data["daily"].toObject();
    const QJsonArray times = daily["time"].toArray();
    const QJsonArray codes = daily["weather_code"].toArray();
    const QJsonArray sunrises = daily["sunrise"].toArray();
    const QJsonArray sunsets  = daily["sunset"].toArray();

    for (int i = 0; i < times.size(); i++) {
        WeatherData &wd = m_weatherCache[times[i].toString()];
        if (wd.nightHours == 0 && !codes[i].isNull() && !codes[i].isUndefined())
            wd.weatherCode = codes[i].toInt();
        if (!sunrises[i].toString().isEmpty())
            wd.sunrise = sunrises[i].toString().mid(11, 5);
        if (!sunsets[i].toString().isEmpty())
            wd.sunset = sunsets[i].toString().mid(11, 5);
    }

    struct Night
    {
        struct Mean
        {
            double sum = 0;
            int count = 0;
            void add(const QJsonValue &v) { if (v.isDouble()) { sum += v.toDouble(); ++count; } }
            double value() const { return count > 0 ? sum / count : 0.0; }
        };
        Mean cloud, humidity, temperature, wind;
        double east = 0, north = 0;
        int directions = 0, code = -1;
        bool evening = false;
    };

    const QJsonObject hourly = data["hourly"].toObject();
    const QJsonArray hTimes = hourly["time"].toArray();
    const QJsonArray clouds = hourly["cloud_cover"].toArray();
    const QJsonArray humidity = hourly["relative_humidity_2m"].toArray();
    const QJsonArray temps = hourly["temperature_2m"].toArray();
    const QJsonArray windSpeeds = hourly["wind_speed_10m"].toArray();
    const QJsonArray windDirs = hourly["wind_direction_10m"].toArray();
    const QJsonArray hCodes = hourly["weather_code"].toArray();

    QMap<QString, Night> nights;
    for (int i = 0; i < hTimes.size(); i++) {
        const QString at = hTimes[i].toString();
        const int hour = at.mid(11, 2).toInt();
        if (hour >= 6 && hour < 20) continue;
        QString day = at.left(10);
        if (hour < 6) day = QDate::fromString(day, Qt::ISODate).addDays(-1).toString(Qt::ISODate);

        Night &night = nights[day];
        night.cloud.add(clouds[i]);
        night.humidity.add(humidity[i]);
        night.temperature.add(temps[i]);
        night.wind.add(windSpeeds[i]);
        if (hCodes[i].isDouble()) night.code = std::max(night.code, hCodes[i].toInt());
        if (hour >= 20 && clouds[i].isDouble()) night.evening = true;
        if (windDirs[i].isDouble()) {
            const double r = windDirs[i].toDouble() * kPi / 180.0;
            night.east += std::sin(r);
            night.north += std::cos(r);
            ++night.directions;
        }
    }

    for (auto it = nights.cbegin(); it != nights.cend(); ++it) {
        const Night &night = it.value();
        WeatherData &wd = m_weatherCache[it.key()];
        if (!night.evening || night.cloud.count < wd.nightHours) continue;
        wd.valid = true;
        wd.nightHours = night.cloud.count;
        wd.avgCloud = night.cloud.value();
        wd.avgHumidity = night.humidity.value();
        wd.hasTemp = night.temperature.count > 0;
        wd.nightTemp = night.temperature.value();
        wd.windSpeed = night.wind.value();
        if (night.code >= 0) wd.weatherCode = night.code;
        if (night.directions > 0) {
            const double angle = std::atan2(night.east, night.north) * 180.0 / kPi;
            wd.windDir = angle < 0 ? angle + 360.0 : angle;
        }
    }
}

WeatherData WeatherService::weatherForDate(const QString &dateStr) const
{
    return m_weatherCache.value(dateStr);
}

QString WeatherService::sky(int weatherCode, double avgCloud) const
{
    if (weatherCode >= 95) return QStringLiteral("storm");
    if ((weatherCode >= 71 && weatherCode <= 77) || weatherCode == 85 || weatherCode == 86) return QStringLiteral("snow");
    if (weatherCode >= 51) return QStringLiteral("rain");
    if (weatherCode >= 45) return QStringLiteral("fog");
    if (avgCloud < 20) return QStringLiteral("clear");
    if (avgCloud < 80) return QStringLiteral("partly");
    return QStringLiteral("cloud");
}

double WeatherService::moonAge(const QDateTime &date) const
{
    static const QDateTime newMoon(QDate(2000, 1, 6), QTime(18, 14), QTimeZone::utc());
    const double days = newMoon.secsTo(date) / 86400.0;
    const double age = std::fmod(days / 29.53058867, 1.0);
    return age < 0 ? age + 1.0 : age;
}
