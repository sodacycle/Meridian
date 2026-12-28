#pragma once
#include <QAtomicInt>
#include <QByteArray>
#include <QList>
#include <QString>
#include <limits>

namespace LightCurve {

constexpr double kUnknown = std::numeric_limits<double>::quiet_NaN();

struct Point {
    double jd = 0.0;
    double magnitude = 0.0;
    double error = kUnknown;
    double signal = kUnknown;
    double x = kUnknown;
    double y = kUnknown;
};

struct Row {
    Point   point;
    QString name;
    double  ra = kUnknown;
    double  dec = kUnknown;
    bool    reference = false;
    bool    variable = false;
};

struct Contents {
    enum class Kind { Log, WholePhoto, SomethingElse, Unreadable, TooBig };
    Kind       kind = Kind::SomethingElse;
    QList<Row> rows;
    int        unusable = 0;
};

struct Limits {
    double signal = 10.0;
    double error = 0.1;
    bool operator==(const Limits &other) const { return signal == other.signal && error == other.error; }
};

enum class Weakness { None, LowSignal, LargeError, NothingKnown };

struct Average {
    double jd = 0.0;
    double magnitude = 0.0;
    double error = 0.0;
    int    count = 0;
};

struct Verdict {
    enum class Shape { TooFew, Steady, Fainter, Brighter, Dip, Peak, UpAndDown };
    Shape  shape = Shape::TooFew;
    double size = 0.0;
    double noise = 0.0;
};

Contents read(const QString &path, const QAtomicInt *stop = nullptr);
Contents parse(const QByteArray &text, const QAtomicInt *stop = nullptr);

Weakness       weakness(const Point &point, const Limits &limits = {});
QList<Average> averages(const QList<Point> &points, int minutes);
Verdict        judge(const QList<Point> &night, const Limits &limits = {});
double         median(QList<double> values);

}
