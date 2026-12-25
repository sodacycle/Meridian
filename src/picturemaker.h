#pragma once
#include <QAtomicInt>
#include <QImage>
#include <QRect>
#include <QString>

class QFileDevice;

namespace PictureMaker {

struct Look {
    double stretch = 0.1, clip = 99.0;
    int    denoise = 0;
    double brightness = 0.0, contrast = 1.0, gamma = 1.0, saturation = 1.0;
    bool   finish = false;
    double glow = 1.0, green = 1.0, sky = 0.12;
    bool   trim = false;
    double trimMore = 0.0;

    static Look from(const QString &query);
};

enum Progress { Running, Stopped, Finishing };

QImage make(const QString &path, const Look &look, bool deep = false, const QAtomicInt *state = nullptr);
QRect  wholePart(const QImage &covered);
bool   writeTiff(QFileDevice &file, const QImage &picture, const QAtomicInt *state = nullptr);
void   forget();

}
