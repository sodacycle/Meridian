#pragma once

#include "solarsystem.h"
#include "tonightpicksmodel.h"
#include <QAbstractListModel>
#include <QNetworkAccessManager>
#include <QtQml/qqmlregistration.h>
#include <functional>

class MovingObjectsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active          READ active      WRITE setActive      NOTIFY inputChanged)
    Q_PROPERTY(double latitude      READ latitude    WRITE setLatitude    NOTIFY inputChanged)
    Q_PROPERTY(double longitude     READ longitude   WRITE setLongitude   NOTIFY inputChanged)
    Q_PROPERTY(int nightOffset      READ nightOffset WRITE setNightOffset NOTIFY inputChanged)
    Q_PROPERTY(double faintest      READ faintest    WRITE setFaintest    NOTIFY inputChanged)
    Q_PROPERTY(QVariantList viewSectors READ viewSectors WRITE setViewSectors NOTIFY inputChanged)
    Q_PROPERTY(double viewMinAltitude   READ viewMinAltitude WRITE setViewMinAltitude NOTIFY inputChanged)
    Q_PROPERTY(bool viewFilterEnabled   READ viewFilterEnabled WRITE setViewFilterEnabled NOTIFY inputChanged)
    Q_PROPERTY(int  count     READ count     NOTIFY picksChanged)
    Q_PROPERTY(bool getsDark  READ getsDark  NOTIFY picksChanged)
    Q_PROPERTY(bool noComets  READ noComets  NOTIFY picksChanged)
    Q_PROPERTY(bool showsComets READ showsComets NOTIFY picksChanged)

public:
    struct Pick {
        PlannerEntry entry;
        double azimuth = 0.0;
        double litPercent = 0.0;
    };

    explicit MovingObjectsModel(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool active() const { return m_active; }
    double latitude() const { return m_latitude; }
    double longitude() const { return m_longitude; }
    int nightOffset() const { return m_nightOffset; }
    double faintest() const { return m_faintest; }
    QVariantList viewSectors() const { return m_viewSectors; }
    double viewMinAltitude() const { return m_viewMinAltitude; }
    bool viewFilterEnabled() const { return m_viewFilterEnabled; }
    int count() const { return int(m_picks.size()); }
    bool getsDark() const { return m_getsDark; }
    bool noComets() const { return m_comets.isEmpty() && !m_fetching; }
    bool showsComets() const { return !m_picks.isEmpty() && m_picks.last().entry.type == QLatin1String("Comet"); }

    void setActive(bool v);
    void setLatitude(double v);
    void setLongitude(double v);
    void setNightOffset(int v);
    void setFaintest(double v);
    void setViewSectors(const QVariantList &v);
    void setViewMinAltitude(double v);
    void setViewFilterEnabled(bool v);

    Q_INVOKABLE PlannerEntry entryAt(int row) const;
    Q_INVOKABLE void refresh();

    static QList<SolarSystem::Comet> keptComets();
    static QList<Pick> choose(const QList<SolarSystem::Comet> &comets, double latitude, double longitude, qint64 nowMs, int nightOffset,
                              double faintest, const std::function<bool(double, double)> &inView, bool *dark = nullptr);

signals:
    void inputChanged();
    void picksChanged();

private:
    void touch();
    void fetchComets();
    void useComets(const QByteArray &file);
    template <typename T> void change(T &mine, const T &value);

    QNetworkAccessManager *m_network;
    QList<SolarSystem::Comet> m_comets;
    QList<Pick> m_picks;
    QVariantList m_viewSectors;
    double m_latitude = 0.0, m_longitude = 0.0, m_faintest = 12.0, m_viewMinAltitude = 15.0;
    int  m_nightOffset = 0;
    bool m_viewFilterEnabled = false, m_active = false, m_getsDark = true, m_queued = false, m_fetching = false;
    qint64 m_cometsAsked = 0;
};
