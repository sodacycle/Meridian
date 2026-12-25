#pragma once
#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include "plannerservice.h"

class CatalogService;

struct TonightPick {
    PlannerEntry entry;
    qint64 bestMs   = 0;
    double altitude = 0.0;
    double azimuth  = 0.0;
};

class TonightPicksModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject* catalog     READ catalog     WRITE setCatalog     NOTIFY inputChanged)
    Q_PROPERTY(double latitude      READ latitude    WRITE setLatitude    NOTIFY inputChanged)
    Q_PROPERTY(double longitude     READ longitude   WRITE setLongitude   NOTIFY inputChanged)
    Q_PROPERTY(int nightOffset      READ nightOffset WRITE setNightOffset NOTIFY inputChanged)
    Q_PROPERTY(QVariantList viewSectors READ viewSectors WRITE setViewSectors NOTIFY inputChanged)
    Q_PROPERTY(double viewMinAltitude   READ viewMinAltitude WRITE setViewMinAltitude NOTIFY inputChanged)
    Q_PROPERTY(bool viewFilterEnabled   READ viewFilterEnabled WRITE setViewFilterEnabled NOTIFY inputChanged)
    Q_PROPERTY(int  count    READ count    NOTIFY picksChanged)
    Q_PROPERTY(bool getsDark READ getsDark NOTIFY picksChanged)

public:
    enum Roles {
        ObjectNameRole = Qt::UserRole + 1,
        TitleRole,
        KindRole,
        KindTextRole,
        ConstellationRole,
        BestTimeRole,
        WhereRole
    };

    struct Night {
        QList<qint64> darkMs;
    };

    explicit TonightPicksModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QObject *catalog() const;
    double latitude() const { return m_latitude; }
    double longitude() const { return m_longitude; }
    int nightOffset() const { return m_nightOffset; }
    QVariantList viewSectors() const { return m_viewSectors; }
    double viewMinAltitude() const { return m_viewMinAltitude; }
    bool viewFilterEnabled() const { return m_viewFilterEnabled; }
    int count() const { return static_cast<int>(m_picks.size()); }
    bool getsDark() const { return m_getsDark; }

    void setCatalog(QObject *catalog);
    void setLatitude(double v);
    void setLongitude(double v);
    void setNightOffset(int v);
    void setViewSectors(const QVariantList &v);
    void setViewMinAltitude(double v);
    void setViewFilterEnabled(bool v);

    Q_INVOKABLE int rowOf(const QString &objectName) const;
    Q_INVOKABLE PlannerEntry entryAt(int row) const;
    Q_INVOKABLE void refresh();

    Q_INVOKABLE static QString titleFor(const QString &objectName, const QString &commonNames);
    Q_INVOKABLE static QString kindFor(const QString &type);
    Q_INVOKABLE static QString kindTextFor(const QString &type);
    Q_INVOKABLE static QString typeText(const QString &type);
    static QString bestText(qint64 bestMs, qint64 nowMs);
    static QString whereText(double altitude, double azimuth);

    static double sunAltitude(const PlannerService &sky, qint64 ms, double latitude, double longitude);
    static Night nightFor(const PlannerService &sky, qint64 nowMs, double latitude, double longitude, int nightOffset);
    QList<TonightPick> choose(const Night &night, int limit) const;

signals:
    void inputChanged();
    void picksChanged();

private:
    void touch();
    bool inView(double altitude, double azimuth) const;

    CatalogService *m_catalog = nullptr;
    PlannerService *m_sky     = nullptr;
    double m_latitude    = 0.0;
    double m_longitude   = 0.0;
    int    m_nightOffset = 0;
    QVariantList m_viewSectors;
    double m_viewMinAltitude   = 15.0;
    bool   m_viewFilterEnabled = false;
    bool   m_getsDark = true;
    bool   m_queued   = false;
    QList<TonightPick> m_picks;
};
