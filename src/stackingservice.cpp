#include "stackingservice.h"
#include "phototime.h"
#include "pathrules.h"
#include "fitspixelreader.h"
#include "starfinder.h"
#include "fitsparser.h"
#include "fitsscanner.h"
#include "skyplacement.h"
#include "skymosaic.h"
#include "starmatch.h"
#include "workers.h"

#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QHash>
#include <QSet>
#include <QList>
#include <QDateTime>
#include <QTimeZone>
#include <QRegularExpression>
#include <QThread>
#include <QThreadPool>
#include <QtConcurrentMap>
#include <QtConcurrentRun>
#include <QtEndian>
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <functional>
#include <new>
#include <numeric>
#include <limits>
#include <vector>
#ifdef Q_OS_WIN
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {

struct Stopped {};
using Check = std::function<void()>;

constexpr float kMissing = std::numeric_limits<float>::quiet_NaN();

float medianOf(std::vector<float> &values)
{
    const size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + middle, values.end());
    return values[middle];
}

void fillGaps(std::vector<float> &levels)
{
    std::vector<float> known;
    for (const float level : levels) if (std::isfinite(level)) known.push_back(level);
    const float usual = known.empty() ? 0.0f : medianOf(known);
    for (float &level : levels) if (!std::isfinite(level)) level = usual;
}

template <typename T>
std::vector<T> filled(size_t count, T value, const Check &check)
{
    constexpr size_t kPart = 4 * 1024 * 1024;
    std::vector<T> values;
    values.reserve(count);
    while (values.size() < count) {
        check();
        values.resize(std::min(count, values.size() + kPart), value);
    }
    return values;
}

template <typename Work>
void inParts(size_t from, size_t until, const QAtomicInt &stop, const Work &work)
{
    constexpr size_t kPart = 256 * 1024;
    QList<size_t> starts;
    for (size_t at = from; at < until; at += kPart) starts << at;
    QtConcurrent::blockingMap(&Workers::parts(), starts, [&](const size_t &at) {
        if (!stop.loadAcquire()) work(at, std::min(until, at + kPart));
    });
    if (stop.loadAcquire()) throw Stopped();
}

class Outliers
{
public:
    Outliers(size_t places, int photos, int wantedDepth, const Check &check)
        : m_depth(std::clamp(std::min(wantedDepth, allowed(photos)), 1, 3)),
          m_first(filled(places, 0.0, check)), m_second(filled(places, 0.0, check)),
          m_high(filled(places * size_t(m_depth), -std::numeric_limits<float>::infinity(), check)),
          m_low(filled(places * size_t(m_depth), std::numeric_limits<float>::infinity(), check)) {}

    void add(size_t at, float value, int seen)
    {
        const double step = value - m_first[at];
        m_first[at] += step / seen;
        m_second[at] += step * (value - m_first[at]);
        float *const high = m_high.data() + at * size_t(m_depth), *const low = m_low.data() + at * size_t(m_depth);
        float up = value, down = value;
        for (int k = 0; k < m_depth; ++k) {
            if (up > high[k]) std::swap(up, high[k]);
            if (down < low[k]) std::swap(down, low[k]);
        }
    }

    template <typename Seen>
    void settle(size_t from, size_t until, const QAtomicInt &stop, const Seen &seen)
    {
        std::vector<float> sample;
        const size_t stride = std::max<size_t>(1, (until - from) / 60000) | 1;
        for (size_t at = from; at < until; at += stride)
            if (const int n = seen(at); n > 2) sample.push_back((float)std::sqrt(std::max(0.0, m_second[at] / (n - 1))));
        const double least = sample.empty() ? 0.0 : 0.3 * medianOf(sample);
        inParts(from, until, stop, [&](size_t first, size_t end) {
            for (size_t at = first; at < end; ++at) judge(at, seen(at), least);
        });
    }

    void forgetExtremes()
    {
        std::vector<float>().swap(m_high);
        std::vector<float>().swap(m_low);
    }

    bool keeps(size_t at, double value, double slack = 0.0) const
    {
        const float rounded = float(value);
        return rounded >= m_first[at] - slack && rounded <= m_second[at] + slack;
    }

private:
    static int allowed(int photos) { return photos < 3 ? 0 : photos < 7 ? 1 : photos < 10 ? 2 : 3; }

    static double limit(int freedom)
    {
        static constexpr double kFew[] = { 235.784, 19.206, 9.219, 6.620, 5.507, 4.904, 4.530, 4.277, 4.094 };
        return freedom < 10 ? kFew[freedom - 1] : 3.0 + 7.5 / freedom + 20.0 / (double(freedom) * freedom);
    }

    void judge(size_t at, int photos, double least)
    {
        double mean = m_first[at], second = m_second[at];
        if (photos < 3) {
            m_first[at] = -std::numeric_limits<double>::infinity();
            m_second[at] = std::numeric_limits<double>::infinity();
            return;
        }
        const auto reach = [&](int left) {
            const double floor = std::max(least, 1e-6 * std::abs(mean));
            return limit(left - 1) * std::sqrt(1.0 + 1.0 / left) * std::max(floor, std::sqrt(std::max(0.0, second / (left - 1))));
        };
        double around = reach(photos), low = mean - around, high = mean + around;
        const float *const highest = m_high.data() + at * size_t(m_depth), *const lowest = m_low.data() + at * size_t(m_depth);
        const int tries = std::min(m_depth, allowed(photos));
        for (int k = 0, up = 0, down = 0, left = photos; k < tries; ++k) {
            const bool above = highest[up] - mean > mean - lowest[down];
            const double value = above ? highest[up++] : lowest[down++];
            const double before = mean;
            mean = (left * mean - value) / (left - 1);
            second = std::max(0.0, second - (value - before) * (value - mean));
            --left;
            around = reach(left);
            if (std::abs(value - mean) > around) { low = mean - around; high = mean + around; }
        }
        m_first[at] = low;
        m_second[at] = high;
    }

    int m_depth;
    std::vector<double> m_first, m_second;
    std::vector<float> m_high, m_low;
};

double exposureOf(const QString &path)
{
    return FitsScanner::anyField(FitsParser::parseHeader(path), { "EXPTIME", "EXPOSURE", "EXPOSURE_TIME" }, "0").toDouble();
}

bool sameExposure(double wanted, double got)
{
    return std::abs(wanted - got) <= std::max(0.5, 0.05 * wanted);
}

QStringList darksForFlats(const QStringList &flats, const QStringList &darks, const Check &check)
{
    struct Kind { double seconds; QString camera, binning, gain; bool met = false; };
    const auto kindOf = [](const QString &path) {
        const QHash<QString, QVariant> h = FitsParser::parseHeader(path);
        return Kind { FitsScanner::anyField(h, { "EXPTIME", "EXPOSURE", "EXPOSURE_TIME" }, "0").toDouble(),
                      FitsScanner::anyField(h, { "INSTRUME", "CAMERA", "CAM" }, "").trimmed(),
                      FitsScanner::anyField(h, { "XBINNING", "BINNING", "CCDXBIN" }, "").trimmed(),
                      FitsScanner::anyField(h, { "GAIN" }, "").trimmed() };
    };
    const auto agree = [](const QString &a, const QString &b) { return a.isEmpty() || b.isEmpty() || a.compare(b, Qt::CaseInsensitive) == 0; };
    if (flats.isEmpty() || darks.isEmpty()) return {};
    std::vector<Kind> wanted;
    for (const QString &path : flats) {
        check();
        const Kind flat = kindOf(path);
        if (flat.seconds <= 0.0) return {};
        if (std::none_of(wanted.begin(), wanted.end(), [&](const Kind &k) {
                return sameExposure(k.seconds, flat.seconds) && k.camera == flat.camera && k.binning == flat.binning && k.gain == flat.gain; }))
            wanted.push_back(flat);
    }
    QStringList found;
    for (const QString &path : darks) {
        check();
        const Kind dark = kindOf(path);
        if (dark.seconds <= 0.0 || found.contains(path)) continue;
        bool fits = false;
        for (Kind &k : wanted)
            if (sameExposure(k.seconds, dark.seconds) && agree(k.camera, dark.camera) && agree(k.binning, dark.binning) && agree(k.gain, dark.gain)) fits = k.met = true;
        if (fits) found << path;
    }
    return std::all_of(wanted.begin(), wanted.end(), [](const Kind &k) { return k.met; }) ? found : QStringList();
}

QString addLine(const QString &text, const QString &line)
{
    return text.isEmpty() ? line : text + QLatin1Char('\n') + line;
}

void flattenSky(FitsPixelData &data)
{
    constexpr int kCell = 24;
    const int across = std::max(1, data.width / kCell), down = std::max(1, data.height / kCell);
    std::vector<float> levels((size_t)across * down), samples;
    for (int gy = 0; gy < down; ++gy)
        for (int gx = 0; gx < across; ++gx) {
            samples.clear();
            for (int y = gy * kCell; y < std::min(data.height, (gy + 1) * kCell); ++y)
                for (int x = gx * kCell; x < std::min(data.width, (gx + 1) * kCell); ++x)
                    if (const float value = data.pixels[(size_t)y * data.width + x]; std::isfinite(value)) samples.push_back(value);
            levels[(size_t)gy * across + gx] = samples.empty() ? kMissing : medianOf(samples);
        }
    fillGaps(levels);
    for (int y = 0; y < data.height; ++y) {
        const double v = std::clamp((y + 0.5) / kCell - 0.5, 0.0, down - 1.0);
        const int y0 = (int)v, y1 = std::min(y0 + 1, down - 1);
        for (int x = 0; x < data.width; ++x) {
            const double u = std::clamp((x + 0.5) / kCell - 0.5, 0.0, across - 1.0);
            const int x0 = (int)u, x1 = std::min(x0 + 1, across - 1);
            const double top = levels[(size_t)y0 * across + x0] * (1 - (u - x0)) + levels[(size_t)y0 * across + x1] * (u - x0);
            const double low = levels[(size_t)y1 * across + x0] * (1 - (u - x0)) + levels[(size_t)y1 * across + x1] * (u - x0);
            data.pixels[(size_t)y * data.width + x] -= (float)(top * (1 - (v - y0)) + low * (v - y0));
        }
    }
}

struct Merit {
    bool ok = false;
    double flux = 0.0, noise = 0.0, width = 0.0;
};

Merit judge(const FitsPixelData &luma)
{
    const std::vector<StarPoint> stars = StarFinder::detectStars(luma, 20);
    const FrameQuality quality = StarFinder::analyze(luma);
    Merit m;
    if (stars.size() < 6 || !quality.valid || quality.backgroundNoise <= 0.0 || quality.medianFwhm <= 0.0) return m;
    m.ok = true;
    m.flux = stars[stars.size() / 2].flux;
    m.noise = quality.backgroundNoise;
    m.width = quality.medianFwhm;
    return m;
}

std::vector<float> channelLevels(const std::vector<const std::vector<float> *> &planes)
{
    std::vector<float> levels, samples;
    for (const std::vector<float> *plane : planes) {
        samples.clear();
        const size_t step = std::max<size_t>(1, plane->size() / 60000) | 1;
        for (size_t p = 0; p < plane->size(); p += step)
            if (std::isfinite((*plane)[p])) samples.push_back((*plane)[p]);
        levels.push_back(samples.empty() ? 0.0f : medianOf(samples));
    }
    return levels;
}

std::vector<double> scoreAgainstNeighbours(const std::vector<Merit> &merits, const std::vector<SkyMosaic::View> &views, int width, int height)
{
    const int count = int(views.size());
    std::vector<double> x((size_t)count), y((size_t)count), score((size_t)count, -1.0);
    std::vector<int> usable;
    for (int i = 0; i < count; ++i) {
        SkyMosaic::View back;
        if (!views[(size_t)i].ok || !merits[(size_t)i].ok || !views[(size_t)i].inverse(back)) continue;
        back.at(width / 2.0, height / 2.0, x[(size_t)i], y[(size_t)i]);
        usable.push_back(i);
    }
    const double near = 0.3 * std::min(width, height);
    const int step = std::max(1, int(usable.size()) / 2000);
    QtConcurrent::blockingMap(&Workers::parts(), usable, [&](const int &i) {
        std::vector<float> flux, noise, wide;
        for (size_t k = 0; k < usable.size(); k += (size_t)step) {
            const size_t j = (size_t)usable[k];
            if (std::hypot(x[j] - x[(size_t)i], y[j] - y[(size_t)i]) > near) continue;
            flux.push_back((float)merits[j].flux);
            noise.push_back((float)merits[j].noise);
            wide.push_back((float)merits[j].width);
        }
        if (flux.size() < 3) return;
        const Merit &m = merits[(size_t)i];
        const double ratio = (m.flux / medianOf(flux)) * (medianOf(noise) / m.noise) * (medianOf(wide) / m.width);
        score[(size_t)i] = ratio * ratio;
    });
    return score;
}

QDateTime takenAt(const QString &path)
{
    QString text = FitsScanner::anyField(FitsParser::parseHeader(path), { "DATE-OBS", "DATEOBS" }, "").trimmed();
    if (const qsizetype dot = text.indexOf(QLatin1Char('.')); dot > 0) text.truncate(dot + 4);
    return PhotoTime::fromUtcText(text, Qt::ISODateWithMs);
}

QDateTime exactTime(const QHash<QString, QVariant> &header)
{
    QString text = FitsScanner::anyField(header, { "DATE-OBS", "DATEOBS", "DATE_OBS" }, "").trimmed();
    if (!text.contains(QLatin1Char(':'))) {
        const QString clock = FitsScanner::anyField(header, { "TIME-OBS", "TIMEOBS", "TIME_OBS" }, "").trimmed();
        if (text.size() != 10 || !clock.contains(QLatin1Char(':'))) return {};
        text += QLatin1Char('T') + clock;
    }
    if (const qsizetype dot = text.indexOf(QLatin1Char('.')); dot > 0) text.truncate(dot + 4);
    return PhotoTime::fromUtcText(text, Qt::ISODateWithMs);
}

struct Moments { std::vector<QDateTime> when; int fromNames = 0, unknown = 0; };

Moments momentsOf(const QStringList &paths, const Check &check)
{
    constexpr qint64 kSteady = 30 * 1000, kZoneStep = 15 * 60 * 1000, kZoneMost = 14 * 3600 * 1000, kDelay = 2 * 60 * 1000;
    Moments result;
    std::vector<QDateTime> named;
    qint64 least = std::numeric_limits<qint64>::max(), most = std::numeric_limits<qint64>::min();
    bool anyExact = false;
    for (const QString &path : paths) {
        check();
        result.when.push_back(exactTime(FitsParser::parseHeader(path)));
        named.push_back(PhotoTime::inName(path));
        const QDateTime &exact = result.when.back(), &name = named.back();
        anyExact = anyExact || exact.isValid();
        if (!exact.isValid() || !name.isValid()) continue;
        least = std::min(least, name.msecsTo(exact));
        most = std::max(most, name.msecsTo(exact));
    }
    const auto likeZone = [&](qint64 apart) {
        const qint64 rest = std::abs(apart) % kZoneStep;
        return std::abs(apart) <= kZoneMost + kDelay && std::min(rest, kZoneStep - rest) <= kDelay;
    };
    const bool steady = !anyExact || (least <= most && most - least <= kSteady && likeZone(least + (most - least) / 2));
    for (size_t i = 0; i < named.size(); ++i) {
        if (result.when[i].isValid()) continue;
        if (steady && named[i].isValid()) {
            result.when[i] = anyExact ? named[i].addMSecs(least + (most - least) / 2) : named[i];
            ++result.fromNames;
        } else {
            ++result.unknown;
        }
    }
    return result;
}

void settleOnHead(const FitsPixelData &d, double &x, double &y)
{
    const int reach = std::max(6, std::max(d.width, d.height) / 60);
    double cx = x, cy = y;
    for (int round = 0; round < 6; ++round) {
        const int x0 = std::max(0, (int)cx - reach), x1 = std::min(d.width - 1, (int)cx + reach);
        const int y0 = std::max(0, (int)cy - reach), y1 = std::min(d.height - 1, (int)cy + reach);
        if (x1 - x0 < 4 || y1 - y0 < 4) return;
        std::vector<float> values;
        for (int py = y0; py <= y1; ++py)
            for (int px = x0; px <= x1; ++px)
                if (const float value = d.pixels[(size_t)py * d.width + px]; std::isfinite(value)) values.push_back(value);
        if (values.size() < 9) return;
        std::sort(values.begin(), values.end());
        const double floor = values[values.size() / 2], roof = values[size_t(values.size() * 0.97)];
        if (roof <= floor) return;
        double sum = 0, sx = 0, sy = 0;
        for (int py = y0; py <= y1; ++py)
            for (int px = x0; px <= x1; ++px) {
                if (std::hypot(px - cx, py - cy) > reach) continue;
                const double raw = d.pixels[(size_t)py * d.width + px];
                if (!std::isfinite(raw)) continue;
                const double v = std::clamp(raw, floor, roof) - floor;
                sum += v; sx += v * px; sy += v * py;
            }
        if (sum <= 0) return;
        cx = sx / sum; cy = sy / sum;
    }
    if (std::hypot(cx - x, cy - y) > reach) return;
    x = cx; y = cy;
}

QByteArray fitsCard(const QString &text)
{
    QByteArray b = text.toLatin1();
    b.truncate(80);
    while (b.size() < 80) b.append(' ');
    return b;
}

QByteArray fitsKeyword(const QString &key, const QString &valueField)
{
    return fitsCard(QString("%1= %2").arg(key, -8).arg(valueField, 20));
}

QString plainLetters(const QString &text)
{
    static const QHash<QChar, QString> greek {
        { u'\u03b1', "alpha" }, { u'\u03b2', "beta" }, { u'\u03b3', "gamma" }, { u'\u03b4', "delta" }, { u'\u03b5', "epsilon" },
        { u'\u03b6', "zeta" }, { u'\u03b7', "eta" }, { u'\u03b8', "theta" }, { u'\u03b9', "iota" }, { u'\u03ba', "kappa" },
        { u'\u03bb', "lambda" }, { u'\u03bc', "mu" }, { u'\u03bd', "nu" }, { u'\u03be', "xi" }, { u'\u03bf', "omicron" },
        { u'\u03c0', "pi" }, { u'\u03c1', "rho" }, { u'\u03c3', "sigma" }, { u'\u03c2', "sigma" }, { u'\u03c4', "tau" },
        { u'\u03c5', "upsilon" }, { u'\u03c6', "phi" }, { u'\u03c7', "chi" }, { u'\u03c8', "psi" }, { u'\u03c9', "omega" } };
    QString plain;
    for (const QChar c : text.simplified().normalized(QString::NormalizationForm_KD)) {
        if (c.unicode() >= 32 && c.unicode() < 127) { plain += c; continue; }
        if (c.isMark()) continue;
        const QString name = greek.value(c.toLower());
        if (name.isEmpty()) plain += QLatin1Char('?');
        else plain += c.isUpper() ? name.at(0).toUpper() + name.mid(1) : name;
    }
    return plain;
}

QByteArray fitsString(const QString &key, const QString &value)
{
    QString v;
    for (const QChar c : plainLetters(value)) {
        const QString next = c == QLatin1Char('\'') ? QStringLiteral("\'\'") : QString(c);
        if (v.size() + next.size() > 68) break;
        v += next;
    }
    if (v.size() < 8) v = v.leftJustified(8, ' ');
    return fitsCard(QString("%1= '").arg(key, -8) + v + QLatin1Char('\''));
}

QByteArray fitsNumber(const QString &key, double value)
{
    return fitsKeyword(key, QString::number(value, 'g', 12).toUpper());
}

QByteArray describePhotos(const QStringList &used, const QString &reference, double pixelScale, bool ordinary, const Check &check)
{
    QByteArray cards;
    double total = 0.0;
    bool allTimed = !used.isEmpty();
    QDateTime earliest;
    for (const QString &path : used) {
        check();
        const double seconds = exposureOf(path);
        allTimed = allTimed && seconds > 0.0;
        total += seconds;
        const QDateTime when = takenAt(path);
        if (when.isValid() && (!earliest.isValid() || when < earliest)) earliest = when;
    }
    const QHash<QString, QVariant> header = FitsParser::parseHeader(reference);
    if (const double seconds = exposureOf(reference); seconds > 0.0) cards += fitsNumber("EXPTIME", seconds);
    if (allTimed) cards += fitsNumber("TOTALEXP", total);
    if (earliest.isValid()) cards += fitsString("DATE-OBS", earliest.toString("yyyy-MM-ddTHH:mm:ss.zzz"));
    const auto copy = [&](const char *key, const QStringList &names, double scale = 1.0) {
        const QString text = FitsScanner::anyField(header, names, "").trimmed();
        if (text.isEmpty()) return;
        bool number = false;
        const double value = text.toDouble(&number);
        cards += number && std::isfinite(value) ? fitsNumber(key, value * scale) : fitsString(key, text);
    };
    copy("FILTER", { "FILTER", "FILTER1" });
    copy("INSTRUME", { "INSTRUME", "CAMERA", "CAM" });
    copy("TELESCOP", { "TELESCOP", "TELESCOPE" });
    copy("GAIN", { "GAIN" });
    copy("FOCALLEN", { "FOCALLEN", "FOCAL_LENGTH" });
    copy("XPIXSZ", { "XPIXSZ" }, pixelScale);
    copy("YPIXSZ", { "YPIXSZ" }, pixelScale);
    if (ordinary) {
        copy("RA", { "RA" });
        copy("DEC", { "DEC" });
    }
    const bool topFirst = SkyPlacement::topRowFirst(header);
    if (SkyPlacement::topRowFirst({ { "CREATOR", "Meridian" }, { "INSTRUME", FitsScanner::anyField(header, { "INSTRUME", "CAMERA", "CAM" }, "") },
                                    { "TELESCOP", FitsScanner::anyField(header, { "TELESCOP", "TELESCOPE" }, "") } }) != topFirst)
        cards += fitsString("ROWORDER", topFirst ? "TOP-DOWN" : "BOTTOM-UP");
    return cards;
}

void reachDisk(QFileDevice &file)
{
#if defined(Q_OS_WIN)
    _commit(file.handle());
#elif defined(Q_OS_MACOS)
    fsync(file.handle());
#else
    fdatasync(file.handle());
#endif
}

bool writeFloatFits(const QString &path, int W, int H, int channels,
                    const std::vector<float> &pixels,
                    const QString &object, int stackCount, const QByteArray &photoCards,
                    const Check &check)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;

    QByteArray header;
    header += fitsKeyword("SIMPLE", "T");
    header += fitsKeyword("BITPIX", "-32");
    header += fitsKeyword("NAXIS", channels >= 3 ? "3" : "2");
    header += fitsKeyword("NAXIS1", QString::number(W));
    header += fitsKeyword("NAXIS2", QString::number(H));
    if (channels >= 3)
        header += fitsKeyword("NAXIS3", "3");
    header += fitsKeyword("BZERO", "0.0");
    header += fitsKeyword("BSCALE", "1.0");
    if (const QString name = plainLetters(object); std::any_of(name.begin(), name.end(), [](QChar c) { return c.isLetterOrNumber(); }))
        header += fitsString("OBJECT", object);
    header += fitsKeyword("STACKCNT", QString::number(stackCount));
    header += photoCards;
    header += fitsString("CREATOR", "Meridian");
    header += fitsString("DATE", QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd"));
    header += fitsCard("END");

    while (header.size() % 2880 != 0)
        header += fitsCard("");
    if (file.write(header) != header.size())
        return false;

    size_t part = 1024 * 1024;
    QByteArray block;
    QElapsedTimer clock;
    for (size_t at = 0; at < pixels.size();) {
        check();
        clock.start();
        const size_t count = std::min(part, pixels.size() - at);
        block.resize(qsizetype(count * sizeof(float)));
        qToBigEndian<float>(pixels.data() + at, qsizetype(count), block.data());
        if (file.write(block) != block.size() || !file.flush())
            return false;
        reachDisk(file);
        at += count;
        if (clock.elapsed() < 60) part = std::min<size_t>(part * 2, 16 * 1024 * 1024);
        else if (clock.elapsed() > 200) part = std::max<size_t>(part / 2, 64 * 1024);
    }

    const qint64 dataBytes = (qint64)pixels.size() * 4;
    qint64 pad = (2880 - (dataBytes % 2880)) % 2880;
    if (pad > 0) {
        QByteArray zeros(pad, '\0');
        if (file.write(zeros) != zeros.size())
            return false;
    }

    check();
    return file.commit();
}

} // namespace

QString StackingService::resultName(const QString &wanted)
{
    QString name = wanted.trimmed().normalized(QString::NormalizationForm_C);
    static const QRegularExpression odd(QStringLiteral("[^\\p{L}\\p{M}\\p{N}_-]+"), QRegularExpression::UseUnicodePropertiesOption);
    name.replace(odd, QStringLiteral("_"));
    while (name.toUtf8().size() > 120) name.chop(name.size() > 1 && name.back().isLowSurrogate() ? 2 : 1);
    return name;
}

StackingService::StackingService(QObject *parent)
    : QObject(parent)
{
    m_watcher = new QFutureWatcher<StackResult>(this);
    connect(m_watcher, &QFutureWatcher<StackResult>::finished,
            this, &StackingService::onFinished);
}

void StackingService::reportProgress(int done, int total, const QString &phase)
{
    if (!m_stacking || m_cancel.loadAcquire()) return;
    m_done  = done;
    m_total = total;
    m_phase = phase;
    emit progressChanged();
}

StackingService::~StackingService()
{
    m_cancel.storeRelease(1);
    stopSearch();
    for (QFutureWatcherBase *watcher : findChildren<QFutureWatcherBase *>()) {
        watcher->cancel();
        watcher->waitForFinished();
    }
}

bool StackingService::isColour(const QString &path)
{
    return !path.isEmpty()
        && !FitsParser::parseHeader(path).value(QStringLiteral("BAYERPAT")).toString().isEmpty();
}

void StackingService::cancel()
{
    if (!m_stacking || m_cancel.loadAcquire()) return;
    m_cancel.storeRelease(1);
    m_phase = tr("Stopping");
    emit progressChanged();
}

QStringList StackingService::selectCalibrationFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(nullptr,
        tr("Select a folder of calibration frames"));
    if (dir.isEmpty())
        return {};

    static const QStringList filters = { "*.fit", "*.fits", "*.FIT", "*.FITS" };
    const QFileInfoList fl = QDir(dir).entryInfoList(filters, QDir::Files);
    QStringList files;
    files.reserve(fl.size());
    for (const QFileInfo &fi : fl)
        files << fi.absoluteFilePath();
    files.sort(Qt::CaseInsensitive);
    return files;
}

QVariantMap StackingService::autoMatchCalibration(const QStringList &lightPaths, const QStringList &library)
{
    const QAtomicInt never { 0 };
    return matchCalibration(lightPaths, library, never);
}

void StackingService::searchCalibration(const QStringList &lightPaths, const QStringList &library)
{
    stopSearch();
    const auto stop = std::make_shared<QAtomicInt>(0);
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    m_stopSearch = stop;
    m_search = watcher;
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, stop] {
        watcher->deleteLater();
        if (m_search != watcher) return;
        m_search = nullptr;
        const bool stopped = stop->loadAcquire() != 0;
        emit searchingChanged();
        emit calibrationFound(stopped ? QVariantMap() : watcher->result(), stopped);
    });
    emit searchingChanged();
    watcher->setFuture(QtConcurrent::run(&Workers::jobs(), [lightPaths, library, stop] { return matchCalibration(lightPaths, library, *stop); }));
}

void StackingService::stopSearch()
{
    if (m_stopSearch) m_stopSearch->storeRelease(1);
}

QVariantMap StackingService::matchCalibration(const QStringList &lightPaths, const QStringList &library, const QAtomicInt &stop)
{
    QVariantMap result;
    QStringList darks, flats, bias;
    if (lightPaths.isEmpty())
        return result;

    // Reference light: exposure, temperature, and raw dimensions.
    const QHash<QString, QVariant> refHdr = FitsParser::parseHeader(lightPaths.first());
    QList<double> lightExposures;
    const qsizetype pace = std::max<qsizetype>(1, lightPaths.size() / 20);
    for (qsizetype i = 0; i < lightPaths.size(); i += pace) {
        if (stop.loadAcquire()) return result;
        const double seconds = exposureOf(lightPaths.at(i));
        if (std::none_of(lightExposures.begin(), lightExposures.end(), [&](double known) { return sameExposure(known, seconds); }))
            lightExposures << seconds;
    }
    const int    lw = FitsScanner::anyField(refHdr, {"NAXIS1"}, "0").toInt();
    const int    lh = FitsScanner::anyField(refHdr, {"NAXIS2"}, "0").toInt();
    bool         lightHasTemp = false;
    const double lightTemp = FitsScanner::anyField(refHdr, {"CCD-TEMP", "CCD_TEMP"}, "").toDouble(&lightHasTemp);
    if (lw <= 0 || lh <= 0)
        return result;

    // Candidate calibration folders: darks/flats/bias sitting beside the lights
    // (sibling folders, and one directory up — e.g. a lights/ folder's parent).
    QSet<QString> darkDirs, flatDirs, biasDirs, flatDarkDirs;
    auto addCandidates = [&](const QString &base) {
        const QDir d(base);
        const QStringList subs = d.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &s : subs) {
            const QString low = s.toLower();
            const QString abs = d.absoluteFilePath(s);
            if (low == "darks" || low == "dark")        darkDirs.insert(abs);
            else if (low == "flats" || low == "flat")   flatDirs.insert(abs);
            else if (low == "bias" || low == "biases")  biasDirs.insert(abs);
            else if (low.contains("dark") && low.contains("flat")) flatDarkDirs.insert(abs);
        }
    };
    QSet<QString> lightDirs;
    for (const QString &p : lightPaths)
        lightDirs.insert(QFileInfo(p).absolutePath());
    for (const QString &ld : lightDirs) {
        addCandidates(ld);
        addCandidates(QFileInfo(ld).absolutePath());
    }

    static const QStringList filters = { "*.fit", "*.fits", "*.FIT", "*.FITS" };
    const QString camera = FitsScanner::anyField(refHdr, {"INSTRUME", "CAMERA", "CAM"}, "").trimmed();
    const QString binning = FitsScanner::anyField(refHdr, {"XBINNING", "BINNING", "CCDXBIN"}, "").trimmed();
    const QString gain = FitsScanner::anyField(refHdr, {"GAIN"}, "").trimmed();
    const QString filter = FitsScanner::anyField(refHdr, {"FILTER", "FILTER1"}, "").trimmed();
    const QString telescope = FitsScanner::anyField(refHdr, {"TELESCOP"}, "").trimmed();
    bool hasFocal = false;
    const double focal = FitsScanner::anyField(refHdr, {"FOCALLEN", "FOCAL_LENGTH"}, "").toDouble(&hasFocal);
    const QDateTime lightDate = PhotoTime::fromUtcText(FitsScanner::anyField(refHdr, {"DATE-OBS", "DATEOBS", "DATE"}, ""));
    auto gather = [&](const QSet<QString> &dirs, const QStringList &lib, const QString &kind, QStringList &out, QString &from) {
        struct Candidate { QString path; QString from; qint64 dateDistance; QString filter; };
        QList<Candidate> accepted;
        QSet<QString> seenPaths;
        auto consider = [&](const QString &path, const QString &origin) {
            if (seenPaths.contains(path)) return;
            seenPaths.insert(path);
            const QHash<QString, QVariant> h = FitsParser::parseHeader(path);
            if (origin == QLatin1String("library")
                    && FitsScanner::detectFrameType(h, QFileInfo(path).fileName()).frameType.compare(kind, Qt::CaseInsensitive) != 0)
                return;
            if (FitsScanner::anyField(h, {"NAXIS1"}, "0").toInt() != lw || FitsScanner::anyField(h, {"NAXIS2"}, "0").toInt() != lh) return;
            auto sameIfKnown = [&](const QString &want, const QStringList &keys) {
                const QString got = FitsScanner::anyField(h, keys, "").trimmed();
                return want.isEmpty() || got.isEmpty() || got.compare(want, Qt::CaseInsensitive) == 0;
            };
            if (!sameIfKnown(camera, {"INSTRUME", "CAMERA", "CAM"}) || !sameIfKnown(binning, {"XBINNING", "BINNING", "CCDXBIN"}) || !sameIfKnown(gain, {"GAIN"})) return;
            if (kind == "dark") {
                const double e = FitsScanner::anyField(h, {"EXPTIME", "EXPOSURE", "EXPOSURE_TIME"}, "0").toDouble();
                if (std::none_of(lightExposures.begin(), lightExposures.end(), [&](double seconds) { return sameExposure(seconds, e); })) return;
                bool hasT = false; const double t = FitsScanner::anyField(h, {"CCD-TEMP", "CCD_TEMP"}, "").toDouble(&hasT);
                if (lightHasTemp && hasT && std::abs(t - lightTemp) > 5.0) return;
            }
            if (kind == "flat") {
                if (!sameIfKnown(filter, {"FILTER", "FILTER1"}) || !sameIfKnown(telescope, {"TELESCOP"})) return;
                bool hf = false; const double cf = FitsScanner::anyField(h, {"FOCALLEN", "FOCAL_LENGTH"}, "").toDouble(&hf);
                if (hasFocal && hf && std::abs(cf - focal) > std::max(1.0, focal * 0.02)) return;
            }
            const QDateTime dt = PhotoTime::fromUtcText(FitsScanner::anyField(h, {"DATE-OBS", "DATEOBS", "DATE"}, ""));
            accepted.append({path, origin, (dt.isValid() && lightDate.isValid()) ? std::abs(dt.secsTo(lightDate)) : std::numeric_limits<qint64>::max(),
                             FitsScanner::anyField(h, {"FILTER", "FILTER1"}, "").trimmed()});
        };
        for (const QString &dir : dirs) {
            QDirIterator files(dir, filters, QDir::Files);
            while (!stop.loadAcquire() && files.hasNext()) consider(QFileInfo(files.next()).absoluteFilePath(), "beside");
        }
        if (accepted.isEmpty())
            for (const QString &p : lib) {
                if (stop.loadAcquire()) return;
                consider(QFileInfo(p).absoluteFilePath(), "library");
            }
        std::sort(accepted.begin(), accepted.end(), [](const Candidate &a, const Candidate &b) { return a.dateDistance < b.dateDistance || (a.dateDistance == b.dateDistance && a.path < b.path); });
        if (kind == "flat" && !accepted.isEmpty()) {
            const Candidate nearest = accepted.first();
            constexpr qint64 kSameNight = 18 * 3600;
            accepted.removeIf([&](const Candidate &c) {
                return c.filter.compare(nearest.filter, Qt::CaseInsensitive) != 0
                    || (c.from == QLatin1String("library") && c.dateDistance != nearest.dateDistance
                        && c.dateDistance - nearest.dateDistance > kSameNight);
            });
        }
        for (const Candidate &c : accepted) out << c.path;
        if (!accepted.isEmpty()) from = accepted.first().from;
    };
    QString darkFrom, flatFrom, biasFrom;
    gather(darkDirs, library, "dark", darks, darkFrom);
    gather(flatDirs, library, "flat", flats, flatFrom);
    gather(biasDirs, library, "bias", bias, biasFrom);
    if (stop.loadAcquire()) return {};

    QStringList flatDarks;
    if (!flats.isEmpty() && bias.isEmpty()) {
        const auto fits = [&](const QString &path) {
            const QHash<QString, QVariant> h = FitsParser::parseHeader(path);
            return FitsScanner::anyField(h, {"NAXIS1"}, "0").toInt() == lw && FitsScanner::anyField(h, {"NAXIS2"}, "0").toInt() == lh;
        };
        const Check check = [&stop] { if (stop.loadAcquire()) throw Stopped(); };
        try {
            QStringList beside, elsewhere;
            for (const QString &dir : flatDarkDirs + darkDirs) {
                QDirIterator files(dir, filters, QDir::Files);
                while (files.hasNext()) {
                    check();
                    const QString path = QFileInfo(files.next()).absoluteFilePath();
                    if (fits(path)) beside << path;
                }
            }
            flatDarks = darksForFlats(flats, beside, check);
            if (flatDarks.isEmpty()) {
                for (const QString &path : library) {
                    check();
                    if (FitsScanner::detectFrameType(FitsParser::parseHeader(path), QFileInfo(path).fileName()).frameType == QLatin1String("DARK") && fits(path))
                        elsewhere << QFileInfo(path).absoluteFilePath();
                }
                flatDarks = darksForFlats(flats, elsewhere, check);
            }
        } catch (const Stopped &) {
            return {};
        }
        flatDarks.sort(Qt::CaseInsensitive);
    }

    darks.sort(Qt::CaseInsensitive);
    flats.sort(Qt::CaseInsensitive);
    bias.sort(Qt::CaseInsensitive);
    result["darks"] = darks;
    result["flats"] = flats;
    result["bias"]  = bias;
    result["flatDarks"] = flatDarks;
    result["darksFrom"] = darkFrom;
    result["flatsFrom"] = flatFrom;
    result["biasFrom"] = biasFrom;
    return result;
}

void StackingService::integrate(const QStringList &paths,
                                const QString &referencePath,
                                const QString &targetName,
                                bool align,
                                const QString &combineMethod,
                                const QString &outputMode,
                                bool autoBalance,
                                const QVariantMap &calibration,
                                const QVariantList &panelIds,
                                bool mosaic,
                                const QVariantMap &options)
{
    if (m_stacking)
        return;

    const QVariantMap comet = options.value("comet").toMap();
    const bool cometRun = !comet.isEmpty();
    align = align || cometRun;
    const bool havePanels = mosaic && !cometRun && align && panelIds.size() == paths.size();
    QStringList frames;
    frames.reserve(paths.size());
    for (int i = 0; i < paths.size(); ++i) {
        if (paths[i].isEmpty())
            continue;
        frames << paths[i];
    }
    const bool mosaicRun = havePanels && frames.size() >= 2;
    if (frames.size() < 2) {
        m_stopped = false;
        m_resultPath.clear();
        m_framesUsed = 0;
        m_framesTotal = frames.size();
        m_lastError = tr("At least two frames are needed to stack.");
        emit resultChanged();
        emit finished(false, QString(), m_lastError);
        return;
    }

    QString reference = referencePath;
    if (reference.isEmpty() || !frames.contains(reference))
        reference = frames.first();

    const bool sigmaClip = (combineMethod.compare("sigma", Qt::CaseInsensitive) == 0
                            || combineMethod.contains("sigma", Qt::CaseInsensitive));

    // Plane ids: 0 = luma, 1 = R, 2 = G, 3 = B. The selected set defines the
    // output channels (one for mono / single-channel, three for colour).
    const QString mode = outputMode.trimmed().toLower();
    QList<int> sel;
    QString modeTag;
    bool fullRes = false;
    if (mode == "colorfull" || mode == "colourfull" || mode == "rgbfull") { sel = {1, 2, 3}; modeTag = "color_full"; fullRes = true; }
    else if (mode == "color" || mode == "colour" || mode == "rgb") { sel = {1, 2, 3}; modeTag = "color"; }
    else if (mode == "r" || mode == "red")                    { sel = {1};       modeTag = "R"; }
    else if (mode == "g" || mode == "green")                  { sel = {2};       modeTag = "G"; }
    else if (mode == "b" || mode == "blue")                   { sel = {3};       modeTag = "B"; }
    else                                                      { sel = {0};       modeTag = "mono"; }
    const bool wantColor = (modeTag != "mono");
    const bool balance = autoBalance && (sel.size() == 3);

    const QStringList darkPaths = calibration.value("darks").toStringList();
    const QStringList flatPaths = calibration.value("flats").toStringList();
    const QStringList givenBias = calibration.value("bias").toStringList();
    const QStringList flatDarks = calibration.value("flatDarks").toStringList();

    m_cancel.storeRelease(0);
    m_stacking = true;
    m_stopped = false;
    m_resultPath.clear();
    m_lastError.clear();
    m_lastWarning.clear();
    m_framesUsed = 0;
    m_framesSetAside = 0;
    m_framesTotal = frames.size();
    m_done = 0;
    m_total = frames.size();
    m_phase = tr("Preparing");
    emit stackingChanged();
    emit progressChanged();
    emit resultChanged();

    const double wantedDrizzle = options.value("drizzle", 1.0).toDouble();
    const double drizzle = wantedDrizzle >= 1.75 ? 2.0 : wantedDrizzle > 1.05 ? 1.5 : 1.0;
    const double dropSize = std::clamp(options.value("dropSize", 0.7).toDouble(), 0.4, 1.0);
    const bool feather = mosaicRun && options.value("feather", false).toBool();
    const bool gradients = mosaicRun && options.value("gradients", false).toBool();
    const bool placeByPointing = mosaicRun && options.value("placeByPointing", false).toBool();

    const bool favourBest = align && options.value("favourBest", false).toBool();
    const int keepBest = align ? std::clamp(options.value("keepBest", 100).toInt(), 10, 100) : 100;

    const QString object = targetName;

    QFuture<StackResult> future = QtConcurrent::run(&Workers::jobs(),
        [this, frames, chosenReference = reference, object, telescope = m_telescope, align, sigmaClip, wantColor, fullRes, balance, sel, modeTag,
         darkPaths, flatPaths, givenBias, flatDarks, mosaicRun, options, drizzle, dropSize,
         feather, gradients, placeByPointing, favourBest, keepBest, comet, cometRun]() -> StackResult
    {
        const auto work = [&]() -> StackResult {
        StackResult res;
        res.framesTotal = frames.size();

        auto progress = [this](int done, int total, const QString &phase) {
            QMetaObject::invokeMethod(this, "reportProgress", Qt::QueuedConnection,
                                      Q_ARG(int, done), Q_ARG(int, total),
                                      Q_ARG(QString, phase));
        };
        auto canceled = [this]() { return m_cancel.loadAcquire() != 0; };
        const Check check = [this] { if (m_cancel.loadAcquire()) throw Stopped(); };

        QString reference = chosenReference;
        Moments moments;
        if (cometRun) {
            moments = momentsOf(frames, check);
            const auto known = [&](const QString &path) {
                const qsizetype at = frames.indexOf(path);
                return at >= 0 && moments.when[(size_t)at].isValid();
            };
            const QString first = comet.value("first").toMap().value("path").toString();
            if (!known(first) || !known(comet.value("last").toMap().value("path").toString())) {
                res.error = tr("The comet could not be followed, because at least one of the two marked photos has no time in it. Mark the comet in two other photos.");
                return res;
            }
            if (!known(reference)) {
                reference = first;
                res.warning = tr("The photos were lined up to another photo, because the one you chose has no time in it.");
            }
            if (moments.fromNames > 0)
                res.warning = addLine(res.warning, tr("%1 of %2 photos have no time in them, so the time in the file name was used.").arg(moments.fromNames).arg(frames.size()));
            if (moments.unknown > 0)
                res.warning = addLine(res.warning, tr("%1 of %2 photos were left out. They have no time in them, so the comet's place is not known.").arg(moments.unknown).arg(frames.size()));
        }

        auto lumaOf = [](const FitsColorData &c) -> FitsPixelData {
            FitsPixelData p;
            p.valid = c.valid; p.width = c.width; p.height = c.height; p.pixels = c.luma;
            return p;
        };
        auto planeOf = [](const FitsColorData &c, int id) -> const std::vector<float> & {
            switch (id) { case 1: return c.r; case 2: return c.g; case 3: return c.b; default: return c.luma; }
        };

        FitsColorData refData = FitsPixelReader::readColor(reference, wantColor, fullRes);
        check();
        if (!refData.valid || refData.width < 2 || refData.height < 2) {
            res.error = tr("Could not read the reference frame.");
            return res;
        }
        if (wantColor && refData.channels != 3) {
            res.error = tr("These frames are not colour (OSC or 3-plane). Choose Mono.");
            return res;
        }
        const int W = refData.width, H = refData.height;
        const qint64 N = (qint64)W * H;
        const int C = sel.size();
        const int refChannels = refData.channels;

        const int masterPlanes = (refChannels == 3) ? 4 : 1;
        auto srcPlane = [](const FitsColorData &d, int k) -> const std::vector<float> & {
            switch (k) { case 1: return d.r; case 2: return d.g; case 3: return d.b; default: return d.luma; }
        };
        auto buildMaster = [&](const QStringList &paths, const QString &phaseName, int &matched) -> FitsColorData {
            matched = 0;
            FitsColorData m;
            if (paths.isEmpty()) return m;

            if (options.value("master", QStringLiteral("clip")).toString().compare(QStringLiteral("median"), Qt::CaseInsensitive) == 0) {
                std::vector<std::vector<float>> result((size_t)masterPlanes, std::vector<float>((size_t)N));
                int seen = 0;
                for (const QString &path : paths) {
                    check();
                    const FitsColorData d = FitsPixelReader::readColor(path, wantColor, fullRes);
                    if (d.valid && d.width == W && d.height == H && d.channels == refChannels) ++seen;
                }
                matched = seen;
                if (!seen) return m;
                const qint64 bytesPerRow = (qint64)W * seen * masterPlanes * (qint64)sizeof(float);
                const int rowsPerStrip = std::max(1, (int)std::min<qint64>(H, (1024LL * 1024 * 1024) / std::max<qint64>(1, bytesPerRow)));
                for (int y0 = 0; y0 < H; y0 += rowsPerStrip) {
                    check();
                    const int rows = std::min(rowsPerStrip, H - y0);
                    const size_t stripN = (size_t)W * rows;
                    std::vector<std::vector<float>> samples;
                    for (int k = 0; k < masterPlanes; ++k) samples.push_back(filled((size_t)seen * stripN, 0.0f, check));
                    int fi = 0;
                    for (const QString &path : paths) {
                        check();
                        const FitsColorData d = FitsPixelReader::readColor(path, wantColor, fullRes);
                        if (!d.valid || d.width != W || d.height != H || d.channels != refChannels) continue;
                        for (int k = 0; k < masterPlanes; ++k) {
                            const auto &pl = srcPlane(d, k);
                            std::copy(pl.begin() + (size_t)y0 * W, pl.begin() + (size_t)(y0 + rows) * W,
                                      samples[(size_t)k].begin() + (size_t)fi * stripN);
                        }
                        ++fi;
                        progress(fi, paths.size(), phaseName);
                    }
                    for (int k = 0; k < masterPlanes; ++k) {
                        auto &dst = result[(size_t)k];
                        auto &src = samples[(size_t)k];
                        inParts(0, stripN, m_cancel, [&](size_t begin, size_t end) {
                        std::vector<float> column((size_t)seen);
                        for (size_t p = begin; p < end; ++p) {
                            column.clear();
                            for (int f = 0; f < seen; ++f)
                                if (const float value = src[(size_t)f * stripN + p]; std::isfinite(value)) column.push_back(value);
                            if (column.empty()) continue;
                            const size_t mid = column.size() / 2;
                            std::nth_element(column.begin(), column.begin() + mid, column.end());
                            float med = column[mid];
                            if ((column.size() & 1) == 0) med = (med + *std::max_element(column.begin(), column.begin() + mid)) * 0.5f;
                            dst[(size_t)y0 * W + p] = med;
                        }
                        });
                    }
                }
                m.valid = true; m.width = W; m.height = H; m.channels = refChannels;
                m.luma = std::move(result[0]);
                if (refChannels == 3) { m.r = std::move(result[1]); m.g = std::move(result[2]); m.b = std::move(result[3]); }
                else m.r = m.luma;
                return m;
            }

            int seen = 0;
            std::vector<int> counts((size_t)masterPlanes * N, 0);
            Outliers outliers(counts.size(), paths.size(), counts.size() * 24 < 2ULL * 1024 * 1024 * 1024 ? 3 : 1, check);
            for (int i = 0; i < paths.size(); ++i) {
                check();
                progress(i, paths.size(), phaseName);
                const FitsColorData d = FitsPixelReader::readColor(paths[i], wantColor, fullRes);
                if (!d.valid || d.width != W || d.height != H || d.channels != refChannels)
                    continue;
                ++seen;
                for (int k = 0; k < masterPlanes; ++k) {
                    const std::vector<float> &pl = srcPlane(d, k);
                    inParts(0, (size_t)N, m_cancel, [&](size_t begin, size_t end) {
                        for (size_t p = begin; p < end; ++p) {
                            const size_t at = (size_t)k * N + p;
                            if (std::isfinite(pl[p])) outliers.add(at, pl[p], ++counts[at]);
                        }
                    });
                }
            }
            if (seen == 0) return m;
            matched = seen;
            for (int k = 0; k < masterPlanes; ++k)
                outliers.settle((size_t)k * N, (size_t)(k + 1) * N, m_cancel, [&](size_t at) { return counts[at]; });
            outliers.forgetExtremes();
            std::fill(counts.begin(), counts.end(), 0);
            std::vector<double> sums(counts.size(), 0.0);
            for (int i = 0; i < paths.size(); ++i) {
                check();
                const FitsColorData d = FitsPixelReader::readColor(paths[i], wantColor, fullRes);
                if (!d.valid || d.width != W || d.height != H || d.channels != refChannels)
                    continue;
                for (int k = 0; k < masterPlanes; ++k) {
                    const std::vector<float> &pl = srcPlane(d, k);
                    inParts(0, (size_t)N, m_cancel, [&](size_t begin, size_t end) {
                        for (size_t p = begin; p < end; ++p) {
                            const size_t at = (size_t)k * N + p;
                            if (!std::isfinite(pl[p]) || !outliers.keeps(at, pl[p])) continue;
                            sums[at] += pl[p];
                            ++counts[at];
                        }
                    });
                }
            }

            auto finishPlane = [&](std::vector<float> &out, int k) {
                out.resize((size_t)N);
                for (qint64 p = 0; p < N; ++p) {
                    const size_t at = (size_t)k * N + p;
                    out[(size_t)p] = counts[at] > 0 ? (float)(sums[at] / counts[at]) : 0.0f;
                }
            };

            m.valid = true; m.width = W; m.height = H; m.channels = refChannels;
            finishPlane(m.luma, 0);
            if (refChannels == 3) { finishPlane(m.r, 1); finishPlane(m.g, 2); finishPlane(m.b, 3); }
            else                  { m.r = m.luma; }
            return m;
        };

        int darkMatched = 0, biasMatched = 0, flatMatched = 0;
        std::vector<FitsColorData> darkMasters;
        std::vector<int> darkFor(frames.size(), 0);
        int darksTried = 0;
        if (!darkPaths.isEmpty()) {
            QList<double> darkSeconds, groups;
            for (const QString &path : darkPaths) { check(); darkSeconds << exposureOf(path); }
            for (int i = 0; i < frames.size(); ++i) {
                check();
                const double seconds = exposureOf(frames.at(i));
                int at = 0;
                while (at < groups.size() && !sameExposure(groups.at(at), seconds)) ++at;
                if (at == groups.size()) groups << seconds;
                darkFor[(size_t)i] = at;
            }
            bool wrongTime = false;
            QHash<QString, int> built;
            std::vector<int> masterOf;
            for (const double seconds : groups) {
                QStringList chosen;
                for (int k = 0; k < darkPaths.size(); ++k)
                    if (seconds <= 0.0 || darkSeconds.at(k) <= 0.0 || sameExposure(seconds, darkSeconds.at(k))) chosen << darkPaths.at(k);
                if (chosen.isEmpty()) { chosen = darkPaths; wrongTime = true; }
                const QString key = chosen.join(QLatin1Char('\n'));
                if (!built.contains(key)) {
                    int matched = 0;
                    built.insert(key, int(darkMasters.size()));
                    darkMasters.push_back(buildMaster(chosen, tr("Master dark"), matched));
                    darkMatched += matched;
                    darksTried += chosen.size();
                    check();
                }
                masterOf.push_back(built.value(key));
            }
            for (int &group : darkFor) group = masterOf[(size_t)group];
            if (wrongTime)
                res.warning = addLine(res.warning, tr("Some darks have a different exposure time than the photos, so noise may remain."));
        }
        const QStringList biasPaths = givenBias.isEmpty() ? darksForFlats(flatPaths, flatDarks + darkPaths, check) : givenBias;
        FitsColorData mBias = buildMaster(biasPaths, tr("Master bias"), biasMatched);
        check();
        FitsColorData mFlat = buildMaster(flatPaths, tr("Master flat"), flatMatched);
        check();

        // Warn when supplied calibration frames didn't match the lights' geometry.
        {
            QStringList notes;
            auto note = [&](const QString &name, int tried, int matched) {
                if (matched < tried)
                    notes << QString("%1 %2/%3").arg(name).arg(matched).arg(tried);
            };
            note(tr("darks"), darksTried, darkMatched);
            note(tr("flats"), flatPaths.size(), flatMatched);
            note(tr("bias"), biasPaths.size(), biasMatched);
            if (!notes.isEmpty())
                res.warning = addLine(res.warning, tr("Some calibration frames didn't match the lights' size and were skipped (%1 used).")
                                  .arg(notes.join(", ")));
        }

        // Correct the flat (subtract bias) and normalise each plane to mean 1,
        // clamped away from zero so vignetted corners can't blow up on division.
        check();
        const double flatLevel = mFlat.valid ? channelLevels({ &mFlat.luma }).front() : 0.0;
        if (mFlat.valid) {
            auto normalizePlane = [&](std::vector<float> &fl, const std::vector<float> *bias) {
                double sum = 0.0;
                for (qint64 p = 0; p < N; ++p) {
                    if (bias) fl[(size_t)p] -= (*bias)[(size_t)p];
                    sum += fl[(size_t)p];
                }
                const double mean = sum / (double)N;
                if (mean <= 1e-6) { std::fill(fl.begin(), fl.end(), 1.0f); return false; }
                for (qint64 p = 0; p < N; ++p)
                    fl[(size_t)p] = (float)std::max(0.1, fl[(size_t)p] / mean);
                return true;
            };
            const bool hb = mBias.valid;
            const bool emptyFlat = !normalizePlane(mFlat.luma, hb ? &mBias.luma : nullptr);
            if (refChannels == 3) {
                normalizePlane(mFlat.r, hb ? &mBias.r : nullptr);
                normalizePlane(mFlat.g, hb ? &mBias.g : nullptr);
                normalizePlane(mFlat.b, hb ? &mBias.b : nullptr);
            }
            if (emptyFlat) {
                mFlat = {};
                res.warning = addLine(res.warning, tr("The flats are empty or darker than the bias frames, so they were not used."));
            }
        }

        const bool haveDark = std::any_of(darkMasters.begin(), darkMasters.end(), [](const FitsColorData &d) { return d.valid; });
        const bool calibrating = haveDark || mBias.valid || mFlat.valid;
        if (mFlat.valid && !mBias.valid) {
            if (!haveDark)
                res.warning = addLine(res.warning, tr("The flats were used without bias frames, so the corners of the picture may be too bright."));
            else if (channelLevels({ &darkMasters.front().luma }).front() > 0.05 * flatLevel)
                res.warning = addLine(res.warning, tr("The flats were used without bias frames, so the corners of the picture may be too dark."));
        }

        // (light - dark[or bias]) / normalised-flat, applied per plane in place.
        auto applyCalibration = [&](FitsColorData &L, int frame) {
            if (!calibrating) return;
            const FitsColorData none;
            const FitsColorData &mDark = darkMasters.empty() ? none : darkMasters[(size_t)darkFor[(size_t)frame]];
            auto doPlane = [&](std::vector<float> &lp, const std::vector<float> *dk,
                               const std::vector<float> *bs, const std::vector<float> *fl) {
                for (qint64 p = 0; p < N; ++p) {
                    double v = lp[(size_t)p];
                    if (dk)      v -= (*dk)[(size_t)p];
                    else if (bs) v -= (*bs)[(size_t)p];
                    if (fl)      v /= (*fl)[(size_t)p];
                    lp[(size_t)p] = (float)v;
                }
            };
            doPlane(L.luma, mDark.valid ? &mDark.luma : nullptr,
                    mBias.valid ? &mBias.luma : nullptr, mFlat.valid ? &mFlat.luma : nullptr);
            if (refChannels == 3) {
                doPlane(L.r, mDark.valid ? &mDark.r : nullptr, mBias.valid ? &mBias.r : nullptr, mFlat.valid ? &mFlat.r : nullptr);
                doPlane(L.g, mDark.valid ? &mDark.g : nullptr, mBias.valid ? &mBias.g : nullptr, mFlat.valid ? &mFlat.g : nullptr);
                doPlane(L.b, mDark.valid ? &mDark.b : nullptr, mBias.valid ? &mBias.b : nullptr, mFlat.valid ? &mFlat.b : nullptr);
            }
        };

        const int refIndex = frames.indexOf(reference);
        applyCalibration(refData, refIndex);
        check();

        std::vector<StarPoint> refStars;
        if (align) {
            refStars = StarFinder::detectStars(lumaOf(refData), 60);
            if (refStars.size() < 4) {
                res.error = tr("The reference frame has too few stars to align to.");
                return res;
            }
        }
        int    Wc = W, Hc = H;
        std::vector<SkyMosaic::View> F(frames.size());

        std::vector<std::vector<SkyMosaic::Tilt>> frameOffset(frames.size(), std::vector<SkyMosaic::Tilt>(C));

        const bool judging = favourBest || keepBest < 100;
        std::vector<Merit> merits(frames.size());
        std::vector<std::vector<float>> skyLevels(frames.size());
        const auto levelsOf = [&](const FitsColorData &d) {
            std::vector<const std::vector<float> *> planes;
            for (int id : sel) planes.push_back(&planeOf(d, id));
            return channelLevels(planes);
        };

        QThreadPool pool;
        const qint64 frameBytes = std::max<qint64>(1, N * 16);
        const qint64 roomFor = 600LL * 1024 * 1024 / frameBytes;
        const int atOnce = int(std::clamp<qint64>(roomFor, 1, std::max(1, QThread::idealThreadCount() / 2)));
        pool.setMaxThreadCount(atOnce);

        if (!mosaicRun) {
            // Phase 1: per-frame registration (reference maps to identity). Prefer a
            // rotation-aware affine fit; fall back to a translation-only match.
            SkyMosaic::View *const placed = F.data();
            QAtomicInt aligned { 0 };
            QList<int> order(frames.size());
            std::iota(order.begin(), order.end(), 0);
            QtConcurrent::blockingMap(&pool, order, [&](const int &i) {
                if (canceled()) return;
                if (frames.at(i) == reference) {
                    placed[i].ok = true;
                    if (judging) merits[(size_t)i] = judge(lumaOf(refData));
                    skyLevels[(size_t)i] = levelsOf(refData);
                } else {
                    FitsColorData d = FitsPixelReader::readColor(frames.at(i), wantColor, fullRes);
                    if (d.valid && d.width == W && d.height == H && d.channels == refChannels) {
                        if (canceled()) return;
                        applyCalibration(d, i);
                        skyLevels[(size_t)i] = levelsOf(d);
                        if (canceled()) return;
                        if (!align) {
                            placed[i].ok = true;
                            progress(aligned.fetchAndAddRelaxed(1) + 1, frames.size(), tr("Measuring"));
                            return;
                        }
                        const std::vector<StarPoint> stars = StarFinder::detectStars(lumaOf(d), 60);
                        if (canceled()) return;
                        if (judging) merits[(size_t)i] = judge(lumaOf(d));
                        if (canceled()) return;
                        Transform t = estimateTransform(refStars, stars, false, canceled);
                        if (!t.ok) {
                            const Offset o = matchOffset(refStars, stars);
                            if (o.ok) { t.ok = true; t.a = 1; t.b = 0; t.c = 0; t.d = 1; t.tx = o.dx; t.ty = o.dy; }
                        }
                        if (t.ok) placed[i] = { true, { t.a, t.b, t.tx, t.c, t.d, t.ty, 0, 0, 1 } };
                    }
                }
                progress(aligned.fetchAndAddRelaxed(1) + 1, frames.size(), align ? tr("Aligning") : tr("Measuring"));
            });
            check();
        } else {
            std::vector<SkyMosaic::Shot> shots(frames.size());
            std::vector<SkyMosaic::Sky> skies(frames.size());
            QAtomicInt looked { 0 };
            QList<int> order(frames.size());
            std::iota(order.begin(), order.end(), 0);
            QtConcurrent::blockingMap(&pool, order, [&](const int &i) {
                if (canceled()) return;
                FitsColorData d = FitsPixelReader::readColor(frames.at(i), wantColor, fullRes);
                if (d.valid && d.width == W && d.height == H && d.channels == refChannels) {
                    if (canceled()) return;
                    applyCalibration(d, i);
                    SkyMosaic::Sky &sky = skies[(size_t)i];
                    sky.cell = std::max(16.0, std::max(W, H) / 20.0);
                    sky.across = std::max(2, int(W / sky.cell));
                    sky.down = std::max(2, int(H / sky.cell));
                    std::vector<float> samples;
                    for (int ci = 0; ci < C; ++ci) {
                        const std::vector<float> &plane = planeOf(d, sel[ci]);
                        std::vector<float> levels((size_t)sky.across * sky.down);
                        for (int gy = 0; gy < sky.down; ++gy)
                            for (int gx = 0; gx < sky.across; ++gx) {
                                samples.clear();
                                const int y1 = std::min(H, int((gy + 1) * sky.cell)), x1 = std::min(W, int((gx + 1) * sky.cell));
                                for (int y = int(gy * sky.cell); y < y1; y += 2)
                                    for (int x = int(gx * sky.cell) + (y / 2 & 1); x < x1; x += 2)
                                        if (const float value = plane[(size_t)y * W + x]; std::isfinite(value)) samples.push_back(value);
                                levels[(size_t)gy * sky.across + gx] = samples.empty() ? kMissing : medianOf(samples);
                            }
                        fillGaps(levels);
                        sky.levels.push_back(std::move(levels));
                    }
                    if (canceled()) return;
                    FitsPixelData even = lumaOf(d);
                    flattenSky(even);
                    if (canceled()) return;
                    shots[(size_t)i].stars = StarFinder::detectStars(even, 150);
                    if (canceled()) return;
                    if (judging) merits[(size_t)i] = judge(even);
                    shots[(size_t)i].pointing = SkyPlacement::read(FitsParser::parseHeader(frames.at(i)), W, H);
                }
                progress(looked.fetchAndAddRelaxed(1) + 1, frames.size(), tr("Finding the stars"));
            });
            check();
            if (shots[(size_t)refIndex].stars.size() < 6) {
                res.error = tr("The reference frame has too few stars to align to.");
                return res;
            }

            SkyMosaic::Layout layout = SkyMosaic::place(shots, refIndex, W, H, placeByPointing,
                [&](int done, int total) { progress(done, total, tr("Placing the photos on the sky")); }, canceled);
            check();
            Wc = layout.width;
            Hc = layout.height;
            if ((qint64)Wc * Hc > 120000000LL) {
                res.error = tr("The mosaic canvas is too large to stack in memory.");
                return res;
            }
            if ((qint64)(Wc * drizzle) * (qint64)(Hc * drizzle) > 120000000LL) {
                res.error = tr("This mosaic is too large to drizzle in memory. Turn drizzle off or make it smaller.");
                return res;
            }
            if (layout.leftOut > 0)
                res.warning = addLine(res.warning, tr("%1 of %2 photos could not be placed by their stars and were left out.")
                                  .arg(layout.leftOut).arg(frames.size()));
            if (layout.byPointing > 0) {
                const QString note = (layout.guessedRotation
                    ? tr("Placed by where the telescope pointed: %1 of %2 photos. The camera's rotation is not recorded, so they may be turned slightly.")
                    : tr("Placed by where the telescope pointed: %1 of %2 photos. Stars there may look doubled."))
                    .arg(layout.byPointing).arg(frames.size());
                res.warning = addLine(res.warning, note);
            }

            frameOffset = SkyMosaic::level(skies, layout, C, gradients,
                [&](int done, int total) { progress(done, total, tr("Measuring the sky")); }, canceled);
            check();
            F = std::move(layout.views);
        }

        if (cometRun) {
            struct Sighting { bool ok = false; double x = 0, y = 0; QDateTime when; };
            const auto look = [&](const QVariantMap &mark) {
                Sighting s;
                const int i = frames.indexOf(mark.value("path").toString());
                SkyMosaic::View back;
                if (i < 0 || !F[(size_t)i].ok || !F[(size_t)i].inverse(back)) return s;
                FitsColorData d = FitsPixelReader::readColor(frames.at(i), wantColor, fullRes);
                if (!d.valid || d.width != W || d.height != H) return s;
                const double down = mark.value("y").toDouble();
                double x = mark.value("x").toDouble() * W - 0.5;
                double y = (SkyPlacement::topRowFirst(FitsParser::parseHeader(frames.at(i))) ? down : 1.0 - down) * H - 0.5;
                settleOnHead(lumaOf(d), x, y);
                back.at(x, y, s.x, s.y);
                s.when = moments.when[(size_t)i];
                s.ok = s.when.isValid();
                return s;
            };
            check();
            const Sighting first = look(comet.value("first").toMap()), last = look(comet.value("last").toMap());
            if (!first.ok || !last.ok) {
                res.error = tr("The comet could not be followed, because one of the two marked photos could not be lined up. Mark it in two other photos.");
                return res;
            }
            const double span = first.when.msecsTo(last.when);
            if (std::abs(span) < 1000.0) {
                res.error = tr("The comet needs to be marked in two photos taken at different times.");
                return res;
            }
            const double perX = (last.x - first.x) / span, perY = (last.y - first.y) / span;
            const QDateTime middle = moments.when[(size_t)refIndex];
            for (int i = 0; i < frames.size(); ++i) {
                SkyMosaic::View &view = F[(size_t)i];
                if (!view.ok) continue;
                check();
                const QDateTime when = moments.when[(size_t)i];
                if (!when.isValid()) { view.ok = false; continue; }
                const double sx = perX * middle.msecsTo(when), sy = perY * middle.msecsTo(when);
                for (int row = 0; row < 3; ++row) view.m[row * 3 + 2] += view.m[row * 3] * sx + view.m[row * 3 + 1] * sy;
            }
        }

        if (haveDark || mBias.valid) {
            skyLevels.push_back(levelsOf(refData));
            const bool tooBright = std::any_of(skyLevels.begin(), skyLevels.end(), [](const std::vector<float> &levels) {
                return std::any_of(levels.begin(), levels.end(), [](float level) { return level <= 0.0f; }); });
            skyLevels.pop_back();
            if (tooBright)
                res.warning = addLine(res.warning, tr("The darks or bias frames are as bright as the photos, or brighter. They may not belong to these photos, and the picture may come out too dark."));
        }

        int setAside = 0;
        std::vector<double> share(frames.size(), 1.0);
        if (judging) {
            const std::vector<double> score = scoreAgainstNeighbours(merits, F, W, H);
            std::vector<int> worstFirst;
            int placedCount = 0;
            for (int i = 0; i < frames.size(); ++i) {
                if (!F[(size_t)i].ok) continue;
                ++placedCount;
                if (score[(size_t)i] >= 0.0 && i != refIndex) worstFirst.push_back(i);
                if (favourBest && score[(size_t)i] >= 0.0) share[(size_t)i] = std::clamp(score[(size_t)i], 0.1, 4.0);
            }
            std::stable_sort(worstFirst.begin(), worstFirst.end(), [&](int a, int b) { return score[(size_t)a] < score[(size_t)b]; });
            const int tooMany = std::min<int>(placedCount * (100 - keepBest) / 100, std::max(0, placedCount - 2));
            if (mosaicRun)
                worstFirst = SkyMosaic::weakest(F, score, W, H, Wc, Hc, keepBest, refIndex);
            setAside = std::min<int>(tooMany, int(worstFirst.size()));
            for (int k = 0; k < setAside; ++k) F[(size_t)worstFirst[(size_t)k]].ok = false;
            if (tooMany > 0 && setAside == 0)
                res.warning = addLine(res.warning, tr("There were too few similar photos to pick the best ones, so all were used."));
        }
        if (!mosaicRun)
            for (int i = 0; i < frames.size(); ++i)
                if (!skyLevels[(size_t)i].empty() && !skyLevels[(size_t)refIndex].empty())
                    for (int ci = 0; ci < C; ++ci)
                        frameOffset[(size_t)i][(size_t)ci].level = skyLevels[(size_t)refIndex][(size_t)ci] - skyLevels[(size_t)i][(size_t)ci];

        // Phase 2: accumulate per-channel mean (and variance, for sigma clipping)
        // over the output canvas, sampling each frame through its F[i] map.
        const qint64 Nc = (qint64)Wc * Hc;
        const int depth = Nc * C * 24 < 4LL * 1024 * 1024 * 1024 ? 3 : 1;
        {
            const qint64 combining = Nc * (sigmaClip ? C * (16LL + 8 * depth) : C * 8LL) + Nc * 12;
            const qint64 finishing = Nc * 12 + Nc * C * (sigmaClip ? 36LL : 12LL);
            const qint64 drizzling = drizzle > 1.0 ? Nc * 12 + Nc * C * (sigmaClip ? 20LL : 4LL) + qint64(Nc * drizzle * drizzle) * C * 12 : 0;
            const qint64 needed = std::max({ combining, finishing, drizzling }) + atOnce * frameBytes;
            const qint64 room = FitsPixelReader::freeMemory();
            if (needed > 512LL * 1024 * 1024 && needed > room) {
                const auto gigabytes = [](qint64 bytes) { return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 1); };
                res.error = tr("This picture needs about %1 GB of free memory, and %2 GB is free. Turn drizzle off, choose a half-size output or close other programs.")
                                .arg(gigabytes(needed), gigabytes(room));
                return res;
            }
        }
        std::vector<double> mean = filled(sigmaClip ? 0 : (size_t)C * Nc, 0.0, check);
        std::vector<int>    cnt = filled((size_t)Nc, 0, check);
        const bool weighted = feather || favourBest;
        std::vector<double> weights = filled(weighted && !sigmaClip ? (size_t)Nc : 0, 0.0, check);
        std::vector<char> taken((size_t)frames.size(), 0);
        const int planned = int(std::count_if(F.begin(), F.end(), [](const SkyMosaic::View &view) { return view.ok; }));
        Outliers outliers(sigmaClip ? (size_t)C * Nc : 0, planned, depth, check);
        const auto edgeWeight = [&](double sx, double sy) {
            const double edge = std::min({ sx + 1.0, (double)W - sx, sy + 1.0, (double)H - sy });
            return std::clamp(edge / (0.5 * std::min(W, H)), 1e-3, 1.0);
        };
        int used = 0;

        struct Shift { double x = 0.0, y = 0.0; };
        const auto sampleAt = [&](const std::vector<const std::vector<float> *> &src, const std::vector<Shift> &shifts,
                                  const std::vector<SkyMosaic::Tilt> &off, int ox, int oy, double sx, double sy, std::vector<double> &values) {
            if (std::floor(sx) < 0 || std::floor(sy) < 0 || std::floor(sx) >= W || std::floor(sy) >= H) return false;
            for (int ci = 0; ci < C; ++ci) {
                const Shift &shift = shifts[(size_t)ci];
                const double px = shift.x == 0.0 ? sx : std::clamp(sx - shift.x, 0.0, W - 1.0);
                const double py = shift.y == 0.0 ? sy : std::clamp(sy - shift.y, 0.0, H - 1.0);
                const int x0 = (int)px, y0 = (int)py;
                const int x1 = std::min(x0 + 1, W - 1), y1 = std::min(y0 + 1, H - 1);
                const double fx = px - x0, fy = py - y0;
                const std::vector<float> &pl = *src[(size_t)ci];
                const size_t b00 = (size_t)y0 * W + x0, b10 = (size_t)y0 * W + x1;
                const size_t b01 = (size_t)y1 * W + x0, b11 = (size_t)y1 * W + x1;
                const double top = pl[b00] + (pl[b10] - pl[b00]) * fx;
                const double bot = pl[b01] + (pl[b11] - pl[b01]) * fx;
                values[(size_t)ci] = top + (bot - top) * fy + off[(size_t)ci].level + off[(size_t)ci].x * ox + off[(size_t)ci].y * oy;
                if (!std::isfinite(values[(size_t)ci])) return false;
            }
            return true;
        };
        struct Loaded { FitsColorData data; int frame; int left, top, right, bottom; };
        const int strips = std::max(1, QThread::idealThreadCount() - 1);
        QList<int> stripOrder(strips);
        std::iota(stripOrder.begin(), stripOrder.end(), 0);
        const auto combine = [&](const QString &phase, int &seen, const auto &onRow) {
            for (int from = 0; from < frames.size(); from += atOnce) {
                check();
                progress(from, frames.size(), phase);
                std::vector<Loaded> batch;
                for (int i = from; i < std::min<int>(from + atOnce, frames.size()); ++i)
                    if (F[(size_t)i].ok) batch.push_back({ {}, i, 0, 0, Wc, Hc });
                QtConcurrent::blockingMap(&pool, batch, [&](Loaded &l) {
                    if (canceled()) return;
                    l.data = FitsPixelReader::readColor(frames.at(l.frame), wantColor, fullRes);
                    if (!l.data.valid || l.data.width != W || l.data.height != H || l.data.channels != refChannels) { l.data = {}; return; }
                    if (canceled()) return;
                    applyCalibration(l.data, l.frame);
                    SkyMosaic::View back;
                    if (!F[(size_t)l.frame].inverse(back)) return;
                    double x0 = Wc, y0 = Hc, x1 = 0, y1 = 0;
                    for (int k = 0; k < 4; ++k) {
                        double x, y;
                        back.at(k & 1 ? W : -1, k & 2 ? H : -1, x, y);
                        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
                    }
                    l.left = std::clamp((int)std::floor(x0) - 1, 0, Wc); l.right = std::clamp((int)std::ceil(x1) + 2, 0, Wc);
                    l.top = std::clamp((int)std::floor(y0) - 1, 0, Hc); l.bottom = std::clamp((int)std::ceil(y1) + 2, 0, Hc);
                });
                check();
                for (const Loaded &l : batch) if (l.data.valid) { ++seen; taken[(size_t)l.frame] = 1; }
                QtConcurrent::blockingMap(&Workers::parts(), stripOrder, [&](const int &strip) {
                    const int first = int((qint64)Hc * strip / strips), last = int((qint64)Hc * (strip + 1) / strips);
                    for (const Loaded &l : batch) {
                        if (!l.data.valid || canceled()) continue;
                        std::vector<const std::vector<float> *> src(C);
                        for (int ci = 0; ci < C; ++ci) src[ci] = &planeOf(l.data, sel[ci]);
                        std::vector<double> values((size_t)C);
                        const Shift red { l.data.redX, l.data.redY }, blue { l.data.blueX, l.data.blueY };
                        std::vector<Shift> shifts;
                        for (int id : sel) shifts.push_back(id == 1 ? red : id == 3 ? blue : Shift{});
                        for (int oy = std::max(first, l.top); oy < std::min(last, l.bottom) && !canceled(); ++oy)
                            onRow(F[(size_t)l.frame], src, frameOffset[(size_t)l.frame], oy, l.left, l.right, share[(size_t)l.frame], shifts, values);
                    }
                });
                check();
            }
        };

        combine(sigmaClip ? tr("Measuring") : tr("Combining"), used,
            [&](const SkyMosaic::View &t, const std::vector<const std::vector<float> *> &src, const std::vector<SkyMosaic::Tilt> &off, int oy, int left, int right, double worth,
                const std::vector<Shift> &shifts, std::vector<double> &values) {
                for (int ox = left; ox < right; ++ox) {
                    double sx, sy;
                    t.at(ox, oy, sx, sy);
                    if (!sampleAt(src, shifts, off, ox, oy, sx, sy, values)) continue;
                    const qint64 p = (qint64)oy * Wc + ox;
                    ++cnt[(size_t)p];
                    if (sigmaClip) {
                        for (int ci = 0; ci < C; ++ci) outliers.add((size_t)ci * Nc + p, (float)values[(size_t)ci], cnt[(size_t)p]);
                        continue;
                    }
                    const double w = feather ? edgeWeight(sx, sy) * worth : worth;
                    const double n = weighted ? (weights[(size_t)p] += w) : cnt[(size_t)p];
                    for (int ci = 0; ci < C; ++ci) {
                        double &mn = mean[(size_t)ci * Nc + p];
                        mn += (values[(size_t)ci] - mn) * w / n;
                    }
                }
            });

        if (used < 2) {
            res.error = align
                ? (mosaicRun ? tr("Fewer than two frames could be placed into the mosaic.")
                             : tr("Fewer than two frames could be aligned to the reference."))
                : tr("Fewer than two frames could be read.");
            return res;
        }

        std::vector<float> out = filled((size_t)C * Nc, 0.0f, check);

        if (!sigmaClip) {
            inParts(0, (size_t)C * Nc, m_cancel, [&](size_t begin, size_t end) {
                for (size_t k = begin; k < end; ++k) out[k] = (float)mean[k];
            });
        } else {
            for (int ci = 0; ci < C; ++ci)
                outliers.settle((size_t)ci * Nc, (size_t)(ci + 1) * Nc, m_cancel, [&](size_t at) { return cnt[at - (size_t)ci * Nc]; });
            outliers.forgetExtremes();
            std::vector<double> clipSum = filled((size_t)C * Nc, 0.0, check);
            std::vector<double> clipCnt = filled((size_t)C * Nc, 0.0, check);

            int again = 0;
            combine(tr("Combining"), again,
                [&](const SkyMosaic::View &t, const std::vector<const std::vector<float> *> &src, const std::vector<SkyMosaic::Tilt> &off, int oy, int left, int right, double worth,
                const std::vector<Shift> &shifts, std::vector<double> &values) {
                for (int ox = left; ox < right; ++ox) {
                    double sx, sy;
                    t.at(ox, oy, sx, sy);
                    if (!sampleAt(src, shifts, off, ox, oy, sx, sy, values)) continue;
                    const double w = feather ? edgeWeight(sx, sy) * worth : worth;
                    for (int ci = 0; ci < C; ++ci) {
                        const size_t cp = (size_t)ci * Nc + (size_t)oy * Wc + ox;
                        if (!outliers.keeps(cp, values[(size_t)ci])) continue;
                        clipSum[cp] += w * values[(size_t)ci];
                        clipCnt[cp] += w;
                    }
                }
            });

            inParts(0, (size_t)C * Nc, m_cancel, [&](size_t begin, size_t end) {
                for (size_t k = begin; k < end; ++k) out[k] = clipCnt[k] > 0 ? (float)(clipSum[k] / clipCnt[k]) : 0.0f;
            });
            if (used < 4)
                res.warning = addLine(res.warning, tr("With fewer than 4 photos, trails and hot pixels can only be partly removed."));
        }
        std::vector<double>().swap(mean);
        std::vector<double>().swap(weights);

        if (const int missing = int(frames.size()) - used - setAside - moments.unknown; !mosaicRun && missing > 0)
            res.warning = addLine(res.warning, tr("%1 of %2 photos could not be used. They may be damaged, have another size, or not line up.").arg(missing).arg(frames.size()));

        int Wo = Wc, Ho = Hc;
        if (drizzle > 1.0) {
            Wo = (int)std::ceil(Wc * drizzle);
            Ho = (int)std::ceil(Hc * drizzle);
            const qint64 Nd = (qint64)Wo * Ho;
            std::vector<float> total = filled((size_t)C * Nd, 0.0f, check), weight = filled((size_t)C * Nd, 0.0f, check);
            const auto patternColour = [](const QString &pattern, int x, int y) {
                const QChar c = pattern.at(((y & 1) << 1) | (x & 1));
                return c == QLatin1Char('R') ? 1 : c == QLatin1Char('B') ? 3 : 2;
            };
            for (int i = 0; i < frames.size(); ++i) {
                check();
                if (!F[(size_t)i].ok) continue;
                progress(i, frames.size(), tr("Drizzling"));
                FitsColorData d = FitsPixelReader::readColor(frames[i], wantColor, fullRes);
                if (!d.valid || d.width != W || d.height != H || d.channels != refChannels) continue;
                check();
                applyCalibration(d, i);
                SkyMosaic::View back;
                if (!F[(size_t)i].inverse(back)) continue;
                double ax, ay, bx, by, dx, dy;
                back.at(W / 2.0, H / 2.0, ax, ay);
                back.at(W / 2.0 + 1, H / 2.0, bx, by);
                back.at(W / 2.0, H / 2.0 + 1, dx, dy);
                const double half = 0.5 * dropSize * drizzle * std::sqrt(std::abs((bx - ax) * (dy - ay) - (by - ay) * (dx - ax)));
                const bool mosaicPixels = d.bayerPattern.size() == 4;
                for (int ci = 0; ci < C; ++ci) {
                    check();
                    const std::vector<float> &plane = planeOf(d, sel[ci]);
                    const SkyMosaic::Tilt &off = frameOffset[(size_t)i][(size_t)ci];
                    float *const sums = total.data() + (size_t)ci * Nd;
                    float *const shares = weight.data() + (size_t)ci * Nd;
                    const size_t base = (size_t)ci * Nc;
                    const double shiftX = sel[ci] == 1 ? d.redX : sel[ci] == 3 ? d.blueX : 0.0;
                    const double shiftY = sel[ci] == 1 ? d.redY : sel[ci] == 3 ? d.blueY : 0.0;
                    for (int y = 0; y < H; ++y) {
                        if (y % 32 == 0) check();
                        for (int x = 0; x < W; ++x) {
                            if (mosaicPixels && patternColour(d.bayerPattern, x, y) != sel[ci]) continue;
                            double cx, cy;
                            back.at(x + shiftX, y + shiftY, cx, cy);
                            const double v = plane[(size_t)y * W + x] + off.level + off.x * cx + off.y * cy;
                            if (!std::isfinite(v)) continue;
                            if (sigmaClip) {
                                const int nx = (int)std::lround(cx), ny = (int)std::lround(cy);
                                if (nx >= 1 && ny >= 1 && nx < Wc - 1 && ny < Hc - 1) {
                                    const size_t p = (size_t)ny * Wc + nx;
                                    const size_t q = base + p;
                                    if (cnt[p] >= 3) {
                                        const double steep = std::max({ std::abs(out[q + 1] - out[q]), std::abs(out[q - 1] - out[q]),
                                                                        std::abs(out[q + (size_t)Wc] - out[q]), std::abs(out[q - (size_t)Wc] - out[q]) });
                                        if (!outliers.keeps(q, v, steep)) continue;
                                    }
                                }
                            }
                            const double w = feather ? edgeWeight(x, y) * share[(size_t)i] : share[(size_t)i];
                            const double left = (cx + 0.5) * drizzle - half, right = left + 2.0 * half;
                            const double top = (cy + 0.5) * drizzle - half, bottom = top + 2.0 * half;
                            const int x0 = std::max(0, (int)std::floor(left)), x1 = std::min(Wo - 1, (int)std::ceil(right) - 1);
                            const int y0 = std::max(0, (int)std::floor(top)), y1 = std::min(Ho - 1, (int)std::ceil(bottom) - 1);
                            for (int oy = y0; oy <= y1; ++oy) {
                                const double tall = std::min(bottom, oy + 1.0) - std::max(top, (double)oy);
                                for (int ox = x0; ox <= x1; ++ox) {
                                    const double area = tall * (std::min(right, ox + 1.0) - std::max(left, (double)ox)) * w;
                                    if (area <= 0.0) continue;
                                    const size_t at = (size_t)oy * Wo + ox;
                                    sums[at] += (float)(area * v);
                                    shares[at] += (float)area;
                                }
                            }
                        }
                    }
                }
            }
            qint64 holes = 0, covered = 0;
            std::vector<float> finer = filled((size_t)C * Nd, 0.0f, check);
            for (int oy = 0; oy < Ho; ++oy) {
                check();
                for (int ox = 0; ox < Wo; ++ox) {
                    const double cx = std::clamp((ox + 0.5) / drizzle - 0.5, 0.0, Wc - 1.0);
                    const double cy = std::clamp((oy + 0.5) / drizzle - 0.5, 0.0, Hc - 1.0);
                    const int x0 = (int)cx, y0 = (int)cy, x1 = std::min(x0 + 1, Wc - 1), y1 = std::min(y0 + 1, Hc - 1);
                    if (cnt[(size_t)std::lround(cy) * Wc + (size_t)std::lround(cx)] == 0) continue;
                    for (int ci = 0; ci < C; ++ci) {
                        const size_t at = (size_t)ci * Nd + (size_t)oy * Wo + ox;
                        ++covered;
                        if (weight[at] > 1e-3f) { finer[at] = total[at] / weight[at]; continue; }
                        ++holes;
                        const size_t base = (size_t)ci * Nc;
                        const double fx = cx - x0, fy = cy - y0;
                        const double up = out[base + (size_t)y0 * Wc + x0] * (1 - fx) + out[base + (size_t)y0 * Wc + x1] * fx;
                        const double low = out[base + (size_t)y1 * Wc + x0] * (1 - fx) + out[base + (size_t)y1 * Wc + x1] * fx;
                        finer[at] = (float)(up * (1 - fy) + low * fy);
                    }
                }
            }
            out = std::move(finer);
            QString note;
            if (used < 15)
                note = tr("Drizzle works best with 15 or more photos. This one had %1.").arg(used);
            if (covered > 0 && holes * 50 > covered) {
                const QString gaps = tr("%1% of the drizzled picture had no photo data at that size and was filled in from the ordinary picture.")
                                         .arg(100.0 * holes / covered, 0, 'f', 0);
                note = note.isEmpty() ? gaps : note + QLatin1Char('\n') + gaps;
            }
            if (!note.isEmpty())
                res.warning = addLine(res.warning, note);
        }
        const qint64 No = (qint64)Wo * Ho;

        if (balance && C == 3) {
            // Grey-world white balance: equalise the per-channel medians (which
            // are dominated by sky background), neutralising the OSC green cast.
            auto channelMedian = [&](int ci) -> double {
                const size_t base = (size_t)ci * No;
                const size_t sampleN = std::min<size_t>((size_t)No, 100000);
                const double step = (double)No / (double)sampleN;
                std::vector<float> s;
                s.reserve(sampleN);
                for (size_t i = 0; i < sampleN; ++i) {
                    const float v = out[base + (size_t)(i * step)];
                    if (v != 0.0f) s.push_back(v);      // skip canvas no-data padding
                }
                if (s.empty()) return 0.0;
                std::nth_element(s.begin(), s.begin() + s.size() / 2, s.end());
                return s[s.size() / 2];
            };
            const double m0 = channelMedian(0), m1 = channelMedian(1), m2med = channelMedian(2);
            if (m0 > 1e-6 && m1 > 1e-6 && m2med > 1e-6) {
                const double target = (m0 + m1 + m2med) / 3.0;
                const double sc[3] = {
                    std::clamp(target / m0, 0.2, 5.0),
                    std::clamp(target / m1, 0.2, 5.0),
                    std::clamp(target / m2med, 0.2, 5.0)
                };
                for (int ci = 0; ci < 3; ++ci) {
                    const size_t base = (size_t)ci * No;
                    const float f = (float)sc[ci];
                    inParts(base, base + (size_t)No, m_cancel, [&](size_t begin, size_t end) {
                        for (size_t p = begin; p < end; ++p) out[p] *= f;
                    });
                }
            } else {
                res.warning = addLine(res.warning, tr("Auto colour balance was skipped, because at least one colour has no usable brightness."));
            }
        }

        check();
        progress(frames.size(), frames.size(), tr("Writing"));

        QString baseName = resultName(object);
        if (baseName.isEmpty()) baseName = "stack";

        QDir refDir = PathRules::resultHome(chosenReference, telescope, object);
        const bool sorted = refDir.dirName().compare(QLatin1String("lights"), Qt::CaseInsensitive) == 0 && refDir.cdUp();
        const QString place = sorted ? QStringLiteral("Stacked") : QStringLiteral("stacked");
        QDir outDir(refDir.absoluteFilePath(place));

        const QString method = sigmaClip ? "sigma" : "avg";
        const QString calTag = calibrating ? "_cal" : "";
        const QString drizzleTag = drizzle >= 2.0 ? "_drizzle2x" : drizzle > 1.0 ? "_drizzle1.5x" : "";
        const QString mosaicTag = mosaicRun ? "_mosaic" : cometRun ? "_comet" : "";
        const QString outName =
            QString("Stacked_%1_%2f_%3_%4%5%6%7").arg(baseName).arg(used).arg(method, modeTag, calTag, mosaicTag, drizzleTag);
        QString outPath = outDir.absoluteFilePath(outName + ".fit");
        for (int copy = 2; QFile::exists(outPath); ++copy)
            outPath = outDir.absoluteFilePath(QString("%1_%2.fit").arg(outName).arg(copy));

        QStringList usedPaths;
        for (int i = 0; i < frames.size(); ++i) if (taken[(size_t)i]) usedPaths << frames.at(i);
        const bool halved = FitsScanner::anyField(FitsParser::parseHeader(reference), { "NAXIS1" }, "0").toInt() > W;
        const QByteArray cards = describePhotos(usedPaths, reference, (halved ? 2.0 : 1.0) / drizzle, !mosaicRun, check);
        const bool newFolder = !outDir.exists();
        if (newFolder)
            refDir.mkpath(place);
        const auto tidy = [&] { if (newFolder) refDir.rmdir(place); };
        try {
            if (!writeFloatFits(outPath, Wo, Ho, C, out, object, used, cards, check)) {
                tidy();
                res.error = tr("Could not write the stacked FITS file. Check that the drive is connected and has enough free space.");
                return res;
            }
            if (canceled()) {
                QFile::remove(outPath);
                throw Stopped();
            }
        } catch (const Stopped &) {
            tidy();
            throw;
        }

        res.ok = true;
        res.outputPath = outPath;
        if (newFolder) res.newFolder = outDir.absolutePath();
        res.framesUsed = used;
        res.framesSetAside = setAside;
        return res;
        };
        StackResult failed;
        failed.framesTotal = frames.size();
        try {
            return work();
        } catch (const Stopped &) {
            failed.error = tr("Canceled.");
        } catch (const std::bad_alloc &) {
            failed.error = tr("There is not enough free memory for this picture. Close other programs, turn drizzle off or choose a half-size output.");
        } catch (...) {
            failed.error = tr("Stacking stopped because of an unexpected problem with one of the photos. Check the photos and try again.");
        }
        return failed;
    });

    m_watcher->setFuture(future);
}

void StackingService::onFinished()
{
    StackResult res = m_watcher->future().result();
    const bool stopped = m_cancel.loadAcquire() != 0;
    if (stopped) {
        if (res.ok) QFile::remove(res.outputPath);
        if (!res.newFolder.isEmpty()) QDir().rmdir(res.newFolder);
        res = {};
        res.framesTotal = m_framesTotal;
        res.error = tr("Canceled.");
    }

    m_stacking = false;
    m_stopped = stopped;
    m_framesUsed  = res.framesUsed;
    m_framesTotal = res.framesTotal;
    m_framesSetAside = res.framesSetAside;

    m_lastWarning = res.warning;
    if (res.ok) {
        m_resultPath = res.outputPath;
        m_lastError.clear();
    } else {
        m_resultPath.clear();
        m_lastError = res.error;
    }

    emit stackingChanged();
    emit resultChanged();
    emit finished(res.ok, res.outputPath, res.error);
}
