#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTimeZone>
#include <cmath>
#include <functional>
#include <random>

namespace MadeUpStars {

struct Night {
    QString   name = QStringLiteral("Test Star");
    QDateTime start = QDateTime(QDate(2026, 11, 20), QTime(21, 0), QTimeZone::utc());
    double    hours = 4.0;
    double    every = 20.0;
    double    noise = 0.02;
    double    shift = 0.0;
    unsigned  seed = 1;
    std::function<double(double)> level = [](double) { return 10.0; };
    std::function<double(double)> cloud = [](double) { return 0.0; };
    QString   ra = QStringLiteral("83.8221");
    QString   dec = QStringLiteral("-5.3911");
};

inline QByteArray heading()
{
    return "Name,Type,RA,DEC,Valid Reference Stars,Reference magnitude,Mag(obs),Mag(err),X Axis,Y Axis,EXP,EXP start,EXP start(JD),"
           "EXP start(MJD),EXP end,EXP end(JD),EXP end(MJD),Is Variable,SNR\n";
}

inline QByteArray rows(const Night &night)
{
    std::mt19937 dice(night.seed);
    std::normal_distribution<double> spread(0.0, 1.0);
    QByteArray out;
    const int count = int(night.hours * 3600.0 / night.every);
    for (int i = 0; i < count; ++i) {
        const double hour = i * night.every / 3600.0, veil = night.cloud(hour), error = night.noise * (1.0 + 12.0 * veil);
        const QDateTime begin = night.start.addMSecs(qint64(i * night.every * 1000.0)), end = begin.addSecs(10);
        const double jd = begin.toMSecsSinceEpoch() / 86400000.0 + 2440587.5, after = jd + 10.0 / 86400.0;
        const auto fixed = [](double v, int places) { return QByteArray::number(v, 'f', places); };
        out += night.name.toUtf8() + ",Non-reference star," + night.ra.toUtf8() + ',' + night.dec.toUtf8() + ",15,/,"
             + fixed(night.level(hour) + night.shift + veil * 0.3 + spread(dice) * error, 6) + ',' + fixed(error, 6) + ','
             + fixed(540.0 + spread(dice), 3) + ',' + fixed(960.0 + spread(dice), 3) + ",10.0s," + begin.toString("yyyy.MM.dd HH:mm:ss").toLatin1() + ','
             + fixed(jd, 8) + ',' + fixed(jd - 2400000.5, 8) + ',' + end.toString("yyyy.MM.dd HH:mm:ss").toLatin1() + ',' + fixed(after, 8) + ','
             + fixed(after - 2400000.5, 8) + ",false," + fixed(1.0857 / error, 3) + '\n';
    }
    return out;
}

inline QByteArray file(const Night &night) { return heading() + rows(night); }

inline double dip(double hour, double middle, double halfWidth, double depth)
{
    const double apart = std::abs(hour - middle) / halfWidth;
    return apart >= 1.0 ? 0.0 : depth * (0.5 + 0.5 * std::cos(apart * 3.14159265358979));
}

inline double sawtooth(double hour, double period, double height)
{
    const double phase = hour / period - std::floor(hour / period);
    return phase < 0.2 ? height * (1.0 - phase / 0.2) : height * (phase - 0.2) / 0.8;
}

inline QStringList writeTwoStars(const QString &folder)
{
    Night once;
    once.name = QStringLiteral("Algol");
    once.start = QDateTime(QDate(2026, 11, 29), QTime(2, 30), QTimeZone::utc());
    once.level = [](double hour) { return 7.4 + dip(hour, 2.0, 1.5, 0.65); };
    once.cloud = [](double hour) { return dip(hour, 3.6, 0.25, 1.0); };
    QByteArray several = heading();
    for (int i = 0; i < 3; ++i) {
        Night night;
        night.name = QStringLiteral("RR Lyr");
        night.start = QDateTime(QDate(2026, 11, 21), QTime(3, 30), QTimeZone::utc()).addDays(i * 2);
        night.seed = unsigned(7 + i);
        night.shift = i * 0.06;
        night.level = [i](double hour) { return 7.2 + sawtooth(hour + i * 5.0, 13.6, 0.8); };
        several += rows(night);
    }
    QStringList files;
    if (!QDir().mkpath(folder)) return files;
    for (const auto &[name, text] : { std::pair(QStringLiteral("Algol"), file(once)), std::pair(QStringLiteral("RR Lyr"), several) }) {
        QFile out(folder + '/' + name + QStringLiteral(".csv"));
        if (out.open(QIODevice::WriteOnly) && out.write(text) == text.size()) files << out.fileName();
    }
    return files;
}

}
