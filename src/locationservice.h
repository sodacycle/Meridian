#pragma once
#include <QObject>
#include <QGeoPositionInfoSource>
#include <QNetworkAccessManager>

class LocationService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status  READ status  NOTIFY statusChanged)
    Q_PROPERTY(bool    searching   READ searching   NOTIFY statusChanged)
    Q_PROPERTY(bool    failed      READ failed      NOTIFY statusChanged)
    Q_PROPERTY(bool    located READ located NOTIFY locatedChanged)
    Q_PROPERTY(QString city    READ city    NOTIFY locatedChanged)

public:
    explicit LocationService(QObject *parent = nullptr);

    QString status()  const;
    bool    searching()   const { return m_state == State::Requesting || m_state == State::RequestingViaIp; }
    bool    failed()      const { return m_state == State::Unavailable; }
    bool    located() const { return m_located; }
    QString city()    const { return m_city;    }

    Q_INVOKABLE void requestLocation();

public slots:
    void retranslate();

signals:
    void locationObtained(double lat, double lon);
    void statusChanged();
    void locatedChanged();

private slots:
    void onPositionUpdated(const QGeoPositionInfo &info);
    void onPositioningError(QGeoPositionInfoSource::Error error);

private:
    enum class State { NotLocated, Requesting, RequestingViaIp, Unavailable, Located };

    void tryIPFallback();
    void setState(State state);
    void deliver(double lat, double lon, const QString &sourceLabel,
                 const QString &city = QString());

    QGeoPositionInfoSource *m_posSource = nullptr;
    QNetworkAccessManager  *m_network;
    State   m_state = State::NotLocated;
    QString m_source;
    QString m_city;
    bool    m_located   = false;
    bool    m_ipPending = false;
};
