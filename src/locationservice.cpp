#include "locationservice.h"
#include "coarselocation.h"
#include <QGeoPositionInfo>
#include <QGeoCoordinate>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

LocationService::LocationService(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{}

void LocationService::requestLocation()
{
    if (!m_posSource) {
        m_posSource = QGeoPositionInfoSource::createDefaultSource(this);
        if (m_posSource) {
            connect(m_posSource, &QGeoPositionInfoSource::positionUpdated,
                    this, &LocationService::onPositionUpdated);
            connect(m_posSource, &QGeoPositionInfoSource::errorOccurred,
                    this, &LocationService::onPositioningError);
        }
    }

    if (m_posSource) {
        setState(State::Requesting);
        m_posSource->requestUpdate(8000);
    } else {
        tryIPFallback();
    }
}

void LocationService::onPositionUpdated(const QGeoPositionInfo &info)
{
    if (!info.coordinate().isValid()) {
        tryIPFallback();
        return;
    }
    deliver(info.coordinate().latitude(), info.coordinate().longitude(), "GPS");
}

void LocationService::onPositioningError(QGeoPositionInfoSource::Error error)
{
    Q_UNUSED(error)
    if (!m_ipPending)
        tryIPFallback();
}

void LocationService::tryIPFallback()
{
    if (m_ipPending) return;
    m_ipPending = true;
    setState(State::RequestingViaIp);

    QNetworkReply *reply = m_network->get(
        QNetworkRequest(QUrl("https://ipinfo.io/json")));

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        m_ipPending = false;
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            setState(State::Unavailable);
            return;
        }

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString locStr  = obj["loc"].toString();
        const QStringList parts = locStr.split(',');
        if (parts.size() != 2) { setState(State::Unavailable); return; }

        bool okLat, okLon;
        const double lat = parts[0].toDouble(&okLat);
        const double lon = parts[1].toDouble(&okLon);
        if (!okLat || !okLon || !isPlace(lat, lon)) { setState(State::Unavailable); return; }

        const QString city = obj["city"].toString();
        deliver(lat, lon, "IP", city);
    });
}

void LocationService::deliver(double lat, double lon,
                               const QString &sourceLabel,
                               const QString &city)
{
    const bool sameText = m_state == State::Located && m_source == sourceLabel && m_city == city;
    m_located = true;
    m_city    = city;
    m_source  = sourceLabel;
    m_state   = State::Located;
    emit locatedChanged();
    if (!sameText) emit statusChanged();

    emit locationObtained(lat, lon);
}

QString LocationService::status() const
{
    switch (m_state) {
    case State::NotLocated:      return tr("Not located");
    case State::Requesting:      return tr("Requesting…");
    case State::RequestingViaIp: return tr("Requesting via IP…");
    case State::Unavailable:     return tr("Location unavailable");
    case State::Located:
        return m_city.isEmpty() ? tr("Located via %1").arg(m_source)
                                : tr("Located via %1 (%2)").arg(m_source, m_city);
    }
    return {};
}

void LocationService::setState(State state)
{
    if (m_state == state) return;
    m_state = state;
    emit statusChanged();
}

void LocationService::retranslate()
{
    emit statusChanged();
}
