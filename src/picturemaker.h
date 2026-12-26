#pragma once
#include <QAtomicInt>
#include <QImage>
#include <QRect>
#include <QString>
#include <vector>

class QFileDevice;

namespace PictureMaker {

struct Look {
    bool   automatic = false;
    double stretch = 0.1, clip = 99.0;
    int    denoise = 0;
    double brightness = 0.0, contrast = 1.0, gamma = 1.0, saturation = 1.0;
    bool   finish = false;
    double glow = 1.0, green = 1.0, sky = 0.12;
    bool   trim = false;
    double trimMore = 0.0;

    static Look from(const QString &query);
};

struct Levels {
    double low[3] = { 0.0, 0.0, 0.0 }, high[3] = { 1.0, 1.0, 1.0 };
    double knee = 0.1;
    double noisy = 0.0;
};

struct Level { double middle = 0.0, spread = 1.0; };

enum Progress { Running, Stopped, Finishing };

QImage make(const QString &path, const Look &look, bool deep = false, const QAtomicInt *state = nullptr, QRectF *shown = nullptr);
QRect  wholePart(const QImage &covered);
bool   writeTiff(QFileDevice &file, const QImage &picture, const QAtomicInt *state = nullptr);
void   forget();
Level  skyOf(std::vector<float> values);
double kneeFor(double x, double wanted);

}
