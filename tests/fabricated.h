#pragma once

#include "syntheticfits.h"
#include "plannerservice.h"

#include <QDir>
#include <QDateTime>
#include <QTimeZone>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>

namespace Fabricated {

struct Observer {
    double latitude = 0;
    double longitude = 0;
    QDate night;
    QString object;
};

inline QStringList names()
{
    return { QStringLiteral("M 42"), QStringLiteral("M 31"), QStringLiteral("NGC 7000"),
             QStringLiteral("Café d'étoiles"), QStringLiteral("Звёздное поле"),
             QStringLiteral("Νεφέλωμα Ω"), QStringLiteral("星雲"), QStringLiteral("سديم"),
             QStringLiteral("M 42_sub") };
}

inline bool bytes(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

inline bool makeFits(const QString &path, quint32 seed, const QString &object,
                     const QDateTime &when, double latitude, double longitude,
                     bool location = true, double ra = 0, double dec = 0)
{
    SyntheticFits::Frame f;
    f.width = 48;
    f.height = 48;
    f.starCount = 8;
    f.noiseSeed = seed;
    f.object = object;
    f.dateObs = when.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz"));
    f.ra = QString::number(ra, 'f', 6);
    f.dec = QString::number(dec, 'f', 6);
    if (location) {
        f.siteLat = QString::number(latitude, 'f', 5);
        f.siteLong = QString::number(longitude, 'f', 5);
    }
    return SyntheticFits::write(path, f);
}

inline bool makeLibrary(const QString &root, quint32 seed, CatalogService *catalog, QList<Observer> *observers = nullptr)
{
    QRandomGenerator rng(seed);
    PlannerService planner(catalog);
    for (int n = 0; n < 4; ++n) {
        Observer observer;
        observer.latitude = -80.0 + rng.generateDouble() * 160.0;
        observer.longitude = -180.0 + rng.generateDouble() * 360.0;
        observer.night = QDate(2026, 1, 1).addDays(int(rng.bounded(365)));
        planner.computeAt(observer.latitude, observer.longitude, 0,
                          QDateTime(observer.night, QTime(12, 0), QTimeZone::utc()).toMSecsSinceEpoch());
        if (!planner.night().dark || planner.objects()->entryCount() == 0) return false;
        const int howMany = 1 + int(rng.bounded(4));
        QSet<QString> selected;
        for (int x = 0; x < howMany; ++x) {
            PlannerEntry e;
            for (int tries = 0; tries < 100; ++tries) {
                e = planner.objects()->entryAt(int(rng.bounded(planner.objects()->entryCount())));
                if (!selected.contains(e.name)) break;
            }
            if (selected.contains(e.name)) continue;
            selected.insert(e.name);
            observer.object = e.name;
            const QString sub = QDir(root).filePath(QStringLiteral("%1_sub").arg(observer.object));
            const qint64 whenMs = qint64(e.fromMs) + qint64(rng.generateDouble() * std::max(1.0, e.untilMs - e.fromMs));
            const QDateTime when = QDateTime::fromMSecsSinceEpoch(whenMs, QTimeZone::utc());
            const QString stem = QStringLiteral("Light_%1_10.0s_IRCUT_%2-%3_%4.fit")
                .arg(observer.object, observer.night.toString(QStringLiteral("yyyyMMdd")), when.toString(QStringLiteral("HHmmss")))
                .arg(seed + n * 4 + x);
            if (!makeFits(QDir(sub).filePath(stem), seed + n * 4 + x, observer.object, when,
                          observer.latitude, observer.longitude, true, e.raHours * 15.0, e.decDeg)) return false;
            const QString base = stem.left(stem.size() - 4);
            if (!bytes(QDir(sub).filePath(base + QStringLiteral(".jpg")), QByteArray("jpeg")) ||
                !bytes(QDir(sub).filePath(base + QStringLiteral("_thn.jpg")), QByteArray("thumb"))) return false;
            if (observers) observers->append(observer);
        }
    }
        if (!bytes(QDir(root).filePath(QStringLiteral("Don't_$(run).sh")), QByteArray("#!/bin/sh\ntrue\n")) ||
            !bytes(QDir(root).filePath(QStringLiteral("name with $value and 'quote'.sh")), QByteArray("#!/bin/sh\ntrue\n"))) return false;
    const QString cal = QDir(root).filePath(QStringLiteral("Calibration"));
    for (const QString &type : { QStringLiteral("Dark"), QStringLiteral("Flat"), QStringLiteral("Bias") }) {
        SyntheticFits::Frame f;
        f.width = 8;
        f.height = 8;
        f.starCount = 0;
        f.object = type;
        f.imageType = type;
        if (!SyntheticFits::write(QDir(cal).filePath(type + QStringLiteral(".fit")), f)) return false;
    }
    if (!bytes(QDir(root).filePath(QStringLiteral("M 42_sub/broken.fit")), QByteArray("SIMPLE  = T"))) return false;
    return true;
}

}
