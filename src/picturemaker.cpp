#include "picturemaker.h"
#include "workers.h"
#include "fitsimageprovider.h"
#include "fitsparser.h"
#include "fitsscanner.h"
#include "fitspixelreader.h"
#include "skyglow.h"
#include "skyplacement.h"

#include <QDateTime>
#include <QFileInfo>
#include <QMutex>
#include <QPoint>
#include <QFileDevice>
#include <QStringList>
#include <QThread>
#include <QtConcurrentMap>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <functional>
#include <cmath>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <vector>

namespace PictureMaker {

namespace {

struct Source {
    QString path;
    QDateTime changed;
    qint64 size = 0;
    int width = 0, height = 0, channels = 0;
    bool topFirst = false;
    std::vector<float> plane[3];
    EmptyBorder border;
    QRect whole;
    std::shared_ptr<const SkyGlow::Cells> cells;
    mutable QMutex fitting;
    mutable QList<std::pair<QByteArray, std::shared_ptr<const SkyGlow::Glow>>> fits;

    int shownRow(int y) const { return topFirst ? y : height - 1 - y; }

    SkyGlow::View view() const
    {
        SkyGlow::View view { width, height, channels, { nullptr, nullptr, nullptr } };
        for (int c = 0; c < channels; ++c) view.plane[c] = &plane[c];
        return view;
    }

    bool empty(size_t p) const { return view().empty(border, int(p % size_t(width)), int(p / size_t(width))); }
};

bool stopped(const QAtomicInt *state) { return state && state->loadRelaxed() == Stopped; }

QMutex keeping;
QAtomicInt unwanted { 0 };
std::shared_ptr<const Source> kept;

QMutex holding;
QString heldPath;
std::shared_ptr<const Source> held;
struct Wanted { int key = 0; QString path; SkyGlow::Settings settings; };
QList<Wanted> remembered;

bool stillThere(const Source &source, const QFileInfo &info)
{
    return source.changed == info.lastModified() && source.size == info.size();
}

std::shared_ptr<const Source> heldFor(const QString &path)
{
    const QMutexLocker lock(&holding);
    if (!held || held->path != path) return {};
    const QFileInfo info(path);
    return !info.exists() || stillThere(*held, info) ? held : nullptr;
}

void inRows(int height, const QAtomicInt *state, const std::function<void(int, int)> &work)
{
    const int parts = std::max(1, QThread::idealThreadCount()) * (state ? 4 : 1);
    QList<int> order(parts);
    std::iota(order.begin(), order.end(), 0);
    QtConcurrent::blockingMap(&Workers::parts(), order, [&](const int &k) {
        if (!stopped(state)) work(int(qint64(height) * k / parts), int(qint64(height) * (k + 1) / parts));
    });
}

float middleOf(std::vector<float> &values)
{
    std::nth_element(values.begin(), values.begin() + values.size() / 2, values.end());
    return values[values.size() / 2];
}

std::shared_ptr<const Source> keepHeld(const std::shared_ptr<const Source> &source)
{
    const QMutexLocker lock(&holding);
    if (source->path == heldPath) held = source;
    return source;
}

std::shared_ptr<const Source> open(const QString &path, const QAtomicInt *state)
{
    if (const auto before = heldFor(path)) return before;
    const QFileInfo info(path);
    while (!keeping.tryLock(50))
        if (stopped(state)) return {};
    const std::lock_guard<QMutex> lock(keeping, std::adopt_lock);
    if (stopped(state)) return {};
    if (kept && kept->path == path && stillThere(*kept, info)) return keepHeld(kept);
    kept.reset();
    unwanted.storeRelaxed(0);
    FitsColorData d = FitsPixelReader::readColor(path, true, true);
    if (stopped(state) || !d.valid || d.width < 2 || d.height < 2) return {};
    auto s = std::make_shared<Source>();
    s->path = path;
    s->changed = info.lastModified();
    s->size = info.size();
    s->width = d.width;
    s->height = d.height;
    const QHash<QString, QVariant> header = FitsParser::parseHeader(path);
    s->topFirst = SkyPlacement::topRowFirst(header);
    s->channels = d.channels == 3 ? 3 : 1;
    if (s->channels == 3) { s->plane[0] = std::move(d.r); s->plane[1] = std::move(d.g); s->plane[2] = std::move(d.b); }
    else s->plane[0] = std::move(d.luma);
    d = {};
    for (int c = 0; c < s->channels; ++c)
        for (float &v : s->plane[c]) if (!std::isfinite(v)) v = 0.0f;
    s->border = EmptyBorder::find(s->width, s->height, s->channels, s->view());
    QImage covered(s->width, s->height, QImage::Format_Grayscale8);
    if (covered.isNull()) return {};
    uchar *const bits = covered.bits();
    const qsizetype stride = covered.bytesPerLine();
    inRows(s->height, state, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < s->width; ++x)
                bits[s->shownRow(y) * stride + x] = s->empty((size_t)y * s->width + x) ? 0 : 255;
    });
    if (stopped(state)) return {};
    s->whole = wholePart(covered);
    if (stopped(state)) return {};
    auto cells = std::make_shared<SkyGlow::Cells>(SkyGlow::measure(s->view(), state, &s->border));
    cells->topFirst = s->topFirst;
    cells->sky = SkyPlacement::read(header, s->width, s->height);
    cells->object = FitsScanner::anyField(header, { "OBJECT" }, "");
    s->cells = cells;
    if (stopped(state)) return {};
    if (!unwanted.loadRelaxed()) kept = s;
    return keepHeld(s);
}

std::shared_ptr<const SkyGlow::Glow> glowOf(const Source &s, const SkyGlow::Settings &settings, const QAtomicInt *state)
{
    const QByteArray wanted = settings.signature();
    while (!s.fitting.tryLock(20))
        if (stopped(state)) return {};
    const std::lock_guard<QMutex> lock(s.fitting, std::adopt_lock);
    for (const auto &[signature, glow] : std::as_const(s.fits)) if (signature == wanted) return glow;
    const auto glow = SkyGlow::fit(*s.cells, settings, state);
    if (!glow) return {};
    if (s.fits.size() >= 6) s.fits.removeFirst();
    s.fits.append({ wanted, glow });
    return glow;
}

SkyGlow::Settings settingsFor(const QString &path, const Look &look)
{
    SkyGlow::Settings settings;
    if (look.glowKey > 0) {
        const QMutexLocker lock(&holding);
        for (const Wanted &one : std::as_const(remembered)) if (one.key == look.glowKey && one.path == path) settings = one.settings;
    }
    settings.mode = look.evenly == 1 ? SkyGlow::Mode::Automatic : look.evenly == 3 ? SkyGlow::Mode::Strong : SkyGlow::Mode::Gentle;
    return settings;
}

double share(double x) { return std::min(1.0, std::max(0.0, x)); }

double curve(double x, double knee) { return std::asinh(x / knee) / std::asinh(1.0 / knee); }

void soften(std::vector<float> &plane, int W, int H, int radius, const QAtomicInt *state)
{
    if (radius <= 0 || stopped(state)) return;
    std::vector<float> next(plane.size());
    inRows(H, state, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            const float *row = plane.data() + (size_t)y * W;
            double sum = 0;
            for (int k = 0; k <= std::min(radius, W - 1); ++k) sum += row[k];
            for (int x = 0; x < W; ++x) {
                next[(size_t)y * W + x] = float(sum / (std::min(x + radius + 1, W) - std::max(0, x - radius)));
                if (x + radius + 1 < W) sum += row[x + radius + 1];
                if (x - radius >= 0) sum -= row[x - radius];
            }
        }
    });
    inRows(H, state, [&](int from, int to) {
        std::vector<double> sum((size_t)W, 0.0);
        for (int y = std::max(0, from - radius); y <= std::min(H - 1, from + radius); ++y)
            for (int x = 0; x < W; ++x) sum[(size_t)x] += next[(size_t)y * W + x];
        for (int y = from; y < to; ++y) {
            const double share = 1.0 / (std::min(y + radius + 1, H) - std::max(0, y - radius));
            for (int x = 0; x < W; ++x) {
                plane[(size_t)y * W + x] = float(sum[(size_t)x] * share);
                if (y + radius + 1 < H) sum[(size_t)x] += next[(size_t)(y + radius + 1) * W + x];
                if (y - radius >= 0) sum[(size_t)x] -= next[(size_t)(y - radius) * W + x];
            }
        }
    });
}

QImage draw(const Source &s, std::vector<float> (&out)[3], const Look &look, bool deep, const QAtomicInt *state)
{
    const int W = s.width, H = s.height;
    for (int c = 0; c < s.channels; ++c) soften(out[c], W, H, look.denoise, state);
    if (stopped(state)) return {};
    const auto tone = [&](double v) {
        if (look.gamma != 1.0) v = std::pow(std::max(0.0, v), 1.0 / look.gamma);
        return share((v - 0.5) * look.contrast + 0.5 + look.brightness);
    };
    const bool colour = s.channels == 3;
    QImage image(W, H, deep ? (colour ? QImage::Format_RGBX64 : QImage::Format_Grayscale16)
                            : (colour ? QImage::Format_RGB32 : QImage::Format_Grayscale8));
    if (image.isNull()) return {};
    uchar *const bits = image.bits();
    const qsizetype stride = image.bytesPerLine();
    inRows(H, state, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            uchar *const line = bits + s.shownRow(y) * stride;
            for (int x = 0; x < W; ++x) {
                const size_t p = (size_t)y * W + x;
                double v[3];
                for (int c = 0; c < s.channels; ++c) v[c] = tone(out[c][p]);
                if (colour && look.saturation != 1.0) {
                    const double light = 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
                    for (double &part : v) part = share(light + (part - light) * look.saturation);
                }
                if (deep && colour) reinterpret_cast<QRgba64 *>(line)[x] = qRgba64(quint16(v[0] * 65535 + 0.5), quint16(v[1] * 65535 + 0.5), quint16(v[2] * 65535 + 0.5), 65535);
                else if (deep) reinterpret_cast<quint16 *>(line)[x] = quint16(v[0] * 65535 + 0.5);
                else if (colour) reinterpret_cast<QRgb *>(line)[x] = qRgb(int(v[0] * 255 + 0.5), int(v[1] * 255 + 0.5), int(v[2] * 255 + 0.5));
                else line[x] = uchar(v[0] * 255 + 0.5);
            }
        }
    });
    return image;
}

QImage plainDeep(const Source &s, const Look &look, const QAtomicInt *state)
{
    const std::optional<Levels> levels = FitsImageProvider::levels(s.path, look);
    if (!levels) return {};
    std::vector<float> out[3];
    const size_t N = (size_t)s.width * s.height;
    for (int c = 0; c < s.channels; ++c) {
        if (stopped(state)) return {};
        const double low = levels->low[c], range = levels->high[c] - low;
        out[c].resize(N);
        inRows(s.height, state, [&](int from, int to) {
            for (size_t p = (size_t)from * s.width; p < (size_t)to * s.width; ++p)
                out[c][p] = !s.border.isEmpty() && s.empty(p) ? 0.0f : (float)curve(share((s.plane[c][p] - low) / range), levels->knee);
        });
    }
    return draw(s, out, look, true, state);
}

QImage evened(const Source &s, const SkyGlow::Glow &glow, const Look &look, bool deep, const QAtomicInt *state)
{
    std::vector<float> out[3];
    for (int c = 0; c < s.channels; ++c) out[c].resize(s.plane[c].size());
    inRows(s.height, state, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < s.width; ++x) {
                const size_t p = (size_t)y * s.width + x;
                const bool empty = s.empty(p);
                for (int c = 0; c < s.channels; ++c) out[c][p] = empty ? 0.0f : (float)glow.without(s.plane[c][p], c, x, y, look.glow);
            }
    });
    if (stopped(state)) return {};
    SkyGlow::View view { s.width, s.height, s.channels, { nullptr, nullptr, nullptr } };
    for (int c = 0; c < s.channels; ++c) view.plane[c] = &out[c];
    if (!deep) return FitsImageProvider::plain(view, s.topFirst, s.path, look);
    const Levels levels = FitsImageProvider::levels(view, look);
    inRows(s.height, state, [&](int from, int to) {
        for (int c = 0; c < s.channels; ++c)
            for (size_t p = (size_t)from * s.width; p < (size_t)to * s.width; ++p)
                out[c][p] = (float)curve(share((out[c][p] - levels.low[c]) / (levels.high[c] - levels.low[c])), levels.knee);
    });
    return draw(s, out, look, true, state);
}

QImage onlyGlow(const Source &s, const SkyGlow::Glow &glow, const QAtomicInt *state)
{
    double reach = 0.0;
    const int step = std::max(1, std::max(s.width, s.height) / 200);
    for (int c = 0; c < s.channels; ++c) {
        reach = std::max(reach, 3.0 * s.cells->noise[c]);
        for (int y = 0; y < s.height; y += step)
            for (int x = 0; x < s.width; x += step) reach = std::max(reach, std::abs(glow.at(c, x, y) - glow.middle[c]));
    }
    std::vector<float> out[3];
    for (int c = 0; c < s.channels; ++c) out[c].resize(s.plane[c].size());
    inRows(s.height, state, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < s.width; ++x) {
                const size_t p = (size_t)y * s.width + x;
                const bool empty = s.empty(p);
                for (int c = 0; c < s.channels; ++c) out[c][p] = empty || reach <= 0.0 ? 0.0f : float(share(0.45 + 0.4 * (glow.at(c, x, y) - glow.middle[c]) / reach));
            }
    });
    return stopped(state) ? QImage() : draw(s, out, Look(), false, state);
}

QImage finished(const Source &s, const SkyGlow::Glow &glow, const Look &look, bool deep, const QAtomicInt *state)
{
    const int W = s.width, H = s.height, C = s.channels;
    const size_t N = (size_t)W * H;
    const double amount = look.evenly == 0 ? 0.0 : look.glow;
    const auto lifted = [&](int c, int x, int y) {
        return glow.without(s.plane[c][(size_t)y * W + x], c, x, y, amount);
    };
    std::vector<std::array<double, 3>> samples;
    std::vector<QPoint> places;
    const double step = std::max(1.0, N / 120000.0);
    for (double at = 0; at < N; at += step) {
        const size_t p = (size_t)at;
        if (s.empty(p)) continue;
        std::array<double, 3> v {};
        for (int c = 0; c < C; ++c) v[(size_t)c] = lifted(c, int(p % W), int(p / W));
        samples.push_back(v);
        places.push_back({ int(p % W), int(p / W) });
    }
    if (samples.size() < 50) {
        std::vector<float> nothing[3];
        for (int c = 0; c < C; ++c) nothing[c].assign(N, 0.0f);
        return draw(s, nothing, look, deep, state);
    }
    if (stopped(state)) return {};
    Level sky[3];
    std::vector<float> list(samples.size());
    for (int c = 0; c < C; ++c) {
        for (size_t k = 0; k < samples.size(); ++k) list[k] = (float)samples[k][(size_t)c];
        sky[c] = skyOf(list);
    }
    double gain[3] = { 1.0, 1.0, 1.0 };
    if (C == 3) {
        for (size_t k = 0; k < samples.size(); ++k) {
            double sum = 0;
            for (int c = 0; c < 3; ++c) sum += samples[k][(size_t)c] - sky[c].middle;
            list[k] = (float)(sum / 3.0);
        }
        std::vector<float> order = list;
        std::sort(order.begin(), order.end());
        const float from = order[size_t(order.size() * 0.995)], to = order[size_t(order.size() * 0.9995)];
        double total[3] = {};
        for (size_t k = 0; k < samples.size(); ++k)
            if (list[k] >= from && list[k] <= to) for (int c = 0; c < 3; ++c) total[c] += samples[k][(size_t)c] - sky[c].middle;
        const double mean = (total[0] + total[1] + total[2]) / 3.0;
        if (total[0] > 0 && total[1] > 0 && total[2] > 0)
            for (int c = 0; c < 3; ++c) gain[c] = std::clamp(mean / total[c], 0.4, 2.5);
    }
    const auto balance = [&](double (&v)[3], int x, int y) {
        for (int c = 0; c < C; ++c) v[c] = (v[c] - sky[c].middle) * gain[c];
        if (C == 3) {
            const double other = 0.5 * (v[0] + v[2]);
            if (v[1] > other) v[1] -= look.green * (v[1] - other) * std::clamp((v[1] - other) / (3.0 * std::max(sky[1].spread, s.cells->grainAt(1, x, y)) * gain[1]) - 0.5, 0.0, 1.0);
        }
        return C == 3 ? (v[0] + v[1] + v[2]) / 3.0 : v[0];
    };
    for (size_t k = 0; k < samples.size(); ++k) {
        double v[3] = { samples[k][0], samples[k][1], samples[k][2] };
        list[k] = (float)balance(v, places[k].x(), places[k].y());
    }
    const Level light = skyOf(list);
    std::sort(list.begin(), list.end());
    const double black = light.middle - 2.0 * light.spread;
    const double white = std::max<double>(list[size_t((list.size() - 1) * 0.9985)], light.middle + 12.0 * light.spread);
    const double knee = kneeFor((light.middle - black) / (white - black), look.sky);

    if (stopped(state)) return {};
    std::vector<float> table(65536);
    for (size_t k = 0; k < table.size(); ++k) table[k] = (float)curve(double(k) / 65535.0, knee);
    std::vector<float> out[3];
    for (int c = 0; c < C; ++c) out[c].resize(N);
    inRows(H, state, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < W; ++x) {
                const size_t p = (size_t)y * W + x;
                if (s.empty(p)) { for (int c = 0; c < C; ++c) out[c][p] = 0.0f; continue; }
                double v[3];
                for (int c = 0; c < C; ++c) v[c] = lifted(c, x, y);
                const double level = balance(v, x, y);
                const double at = share((level - black) / (white - black));
                const double shown = table[size_t(at * 65535.0)];
                if (C == 1) { out[0][p] = (float)shown; continue; }
                double noise = 0;
                for (int c = 0; c < 3; ++c) noise += std::pow(s.cells->grainAt(c, x, y) * gain[c], 2);
                noise = std::max(light.spread, std::sqrt(noise) / 3.0);
                const double over = std::max(0.0, level - light.middle);
                const double trust = over / (over + 2.0 * noise) * (1.0 - 0.6 * std::pow(shown, 4));
                const double part = 1.4 * trust * shown / std::max(1e-9, level - black);
                for (int c = 0; c < 3; ++c) out[c][p] = (float)share(shown + part * (v[c] - level));
            }
    });
    return draw(s, out, look, deep, state);
}

}

Level skyOf(std::vector<float> values)
{
    Level l;
    for (int round = 0; round < 8 && values.size() > 50; ++round) {
        l.middle = middleOf(values);
        std::vector<float> below;
        for (float v : values) if (v <= l.middle) below.push_back((float)l.middle - v);
        l.spread = std::max(1e-9, 1.4826 * middleOf(below));
        const size_t before = values.size();
        values.erase(std::remove_if(values.begin(), values.end(), [&](float v) { return v > l.middle + 2.0 * l.spread; }), values.end());
        if (values.size() == before) break;
    }
    return l;
}

double kneeFor(double x, double wanted)
{
    double low = std::log(1e-5), high = std::log(10.0);
    for (int k = 0; k < 60; ++k) {
        const double middle = 0.5 * (low + high);
        if (curve(x, std::exp(middle)) > wanted) low = middle; else high = middle;
    }
    return std::exp(0.5 * (low + high));
}

Look Look::from(const QString &query)
{
    Look look;
    for (const QString &part : query.split(QLatin1Char('&'))) {
        const qsizetype eq = part.indexOf(QLatin1Char('='));
        if (eq < 0) continue;
        const QString key = part.left(eq);
        const double v = part.mid(eq + 1).toDouble();
        if (std::isnan(v)) continue;
        if      (key == "auto") look.automatic = v > 0.0;
        else if (key == "a")  look.stretch    = std::clamp(v, 0.001, 10.0);
        else if (key == "p")  look.clip       = std::clamp(v, 50.0, 99.99);
        else if (key == "d")  look.denoise    = int(std::clamp(v, 0.0, 10.0));
        else if (key == "b")  look.brightness = std::clamp(v, -1.0, 1.0);
        else if (key == "c")  look.contrast   = std::clamp(v, 0.1, 4.0);
        else if (key == "g")  look.gamma      = std::clamp(v, 0.1, 5.0);
        else if (key == "s")  look.saturation = std::clamp(v, 0.0, 3.0);
        else if (key == "f")  look.finish     = v > 0.0;
        else if (key == "fg") look.glow       = std::clamp(v, 0.0, 1.0);
        else if (key == "fn") look.green      = std::clamp(v, 0.0, 1.0);
        else if (key == "fs") look.sky        = std::clamp(v, 0.02, 0.4);
        else if (key == "t")  look.trim       = v > 0.0;
        else if (key == "tm") look.trimMore   = std::clamp(v, 0.0, 0.3);
        else if (key == "gl") look.evenly     = int(std::clamp(v, 0.0, 3.0));
        else if (key == "gv") look.glowOnly   = v > 0.0;
        else if (key == "gk") look.glowKey    = int(std::clamp(v, 0.0, 2e9));
    }
    return look;
}

QImage make(const QString &path, const Look &look, bool deep, const QAtomicInt *state, QRectF *shown)
{
    if (shown) *shown = QRectF(0, 0, 1, 1);
    const bool photo = path.endsWith(QLatin1String(".jpg"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".jpeg"), Qt::CaseInsensitive);
    const bool even = look.evenly > 0, anyGlow = even || look.glowOnly;
    if (photo || (!look.finish && !look.trim && !deep && !anyGlow)) return FitsImageProvider::plain(path, look);
    const std::shared_ptr<const Source> source = open(path, state);
    if (!source) return {};
    std::shared_ptr<const SkyGlow::Glow> glow;
    if (look.finish || anyGlow) {
        glow = glowOf(*source, settingsFor(path, look), state);
        if (!glow || stopped(state)) return {};
    }
    QImage image = look.glowOnly ? onlyGlow(*source, *glow, state)
                 : look.finish ? finished(*source, *glow, look, deep, state)
                 : even ? evened(*source, *glow, look, deep, state) : deep ? plainDeep(*source, look, state) : FitsImageProvider::plain(path, look);
    if (stopped(state)) return {};
    if (!look.trim || image.isNull()) return image;
    QRect part = source->whole;
    const int more = int(look.trimMore * std::min(part.width(), part.height()));
    part.adjust(more, more, -more, -more);
    if (part.width() <= 8 || part.height() <= 8 || part == image.rect()) return image;
    if (shown) *shown = QRectF(double(part.x()) / image.width(), double(part.y()) / image.height(),
                               double(part.width()) / image.width(), double(part.height()) / image.height());
    return image.copy(part);
}

QRect wholePart(const QImage &covered)
{
    const int W = covered.width(), H = covered.height();
    const int size = std::max(1, std::max(W, H) / 800);
    const int across = W / size, down = H / size;
    if (across < 1 || down < 1) return covered.rect();
    std::vector<int> tall((size_t)across, 0);
    qint64 best = 0;
    QRect found;
    for (int gy = 0; gy < down; ++gy) {
        for (int gx = 0; gx < across; ++gx) {
            int holes = 0;
            for (int y = gy * size; y < (gy + 1) * size; ++y) {
                const uchar *line = covered.constScanLine(y);
                for (int x = gx * size; x < (gx + 1) * size; ++x) holes += line[x] == 0;
            }
            tall[(size_t)gx] = holes * 10 > size * size ? 0 : tall[(size_t)gx] + 1;
        }
        std::vector<int> open;
        for (int gx = 0; gx <= across; ++gx) {
            const int now = gx < across ? tall[(size_t)gx] : 0;
            while (!open.empty() && tall[(size_t)open.back()] >= now) {
                const int high = tall[(size_t)open.back()];
                open.pop_back();
                const int left = open.empty() ? 0 : open.back() + 1;
                const qint64 area = qint64(high) * (gx - left);
                if (area > best) { best = area; found = QRect(left, gy - high + 1, gx - left, high); }
            }
            open.push_back(gx);
        }
    }
    if (best == 0) return covered.rect();
    QRect part(found.x() * size, found.y() * size, found.width() * size, found.height() * size);
    if (found.right() == across - 1) part.setRight(W - 1);
    if (found.bottom() == down - 1) part.setBottom(H - 1);
    return part;
}

bool writeTiff(QFileDevice &file, const QImage &picture, const QAtomicInt *state)
{
    const bool colour = !picture.isGrayscale() || picture.format() == QImage::Format_RGBX64;
    const QImage image = picture.convertToFormat(colour ? QImage::Format_RGBX64 : QImage::Format_Grayscale16);
    if (image.isNull()) return false;
    const quint32 W = quint32(image.width()), H = quint32(image.height()), channels = colour ? 3 : 1;
    const quint64 bytes = quint64(W) * H * channels * 2;
    if (bytes > 4000000000ULL) return false;

    QByteArray head;
    const auto two = [&head](quint16 v) { v = qToLittleEndian(v); head.append(reinterpret_cast<const char *>(&v), 2); };
    const auto four = [&head](quint32 v) { v = qToLittleEndian(v); head.append(reinterpret_cast<const char *>(&v), 4); };
    constexpr quint16 kEntries = 12;
    constexpr quint32 kExtra = 8 + 2 + kEntries * 12 + 4, kPixels = kExtra + 24;
    const auto entry = [&](quint16 tag, quint16 type, quint32 count, quint32 v) {
        two(tag); two(type); four(count);
        if (type == 3 && count == 1) { two(quint16(v)); two(0); } else four(v);
    };
    head += "II";
    two(42); four(8);
    two(kEntries);
    entry(256, 4, 1, W);
    entry(257, 4, 1, H);
    if (colour) entry(258, 3, 3, kExtra); else entry(258, 3, 1, 16);
    entry(259, 3, 1, 1);
    entry(262, 3, 1, colour ? 2 : 1);
    entry(273, 4, 1, kPixels);
    entry(277, 3, 1, channels);
    entry(278, 4, 1, H);
    entry(279, 4, 1, quint32(bytes));
    entry(282, 5, 1, kExtra + 8);
    entry(283, 5, 1, kExtra + 16);
    entry(296, 3, 1, 2);
    four(0);
    two(16); two(16); two(16); two(0);
    four(72); four(1); four(72); four(1);
    if (file.write(head) != head.size()) return false;

    QByteArray row(qsizetype(W) * channels * 2, Qt::Uninitialized);
    for (quint32 y = 0; y < H; ++y) {
        if (stopped(state)) return false;
        const quint16 *from = reinterpret_cast<const quint16 *>(image.constScanLine(int(y)));
        char *to = row.data();
        for (quint32 x = 0; x < W; ++x)
            for (quint32 c = 0; c < channels; ++c, to += 2) {
                const quint16 v = colour ? (c == 0 ? reinterpret_cast<const QRgba64 *>(from)[x].red()
                                          : c == 1 ? reinterpret_cast<const QRgba64 *>(from)[x].green()
                                                   : reinterpret_cast<const QRgba64 *>(from)[x].blue()) : from[x];
                qToLittleEndian(v, to);
            }
        if (file.write(row) != row.size()) return false;
    }
    return true;
}

void forget()
{
    unwanted.storeRelaxed(1);
    if (!keeping.tryLock()) return;
    kept.reset();
    keeping.unlock();
}

void hold(const QString &path)
{
    const QMutexLocker lock(&holding);
    if (heldPath == path) return;
    heldPath = path;
    held.reset();
}

void remember(int key, const QString &path, const SkyGlow::Settings &settings)
{
    const QMutexLocker lock(&holding);
    while (remembered.size() >= 40) remembered.removeFirst();
    remembered.append({ key, path, settings });
}

Sky skyIn(const QString &path, const SkyGlow::Settings &settings, const QAtomicInt *state)
{
    const std::shared_ptr<const Source> source = open(path, state);
    if (!source) return {};
    return { source->cells, glowOf(*source, settings, state) };
}

Flat flat(const QString &path, const SkyGlow::Settings &settings, bool onlyGlow, const QAtomicInt *state)
{
    const std::shared_ptr<const Source> source = open(path, state);
    const auto glow = source ? glowOf(*source, settings, state) : nullptr;
    if (!glow) return {};
    const Source &s = *source;
    Flat out { s.width, s.height, s.channels, {} };
    for (int c = 0; c < s.channels; ++c) out.plane[c].resize(s.plane[c].size());
    inRows(s.height, state, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < s.width; ++x) {
                const size_t p = (size_t)y * s.width + x;
                const bool empty = s.empty(p);
                for (int c = 0; c < s.channels; ++c)
                    out.plane[c][p] = empty ? (onlyGlow ? 0.0f : s.plane[c][p]) : onlyGlow ? (float)glow->at(c, x, y) : (float)glow->without(s.plane[c][p], c, x, y, settings.amount);
            }
    });
    return stopped(state) ? Flat() : out;
}

bool isHeld(const QString &path) { return heldFor(path) != nullptr; }

}
