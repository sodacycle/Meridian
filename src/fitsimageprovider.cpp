#include "fitsimageprovider.h"
#include "fitsparser.h"
#include "fitspixelreader.h"
#include "picturemaker.h"
#include "skyplacement.h"
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

FitsImageProvider::FitsImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{}

static inline double asinhStretch(double x, double a)
{
    return std::asinh(x / a) / std::asinh(1.0 / a);
}

using PictureMaker::Levels;

struct StretchParams { double vmin, vmax; };

static StretchParams computeParams(const std::vector<float>& sorted, double p = 99.0)
{
    const int ns = static_cast<int>(sorted.size());
    if (ns == 0) return {0.0, 1.0};

    const double halfTail = (100.0 - p) * 0.005;
    const int lo = static_cast<int>((ns - 1) * halfTail);
    const int hi = static_cast<int>((ns - 1) * (1.0 - halfTail));

    const double middle = sorted[ns / 2];
    const double skyNoise = (middle - sorted[ns / 4]) / 0.6745;
    const double vmin = std::max<double>(sorted[lo], middle - 2.8 * skyNoise);
    const double vmax = sorted[hi];

    if (vmax - vmin < 1e-6) return {vmin, vmin + 1.0};
    return {vmin, vmax};
}

static void applyBoxBlur(QImage& img, int r)
{
    if (r <= 0 || img.isNull()) return;
    const int W = img.width(), H = img.height();
    const bool isRGB = (img.format() == QImage::Format_RGB32);

    if (isRGB) {
        std::vector<int> rB(W), gB(W), bB(W), rO(W), gO(W), bO(W);
        for (int y = 0; y < H; ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
            for (int x = 0; x < W; ++x) {
                rB[x] = qRed(row[x]); gB[x] = qGreen(row[x]); bB[x] = qBlue(row[x]);
            }
            int sR = 0, sG = 0, sB = 0;
            for (int k = 0; k <= std::min(r, W-1); ++k) { sR += rB[k]; sG += gB[k]; sB += bB[k]; }
            for (int x = 0; x < W; ++x) {
                const int w = std::min(x+r+1, W) - std::max(0, x-r);
                rO[x] = sR/w; gO[x] = sG/w; bO[x] = sB/w;
                if (x+r+1 < W) { sR += rB[x+r+1]; sG += gB[x+r+1]; sB += bB[x+r+1]; }
                if (x-r   >= 0) { sR -= rB[x-r];   sG -= gB[x-r];   sB -= bB[x-r]; }
            }
            for (int x = 0; x < W; ++x) row[x] = qRgb(rO[x], gO[x], bO[x]);
        }
        std::vector<int> rC(H), gC(H), bC(H), rCO(H), gCO(H), bCO(H);
        for (int x = 0; x < W; ++x) {
            for (int y = 0; y < H; ++y) {
                const QRgb p = reinterpret_cast<const QRgb*>(img.constScanLine(y))[x];
                rC[y] = qRed(p); gC[y] = qGreen(p); bC[y] = qBlue(p);
            }
            int sR = 0, sG = 0, sB = 0;
            for (int k = 0; k <= std::min(r, H-1); ++k) { sR += rC[k]; sG += gC[k]; sB += bC[k]; }
            for (int y = 0; y < H; ++y) {
                const int w = std::min(y+r+1, H) - std::max(0, y-r);
                rCO[y] = sR/w; gCO[y] = sG/w; bCO[y] = sB/w;
                if (y+r+1 < H) { sR += rC[y+r+1]; sG += gC[y+r+1]; sB += bC[y+r+1]; }
                if (y-r   >= 0) { sR -= rC[y-r];   sG -= gC[y-r];   sB -= bC[y-r]; }
            }
            for (int y = 0; y < H; ++y)
                reinterpret_cast<QRgb*>(img.scanLine(y))[x] = qRgb(rCO[y], gCO[y], bCO[y]);
        }
    } else {
        std::vector<int> buf(W), out(W);
        for (int y = 0; y < H; ++y) {
            uchar* row = img.scanLine(y);
            for (int x = 0; x < W; ++x) buf[x] = row[x];
            int s = 0;
            for (int k = 0; k <= std::min(r, W-1); ++k) s += buf[k];
            for (int x = 0; x < W; ++x) {
                out[x] = s / (std::min(x+r+1, W) - std::max(0, x-r));
                if (x+r+1 < W) s += buf[x+r+1];
                if (x-r   >= 0) s -= buf[x-r];
            }
            for (int x = 0; x < W; ++x) row[x] = static_cast<uchar>(out[x]);
        }
        std::vector<int> col(H), colO(H);
        for (int x = 0; x < W; ++x) {
            for (int y = 0; y < H; ++y) col[y] = img.constScanLine(y)[x];
            int s = 0;
            for (int k = 0; k <= std::min(r, H-1); ++k) s += col[k];
            for (int y = 0; y < H; ++y) {
                colO[y] = s / (std::min(y+r+1, H) - std::max(0, y-r));
                if (y+r+1 < H) s += col[y+r+1];
                if (y-r   >= 0) s -= col[y-r];
            }
            for (int y = 0; y < H; ++y) img.scanLine(y)[x] = static_cast<uchar>(colO[y]);
        }
    }
}

static void applyToneAdjust(QImage& img, double brightness, double contrast,
                            double gamma, double saturation)
{
    if (img.isNull()) return;

    const bool identityTone = (std::abs(brightness)     < 1e-6
                            && std::abs(contrast - 1.0)  < 1e-6
                            && std::abs(gamma - 1.0)     < 1e-6);
    const bool isRGB        = (img.format() == QImage::Format_RGB32);
    const bool identitySat  = (!isRGB || std::abs(saturation - 1.0) < 1e-6);
    if (identityTone && identitySat) return;

    uchar lut[256];
    const double invG = 1.0 / gamma;
    for (int i = 0; i < 256; ++i) {
        double n = i / 255.0;
        if (gamma != 1.0) n = std::pow(n, invG);
        n = (n - 0.5) * contrast + 0.5 + brightness;
        n = std::max(0.0, std::min(1.0, n));
        lut[i] = static_cast<uchar>(n * 255.0 + 0.5);
    }

    const int W = img.width(), H = img.height();
    if (isRGB) {
        const auto clamp8 = [](double v) -> int {
            return static_cast<int>(std::max(0.0, std::min(255.0, v)) + 0.5);
        };
        for (int y = 0; y < H; ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
            for (int x = 0; x < W; ++x) {
                int r = lut[qRed(row[x])];
                int g = lut[qGreen(row[x])];
                int b = lut[qBlue(row[x])];
                if (!identitySat) {
                    const double lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                    r = clamp8(lum + (r - lum) * saturation);
                    g = clamp8(lum + (g - lum) * saturation);
                    b = clamp8(lum + (b - lum) * saturation);
                }
                row[x] = qRgb(r, g, b);
            }
        }
    } else {
        for (int y = 0; y < H; ++y) {
            uchar* row = img.scanLine(y);
            for (int x = 0; x < W; ++x) row[x] = lut[row[x]];
        }
    }
}

QImage FitsImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int qmark = id.indexOf('?');
    const QString path = QUrl::fromPercentEncoding(
        (qmark >= 0 ? id.left(qmark) : id).toUtf8());
    const QImage image = PictureMaker::make(path, PictureMaker::Look::from(qmark >= 0 ? id.mid(qmark + 1) : QString()));
    if (size) *size = image.size();
    return (requestedSize.isValid() && !image.isNull() && requestedSize != image.size())
           ? image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
           : image;
}

namespace {

struct RawPhoto
{
    int     bitpix = 0, W = 0, H = 0, bpp = 0;
    qint64  planes = 1, ppPlane = 0;
    double  bzero = 0.0, bscale = 1.0;
    QString bayerPat;
    QByteArray raw;

    bool open(const QString &path);
    float px(qint64 idx) const;
};

bool RawPhoto::open(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    int    naxis = 0, naxis1 = 0, naxis2 = 0, naxis3 = 1;
    bool   endFound = false;

    while (!endFound && !file.atEnd()) {
        const QByteArray block = file.read(2880);
        const int cards = block.size() / 80;
        for (int ci = 0; ci < cards; ++ci) {
            const char *c = block.constData() + ci * 80;
            if (std::strncmp(c, "END     ", 8) == 0) { endFound = true; break; }
            if (c[8] != '=') continue;

            const QByteArray key = QByteArray(c, 8).trimmed();
            int slashAt = 80;
            for (int j = 10; j < 80; ++j)
                if (c[j] == '/' && (j < 11 || c[j-1] != '\'')) { slashAt = j; break; }

            const QString valStr = QString::fromLatin1(c + 10, slashAt - 10).trimmed();
            const double  dval   = valStr.toDouble();
            const int     ival   = FitsPixelReader::whole(dval);

            if      (key == "BITPIX") bitpix = ival;
            else if (key == "NAXIS")  naxis  = ival;
            else if (key == "NAXIS1") naxis1 = ival;
            else if (key == "NAXIS2") naxis2 = ival;
            else if (key == "NAXIS3") naxis3 = ival;
            else if (key == "BZERO")  bzero  = dval;
            else if (key == "BSCALE") bscale = dval;
            else if (key == "BAYERPAT") {
                QString s = valStr;
                if (s.startsWith('\'')) s = s.mid(1);
                if (s.endsWith('\''))   s = s.left(s.size() - 1);
                s = s.trimmed().toUpper();
                if (s == "RGGB" || s == "GRBG" || s == "GBRG" || s == "BGGR")
                    bayerPat = s;
            }
        }
    }

    if (!endFound || naxis < 2 || naxis1 <= 0 || naxis2 <= 0)
        return false;

    bpp     = FitsPixelReader::bytesIn(bitpix);
    planes  = (naxis >= 3) ? naxis3 : 1;
    ppPlane = (qint64)naxis1 * naxis2;
    W = naxis1;
    H = naxis2;
    const qint64 dataBytes = FitsPixelReader::dataSize(naxis1, naxis2, planes, bpp);
    if (dataBytes <= 0 || dataBytes > file.size() - file.pos()) return false;

    if (dataBytes > 512LL * 1024 * 1024 && FitsPixelReader::tooBig(path))
        return false;

    raw = file.read(dataBytes);
    return (qint64)raw.size() >= dataBytes;
}

inline float RawPhoto::px(qint64 idx) const
{
    const uchar *p = reinterpret_cast<const uchar *>(raw.constData()) + idx * bpp;
    double v = 0.0;
    switch (bitpix) {
    case 8:
        v = p[0];
        break;
    case 16: {
        const quint16 u = (quint16(p[0]) << 8) | p[1];
        v = static_cast<qint16>(u);
        break;
    }
    case 32: {
        const quint32 u = (quint32(p[0])<<24)|(quint32(p[1])<<16)|(quint32(p[2])<<8)|p[3];
        v = static_cast<qint32>(u);
        break;
    }
    case -32: {
        quint32 u = (quint32(p[0])<<24)|(quint32(p[1])<<16)|(quint32(p[2])<<8)|p[3];
        float f; std::memcpy(&f, &u, 4);
        v = f;
        break;
    }
    case -64: {
        quint64 u = 0;
        for (int b = 0; b < 8; ++b) u = (u << 8) | p[b];
        double f; std::memcpy(&f, &u, 8);
        v = f;
        break;
    }
    }
    const float shown = static_cast<float>(bzero + bscale * v);
    return std::isfinite(shown) ? shown : 0.0f;
}

struct EvenPhoto
{
    int     W = 0, H = 0;
    qint64  planes = 1, ppPlane = 0;
    QString bayerPat;
    const SkyGlow::View &picture;

    explicit EvenPhoto(const SkyGlow::View &from) : W(from.width), H(from.height), planes(from.channels), ppPlane(qint64(from.width) * from.height), picture(from) {}
    float px(qint64 idx) const { return (*picture.plane[idx / ppPlane])[size_t(idx % ppPlane)]; }
};

constexpr int kBayer[4][4] = {
    {0, 1, 1, 2},
    {1, 0, 2, 1},
    {1, 2, 0, 1},
    {2, 1, 1, 0},
};

template <typename Photo>
int patternOf(const Photo &photo)
{
    if (photo.bayerPat.isEmpty() || photo.planes != 1 || photo.W < 2 || photo.H < 2) return -1;
    return photo.bayerPat == "RGGB" ? 0 : photo.bayerPat == "GRBG" ? 1 : photo.bayerPat == "GBRG" ? 2 : 3;
}

struct Samples
{
    std::vector<float> values[3], steps[3];
    int channels = 1;
};

template <typename Photo>
EmptyBorder borderOf(const Photo &photo)
{
    if (patternOf(photo) >= 0) return {};
    return EmptyBorder::find(photo.W, photo.H, photo.planes >= 3 ? 3 : 1, [&photo](int c, qint64 at) { return photo.px(photo.ppPlane * c + at); });
}

template <typename Photo>
bool inBorder(const Photo &photo, const EmptyBorder &border, qint64 at)
{
    return !border.isEmpty() && border.covers([&photo](int c, qint64 p) { return photo.px(photo.ppPlane * c + p); }, int(at % photo.W), int(at / photo.W));
}

template <typename Photo>
Samples sample(const Photo &photo, bool withSteps, const EmptyBorder &border)
{
    Samples s;
    const int pattern = patternOf(photo);
    s.channels = pattern >= 0 || photo.planes >= 3 ? 3 : 1;
    const auto step = [&](int c, qint64 at, float v) {
        if (!withSteps || at % photo.W + 4 >= photo.W || v == 0.0f) return;
        if (const float next = photo.px(at + 4); next != 0.0f) s.steps[c].push_back(std::abs(v - next));
    };

    if (pattern >= 0) {
        const int nBlocksX = photo.W / 2, nBlocksY = photo.H / 2;
        const int blockStride = std::max(1, (int)std::sqrt((double)nBlocksX * nBlocksY / 25000.0));
        for (int bby = 0; bby < nBlocksY; bby += blockStride)
            for (int bbx = 0; bbx < nBlocksX; bbx += blockStride)
                for (int part = 0; part < 4; ++part) {
                    const int c = kBayer[pattern][part];
                    const qint64 at = (qint64)(bby * 2 + part / 2) * photo.W + bbx * 2 + part % 2;
                    const float v = photo.px(at);
                    s.values[c].push_back(v);
                    step(c, at, v);
                }
    } else {
        const int count = (int)std::min<qint64>(photo.ppPlane, 100000);
        const float stride = (float)photo.ppPlane / count;
        for (int c = 0; c < s.channels; ++c) {
            const qint64 off = photo.ppPlane * c;
            s.values[c].reserve(count);
            for (int i = 0; i < count; ++i) {
                const qint64 at = (qint64)(i * stride);
                const float v = photo.px(off + at);
                if (v == 0.0f || inBorder(photo, border, at)) continue;
                s.values[c].push_back(v);
                if (withSteps && at % photo.W + 4 < photo.W)
                    if (const float next = photo.px(off + at + 4); next != 0.0f && !inBorder(photo, border, at + 4)) s.steps[c].push_back(std::abs(v - next));
            }
            if (s.values[c].empty()) s.values[c].assign(count, 0.0f);
        }
    }
    return s;
}

Levels chosenLevels(Samples &s, const PictureMaker::Look &look)
{
    Levels levels;
    levels.knee = look.stretch;
    for (int c = 0; c < s.channels; ++c) {
        std::sort(s.values[c].begin(), s.values[c].end());
        const StretchParams p = computeParams(s.values[c], look.clip);
        levels.low[c] = p.vmin;
        levels.high[c] = p.vmax;
    }
    return levels;
}

Levels suitedLevels(Samples &s)
{
    constexpr double kBrightPart = 0.6;
    double middle[3] = {}, spread[3] = {}, grain[3] = {}, top[3] = {}, span[3] = {}, below = 0.0, bright = 0.0, rough = 0.0;
    for (int c = 0; c < s.channels; ++c) {
        std::vector<float> &values = s.values[c];
        values.erase(std::remove(values.begin(), values.end(), 0.0f), values.end());
        if (values.empty()) values.push_back(0.0f);
        std::sort(values.begin(), values.end());
        const PictureMaker::Level sky = PictureMaker::skyOf(values);
        if (std::vector<float> &steps = s.steps[c]; !steps.empty()) {
            std::nth_element(steps.begin(), steps.begin() + steps.size() / 2, steps.end());
            grain[c] = steps[steps.size() / 2] / (0.6745 * std::sqrt(2.0));
        }
        middle[c] = values.size() > 50 ? sky.middle : values[values.size() / 2];
        spread[c] = values.size() > 50 ? sky.spread : 0.0;
        top[c] = std::max(values[size_t((values.size() - 1) * 0.9995)] - middle[c], 1e-6 * std::max(1.0, std::abs(middle[c])));
        rough += grain[c] / top[c] / s.channels;
    }
    const double noisy = std::clamp((rough - 0.02) / 0.02, 0.0, 1.0);
    const double wantedSky = 0.15 + 0.07 * noisy, depth = 1.5 - 0.3 * noisy, reach = 30.0 - 15.0 * noisy;
    for (int c = 0; c < s.channels; ++c) {
        const std::vector<float> &values = s.values[c];
        span[c] = std::max(top[c], reach * grain[c]);
        below += depth * spread[c] / span[c] / s.channels;
        bright += (values[size_t((values.size() - 1) * 0.95)] - middle[c]) / span[c] / s.channels;
    }
    below = std::clamp(below, 0.0005, 1.0);

    Levels levels;
    levels.noisy = noisy;
    for (int c = 0; c < s.channels; ++c) {
        levels.low[c] = middle[c] - below * span[c];
        levels.high[c] = middle[c] + span[c];
    }
    levels.knee = std::max({ 0.0005, PictureMaker::kneeFor(below / (1.0 + below), wantedSky),
                             PictureMaker::kneeFor(std::clamp((bright + below) / (1.0 + below), 0.0, 1.0), kBrightPart) });
    return levels;
}

template <typename Photo>
Levels measure(const Photo &photo, const PictureMaker::Look &look, const EmptyBorder &border)
{
    Samples s = sample(photo, look.automatic, border);
    Levels levels = look.automatic ? suitedLevels(s) : chosenLevels(s, look);
    for (int c = 0; c < 3; ++c) {
        if (!std::isfinite(levels.low[c]) || !std::isfinite(levels.high[c])) {
            levels.low[c] = 0.0;
            levels.high[c] = 1.0;
        } else if (levels.high[c] <= levels.low[c]) {
            levels.high[c] = levels.low[c] + 1e-6 * std::max(1.0, std::abs(levels.low[c]));
        }
    }
    return levels;
}

template <typename Photo, typename Curve>
QImage paint(const Photo &photo, bool topFirst, const Levels &levels, const Curve &curve)
{
    const int W = photo.W, H = photo.H;
    const auto px = [&photo](qint64 at) { return photo.px(at); };
    const auto shade = [&](int c, float v) {
        return static_cast<int>(curve(std::min(1.0, std::max(0.0, (v - levels.low[c]) / (levels.high[c] - levels.low[c])))) * 255.0 + 0.5);
    };
    QImage image;

    if (const int pattern = patternOf(photo); pattern >= 0) {
        const auto bayerColor = [&](int x, int y) -> int {
            return kBayer[pattern][((y & 1) << 1) | (x & 1)];
        };
        const auto reflectCoord = [](int v, int max) -> int {
            if (v < 0)    return -v;
            if (v >= max) return 2 * max - 2 - v;
            return v;
        };
        const auto rp = [&](int x, int y) -> float {
            return px((qint64)reflectCoord(y, H) * W + reflectCoord(x, W));
        };

        image = QImage(W, H, QImage::Format_RGB32);
        if (image.isNull()) return image;
        for (int y = 0; y < H; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(topFirst ? y : H - 1 - y));
            for (int x = 0; x < W; ++x) {
                const float p = px((qint64)y * W + x);
                const int   c = bayerColor(x, y);
                float r, g, b;

                if (c == 0) {
                    r = p;
                    g = (rp(x-1,y) + rp(x+1,y) + rp(x,y-1) + rp(x,y+1)) * 0.25f;
                    b = (rp(x-1,y-1) + rp(x+1,y-1) + rp(x-1,y+1) + rp(x+1,y+1)) * 0.25f;
                } else if (c == 2) {
                    b = p;
                    g = (rp(x-1,y) + rp(x+1,y) + rp(x,y-1) + rp(x,y+1)) * 0.25f;
                    r = (rp(x-1,y-1) + rp(x+1,y-1) + rp(x-1,y+1) + rp(x+1,y+1)) * 0.25f;
                } else {
                    g = p;
                    const int hc = bayerColor(x + 1, y);
                    const float hv = (rp(x-1,y) + rp(x+1,y)) * 0.5f;
                    const float vv = (rp(x,y-1) + rp(x,y+1)) * 0.5f;
                    if (hc == 0) { r = hv; b = vv; }
                    else         { b = hv; r = vv; }
                }

                line[x] = qRgb(shade(0, r), shade(1, g), shade(2, b));
            }
        }
    } else if (photo.planes >= 3) {
        image = QImage(W, H, QImage::Format_RGB32);
        if (image.isNull()) return image;
        for (int y = 0; y < H; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(topFirst ? y : H - 1 - y));
            for (int x = 0; x < W; ++x) {
                const qint64 at = (qint64)y * W + x;
                line[x] = qRgb(shade(0, px(at)), shade(1, px(photo.ppPlane + at)), shade(2, px(photo.ppPlane * 2 + at)));
            }
        }
    } else {
        image = QImage(W, H, QImage::Format_Grayscale8);
        if (image.isNull()) return image;
        for (int y = 0; y < H; ++y) {
            uchar *line = image.scanLine(topFirst ? y : H - 1 - y);
            for (int x = 0; x < W; ++x) line[x] = uchar(shade(0, px((qint64)y * W + x)));
        }
    }
    return image;
}

QMutex s_measuring;
QHash<QString, double> s_knees;

template <typename Photo>
QImage show(const Photo &photo, bool topFirst, const QString &path, const PictureMaker::Look &look)
{
    const EmptyBorder border = borderOf(photo);
    const Levels levels = measure(photo, look, border);
    QImage image;
    if (look.automatic) {
        std::vector<float> table(65536);
        for (size_t k = 0; k < table.size(); ++k) table[k] = float(asinhStretch(double(k) / 65535.0, levels.knee));
        image = paint(photo, topFirst, levels, [&table](double x) { return double(table[size_t(x * 65535.0 + 0.5)]); });
        const QMutexLocker lock(&s_measuring);
        if (s_knees.size() > 200) s_knees.clear();
        s_knees[path] = levels.knee;
    } else {
        image = paint(photo, topFirst, levels, [a = look.stretch](double x) { return asinhStretch(x, a); });
    }

    if (!border.isEmpty() && !image.isNull()) {
        const int bytes = image.depth() / 8;
        uchar *const bits = image.bits();
        const qsizetype stride = image.bytesPerLine();
        EmptyBorder::eachRow(photo.H, [&](int y) {
            uchar *const line = bits + (topFirst ? y : photo.H - 1 - y) * stride;
            for (int x = 0; x < photo.W; ++x)
                if (inBorder(photo, border, qint64(y) * photo.W + x)) {
                    if (bytes == 4) reinterpret_cast<QRgb *>(line)[x] = qRgb(0, 0, 0); else line[x] = 0;
                }
        });
    }

    applyBoxBlur(image, look.denoise);
    applyToneAdjust(image, look.brightness, look.contrast, look.gamma, look.saturation);
    return image;
}

}

QImage FitsImageProvider::plain(const QString &path, const PictureMaker::Look &look)
{
    if (path.endsWith(".jpg",  Qt::CaseInsensitive) ||
        path.endsWith(".jpeg", Qt::CaseInsensitive)) {
        return QImage(path);
    }

    RawPhoto photo;
    if (!photo.open(path)) return {};
    return show(photo, SkyPlacement::topRowFirst(FitsParser::parseHeader(path)), path, look);
}

QImage FitsImageProvider::plain(const SkyGlow::View &picture, bool topFirst, const QString &path, const PictureMaker::Look &look)
{
    return show(EvenPhoto(picture), topFirst, path, look);
}

Levels FitsImageProvider::levels(const SkyGlow::View &picture, const PictureMaker::Look &look)
{
    const EvenPhoto photo(picture);
    return measure(photo, look, borderOf(photo));
}

std::optional<Levels> FitsImageProvider::levels(const QString &path, const PictureMaker::Look &look)
{
    RawPhoto photo;
    if (!photo.open(path)) return std::nullopt;
    return measure(photo, look, borderOf(photo));
}

double FitsImageProvider::suitedStretch(const QString &path)
{
    const QMutexLocker lock(&s_measuring);
    return s_knees.value(path, 0.0);
}
