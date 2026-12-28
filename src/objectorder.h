#pragma once
#include "catalogservice.h"
#include "solarsystem.h"
#include "tonightpicksmodel.h"

#include <QHash>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <limits>

class PhotoGalleryModel;

class ObjectOrder : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject* gallery      READ gallery      WRITE setGallery      NOTIFY galleryChanged)
    Q_PROPERTY(QObject* catalog      READ catalog      WRITE setCatalog      NOTIFY inputChanged)
    Q_PROPERTY(QString order         READ order        WRITE setOrder        NOTIFY orderChanged)
    Q_PROPERTY(double latitude       READ latitude     WRITE setLatitude     NOTIFY inputChanged)
    Q_PROPERTY(double longitude      READ longitude    WRITE setLongitude    NOTIFY inputChanged)
    Q_PROPERTY(QVariantList viewSectors MEMBER m_viewSectors WRITE setViewSectors NOTIFY inputChanged)
    Q_PROPERTY(double viewMinAltitude   MEMBER m_viewMinAltitude WRITE setViewMinAltitude NOTIFY inputChanged)
    Q_PROPERTY(bool viewFilterEnabled   MEMBER m_viewFilterEnabled WRITE setViewFilterEnabled NOTIFY inputChanged)

public:
    static constexpr int FactRole = Qt::UserRole + 100;

    explicit ObjectOrder(QObject *parent = nullptr);

    QObject *gallery() const;
    QObject *catalog() const { return m_catalog; }
    QString  order() const { return m_order; }
    double   latitude() const { return m_latitude; }
    double   longitude() const { return m_longitude; }

    void setGallery(QObject *gallery);
    void setCatalog(QObject *catalog);
    void setOrder(const QString &order);
    void setLatitude(double v);
    void setLongitude(double v);
    void setViewSectors(const QVariantList &v);
    void setViewMinAltitude(double v);
    void setViewFilterEnabled(bool v);

    static QStringList orders();

    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    Q_INVOKABLE void refresh();
    void refreshAt(qint64 nowMs);

    int skyRuns() const { return m_skyRuns; }
    int cometReads() const { return m_cometReads; }

signals:
    void galleryChanged();
    void inputChanged();
    void orderChanged();

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    static constexpr double kLast = std::numeric_limits<double>::infinity();

    enum Body { Unplaced, Fixed, Sun, Moon, Planet, Comet };

    struct Fact {
        QString key;
        Body    body    = Unplaced;
        double  raHours = 0.0;
        double  decDeg  = 0.0;
        double  mag     = 99.0;
        double  fame    = kLast;

        bool operator==(const Fact &other) const
        {
            return key == other.key && body == other.body && raHours == other.raHours && decDeg == other.decDeg
                && mag == other.mag && fame == other.fame;
        }
    };

    void outdate();
    void forgetSky();
    void listChanged();
    void readComets() const;
    void readCatalog() const;
    void learn() const;
    void learnSky() const;
    void learnBrightness() const;
    SolarSystem::Spot spotOf(const Fact &fact, double day) const;
    void measure() const;
    bool hasPlace() const { return m_latitude != 0.0 || m_longitude != 0.0; }
    QString factFor(int sourceRow) const;

    QPointer<PhotoGalleryModel> m_gallery;
    QPointer<CatalogService>    m_catalog;
    QString m_order = QStringLiteral("newest");
    double  m_latitude  = 0.0;
    double  m_longitude = 0.0;
    QVariantList m_viewSectors;
    double  m_viewMinAltitude   = 15.0;
    bool    m_viewFilterEnabled = false;
    qint64  m_nowMs = 0;

    mutable QHash<QString, CatalogEntry> m_known;
    mutable QHash<QString, SolarSystem::Comet> m_comets;
    mutable QList<Fact> m_facts;
    mutable bool        m_learned = false;

    mutable TonightPicksModel::Night m_night;
    mutable QList<QList<double>> m_heights;
    mutable bool   m_skyLearned = false;
    mutable qint64 m_skyFromMs  = 0;
    mutable qint64 m_skyUntilMs = 0;

    mutable QList<double> m_mags;
    mutable qint64 m_magsMs = 0;

    mutable bool          m_measured   = false;
    mutable qint64        m_measuredMs = 0;
    mutable QList<double> m_ranks;
    mutable QList<qint64> m_bestMs;

    mutable int m_skyRuns    = 0;
    mutable int m_cometReads = 0;
};
