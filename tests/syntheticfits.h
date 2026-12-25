#pragma once

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QPointF>
#include <QRandomGenerator>
#include <QString>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <vector>

namespace SyntheticFits {

struct Frame {
    int width = 320;
    int height = 320;
    double shiftX = 0.0;
    double shiftY = 0.0;
    double starWidth = 1.6;
    double brightness = 9000.0;
    double background = 1000.0;
    double noise = 12.0;
    int starCount = 45;
    quint32 noiseSeed = 1;
    QString object = "M 42";
    QString imageType = "Light   ";
    QString bayerPattern;
    QString dateObs;
    QString siteLat;
    QString siteLong;
    QString ra;
    QString dec;
};

inline QByteArray card(const QString &text)
{
    return text.leftJustified(80, ' ', true).toLatin1();
}

inline QByteArray numberCard(const QString &key, const QString &value)
{
    return card(QString("%1= %2 / synthetic").arg(key, -8).arg(value, 20));
}

inline QByteArray textCard(const QString &key, const QString &value)
{
    return card(QString("%1= '%2'").arg(key, -8).arg(value));
}

inline void padToBlock(QByteArray &bytes, char fill)
{
    while (bytes.size() % 2880)
        bytes.append(fill);
}

inline QByteArray seestarStyleHeader(const Frame &f)
{
    QByteArray h;
    h += numberCard("SIMPLE", "T");
    h += numberCard("BITPIX", "16");
    h += numberCard("NAXIS", "2");
    h += numberCard("NAXIS1", QString::number(f.width));
    h += numberCard("NAXIS2", QString::number(f.height));
    h += numberCard("EXTEND", "T");
    h += numberCard("BZERO", "32768");
    h += numberCard("BSCALE", "1");
    h += textCard("CREATOR", "ZWO Seestar S30");
    h += textCard("IMAGETYP", f.imageType);
    h += numberCard("EXPTIME", "10.");
    h += numberCard("CCD-TEMP", "24.3125");
    h += numberCard("RA", f.ra.isEmpty() ? "83.8221" : f.ra);
    h += numberCard("DEC", f.dec.isEmpty() ? "-5.3911" : f.dec);
    h += textCard("DATE-OBS", f.dateObs.isEmpty() ? "2026-01-10T04:58:22.541225" : f.dateObs);
    if (!f.siteLat.isEmpty()) h += textCard("SITELAT", f.siteLat);
    if (!f.siteLong.isEmpty()) h += textCard("SITELONG", f.siteLong);
    while (h.size() < 36 * 80)
        h += card("COMMENT synthetic padding");
    h += textCard("FILTER", "IRCUT   ");
    if (!f.bayerPattern.isEmpty())
        h += textCard("BAYERPAT", f.bayerPattern);
    h += numberCard("GAIN", "200");
    h += numberCard("FOCUSPOS", "1194");
    h += textCard("TELESCOP", "S30_48ab12cd");
    h += textCard("OBJECT", f.object);
    h += numberCard("TOTALEXP", "10.");
    h += card("END");
    padToBlock(h, ' ');
    return h;
}

inline QList<QPointF> starPositions(const Frame &f)
{
    QRandomGenerator layout(77);
    QList<QPointF> stars;
    for (int attempt = 0; attempt < 20000 && stars.size() < f.starCount; ++attempt) {
        const QPointF p(15 + layout.generateDouble() * (f.width - 30),
                        15 + layout.generateDouble() * (f.height - 30));
        const bool crowded = std::any_of(stars.cbegin(), stars.cend(), [&](const QPointF &q) {
            return std::hypot(p.x() - q.x(), p.y() - q.y()) < 24.0;
        });
        if (!crowded)
            stars.append(p);
    }
    return stars;
}

inline bool write(const QString &path, const Frame &f)
{
    std::vector<double> px(size_t(f.width) * f.height, f.background);

    QRandomGenerator noise(f.noiseSeed);
    for (double &v : px)
        v += (noise.generateDouble() + noise.generateDouble() + noise.generateDouble() - 1.5) * 2.0 * f.noise;

    const QList<QPointF> stars = starPositions(f);
    const int reach = int(std::ceil(f.starWidth * 5));
    for (int i = 0; i < stars.size(); ++i) {
        const double cx = stars[i].x() + f.shiftX;
        const double cy = stars[i].y() + f.shiftY;
        const double peak = f.brightness * (0.35 + 0.65 * ((i * 37) % 100) / 100.0);
        for (int y = std::max(0, int(cy) - reach); y <= std::min(f.height - 1, int(cy) + reach); ++y) {
            for (int x = std::max(0, int(cx) - reach); x <= std::min(f.width - 1, int(cx) + reach); ++x) {
                const double d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                px[size_t(y) * f.width + x] += peak * std::exp(-d2 / (2 * f.starWidth * f.starWidth));
            }
        }
    }

    QByteArray data(qsizetype(px.size()) * 2, Qt::Uninitialized);
    for (size_t i = 0; i < px.size(); ++i) {
        const int stored = int(std::lround(std::clamp(px[i], 0.0, 65535.0))) - 32768;
        qToBigEndian<qint16>(qint16(stored), data.data() + i * 2);
    }
    padToBlock(data, '\0');

    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray header = seestarStyleHeader(f);
    return file.write(header) == header.size() && file.write(data) == data.size();
}

}
