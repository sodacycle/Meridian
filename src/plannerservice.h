#pragma once
#include <QObject>
#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariant>
#include "catalogservice.h"

struct PlannerEntry {
    Q_GADGET
    Q_PROPERTY(QString name          MEMBER name)
    Q_PROPERTY(QString commonName    MEMBER commonName)
    Q_PROPERTY(QString type          MEMBER type)
    Q_PROPERTY(QString constellation MEMBER constellation)
    Q_PROPERTY(double  mag           MEMBER mag)
    Q_PROPERTY(double  sizeArcmin    MEMBER sizeArcmin)
    Q_PROPERTY(double  raHours       MEMBER raHours)
    Q_PROPERTY(double  decDeg        MEMBER decDeg)
    Q_PROPERTY(double  altAtMidnight MEMBER altAtMidnight)
    Q_PROPERTY(double  peakAlt       MEMBER peakAlt)
    Q_PROPERTY(double  windowH       MEMBER windowH)
    Q_PROPERTY(bool    circumpolar   MEMBER circumpolar)
    Q_PROPERTY(bool    allNight      MEMBER allNight)
    Q_PROPERTY(double  fromMs        MEMBER fromMs)
    Q_PROPERTY(double  untilMs       MEMBER untilMs)
    Q_PROPERTY(double  bestMs        MEMBER bestMs)
public:
    QString name;
    QString commonName;
    QString type;
    QString constellation;
    double  mag           = 99.0;
    double  sizeArcmin    = 0.0;
    double  raHours       = 0.0;
    double  decDeg        = 0.0;
    double  altAtMidnight = 0.0;
    double  peakAlt       = 0.0;
    double  windowH       = 0.0;
    bool    circumpolar   = false;
    bool    allNight      = false;
    double  fromMs        = 0.0;
    double  untilMs       = 0.0;
    double  bestMs        = 0.0;
};
Q_DECLARE_METATYPE(PlannerEntry)

struct NightTimes {
    Q_GADGET
    Q_PROPERTY(bool   dark       MEMBER dark)
    Q_PROPERTY(bool   twilight   MEMBER twilight)
    Q_PROPERTY(double midnightMs MEMBER midnightMs)
    Q_PROPERTY(double sunsetMs   MEMBER sunsetMs)
    Q_PROPERTY(double sunriseMs  MEMBER sunriseMs)
    Q_PROPERTY(double duskMs     MEMBER duskMs)
    Q_PROPERTY(double dawnMs     MEMBER dawnMs)
public:
    bool   dark       = false;
    bool   twilight   = false;
    double midnightMs = 0.0;
    double sunsetMs   = 0.0;
    double sunriseMs  = 0.0;
    double duskMs     = 0.0;
    double dawnMs     = 0.0;
};
Q_DECLARE_METATYPE(NightTimes)

class VisibleObjectsModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        CommonNameRole,
        TypeRole,
        ConstellationRole,
        MagRole,
        SizeArcminRole,
        RaHoursRole,
        DecDegRole,
        AltAtMidnightRole,
        PeakAltRole,
        WindowHRole,
        CircumpolarRole,
        AllNightRole,
        FromMsRole,
        UntilMsRole,
        BestMsRole
    };

    explicit VisibleObjectsModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setEntries(const QList<PlannerEntry> &entries);
    Q_INVOKABLE int entryCount() const;
    Q_INVOKABLE PlannerEntry entryAt(int index) const;
    Q_INVOKABLE void sortBy(const QString &column, bool ascending);
    Q_INVOKABLE void setFilter(const QString &text);
    Q_INVOKABLE void setKind(const QString &kind);
    Q_INVOKABLE void setAllNightOnly(bool on);
    Q_INVOKABLE PlannerEntry find(const QString &name) const;
    static bool isKind(const QString &type, const QString &kind);

private:
    void rebuild();

    QList<PlannerEntry> m_entries;
    QList<PlannerEntry> m_allEntries;
    QString m_filter;
    QString m_kind;
    bool    m_allNightOnly = false;
    QString m_sortCol;
    bool    m_sortAsc = false;
};

class PlannerService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(VisibleObjectsModel* objects READ objects CONSTANT)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(NightTimes night READ night NOTIFY nightChanged)

public:
    explicit PlannerService(CatalogService *catalog, QObject *parent = nullptr);

    VisibleObjectsModel *objects() const { return m_model; }
    bool ready() const { return m_ready; }
    NightTimes night() const { return m_night; }

    Q_INVOKABLE void compute(double lat, double lon, int nightOffset);
    Q_INVOKABLE void setViewFilter(const QVariantList &sectors, double minAltDeg, bool enabled);

    void computeAt(double lat, double lon, int nightOffset, qint64 nowMs);

    static NightTimes nightTimes(double lat, double lon, qint64 nowMs, int nightOffset);
    static double sunAltitude(qint64 ms, double lat, double lon);
    Q_INVOKABLE NightTimes nightFor(double lat, double lon, int nightOffset) const;

    Q_INVOKABLE double toJD(double epochMs) const;
    Q_INVOKABLE double lst(double jd, double lonDeg) const;
    Q_INVOKABLE double altitudeDeg(double raH, double decDeg, double latDeg, double lstDeg) const;
    Q_INVOKABLE double azimuthDeg(double raH, double decDeg, double latDeg, double lstDeg) const;

signals:
    void readyChanged();
    void nightChanged();

private:
    void   doCompute();

    CatalogService      *m_catalog;
    VisibleObjectsModel *m_model;
    bool   m_ready       = false;
    double m_lat         = 0.0;
    double m_lon         = 0.0;
    int    m_nightOffset = 0;
    qint64 m_nowMs       = 0;
    NightTimes m_night;

    bool        m_viewFilter  = false;
    double      m_viewMinAlt  = 15.0;
    QList<bool> m_viewSectors { true, true, true, true, true, true, true, true };
};
