#pragma once

#include <QList>
#include <QString>
#include <optional>

namespace SolarSystem {

struct Spot {
    double raHours = 0.0;
    double decDeg = 0.0;
    double sunAu = 0.0;
    double earthAu = 0.0;
    double mag = 99.0;
    double sizeArcmin = 0.0;
    double litPercent = 100.0;
};

struct Comet {
    QString name;
    double perihelionJd = 0.0;
    double q = 0.0, e = 0.0;
    double argument = 0.0, node = 0.0, tilt = 0.0;
    double h = 99.0, slope = 4.0;
};

QStringList planets();
std::optional<Spot> planet(const QString &name, double jd);
Spot moon(double jd);
Spot comet(const Comet &comet, double jd);
std::optional<Comet> readComet(const QString &line);
QList<Comet> readComets(const QByteArray &file);
double julianDay(int year, int month, double day);

}
