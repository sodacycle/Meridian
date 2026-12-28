#pragma once
#include "lightcurvereader.h"
#include <QAtomicInt>
#include <QDateTime>
#include <QFuture>
#include <QHash>
#include <QObject>
#include <QSharedPointer>
#include <QStringList>
#include <QTimeZone>
#include <QVariantList>
#include <functional>

class LightCurves : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool reading READ reading NOTIFY readingChanged)
    Q_PROPERTY(bool hasStars READ hasStars NOTIFY changed)
    Q_PROPERTY(QVariantList stars READ stars NOTIFY changed)
    Q_PROPERTY(int photoLists READ photoLists NOTIFY changed)
    Q_PROPERTY(QStringList unreadable READ unreadable NOTIFY changed)

public:
    struct Night {
        QString date;
        QList<LightCurve::Point> points;
        LightCurve::Verdict verdict;
    };
    struct Star {
        QString key;
        QString name;
        bool    variable = false;
        bool    reference = false;
        int     repeated = 0;
        QList<LightCurve::Point> points;
        QList<Night> nights;
    };
    struct Found {
        QList<QSharedPointer<Star>> stars;
        QStringList unreadable;
        int  photoLists = 0;
        bool stopped = false;
    };

    explicit LightCurves(QObject *parent = nullptr);
    ~LightCurves() override;

    bool reading() const { return m_reading; }
    bool hasStars() const { return !m_found.stars.isEmpty(); }
    QVariantList stars() const;
    int photoLists() const { return m_found.photoLists; }
    QStringList unreadable() const { return m_found.unreadable; }

    const LightCurve::Limits &limits() const { return m_limits; }
    void setTelescope(const QString &mountPath) { m_telescope = mountPath; }
    static const QList<LightCurve::Point> &pointsIn(const Star &star, const QString &night);

    void setFiles(const QStringList &files);
    QSharedPointer<const Star> star(const QString &key) const;

    Q_INVOKABLE QVariantList nights(const QString &key) const;
    Q_INVOKABLE QString summary(const QString &key, const QString &night) const;
    Q_INVOKABLE bool levelsDiffer(const QString &key) const;
    Q_INVOKABLE int weakPoints(const QString &key, const QString &night) const;

    Q_INVOKABLE void setLimits(double signal, double error);
    Q_INVOKABLE int pointCount(const QString &key, const QString &night) const;
    Q_INVOKABLE QVariantMap row(const QString &key, const QString &night, int index) const;
    Q_INVOKABLE QString chooseAndWrite(const QString &kind, const QString &key, const QString &night);
    QString write(const QString &path, const QString &kind, const QString &key, const QString &night) const;
    QString tableText(const QString &key, const QString &night) const;
    QString vstarText(const QString &key, const QString &night) const;
    QString askWhere(const QString &title, const QString &key, const QString &night, const QString &ending, const QString &filter) const;
    QString savedText(bool written, const QString &path) const;
    bool onTelescope(const QString &path) const;

    static qint64 msOf(double jd);
    static QString dateText(const QString &night, bool withYear = true);
    static QString timeText(double jd);

public slots:
    void retranslate();

signals:
    void changed();
    void readingChanged();

private:
    struct Kept { qint64 size = 0; QDateTime time; LightCurve::Contents contents; };
    using Shelf = QHash<QString, Kept>;

    void start();
    using Zones = std::function<QTimeZone(qint64)>;
    static Found gather(const QStringList &files, Shelf &shelf, const Zones &zones, const LightCurve::Limits &limits, const QAtomicInt &stop);
    static void divide(Star &star, const Zones &zones, const LightCurve::Limits &limits);

    QStringList m_files;
    QString m_telescope;
    LightCurve::Limits m_limits;
    QSharedPointer<Shelf> m_shelf;
    Found      m_found;
    QFuture<Found> m_job;
    QAtomicInt m_stop;
    bool m_reading = false;
    bool m_again = false;
};
