#include "emptyborder.h"
#include "fitsimageprovider.h"
#include "picturemaker.h"
#include "skyglow.h"
#include "skyglowstore.h"
#include "syntheticfits.h"

#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTransform>
#include <QtMath>
#include <QtTest>
#include <cmath>
#include <functional>
#include <random>
#include <thread>

using namespace SkyGlow;
using PictureMaker::Look;

namespace {

using Shape = std::function<double(double, double, int)>;

double corner(double u, double v) { return std::exp(-(std::pow((u - 1.1) / 1.1, 2) + std::pow((v - 1.05) / 0.75, 2))); }

const Shape kNone = [](double, double, int) { return 0.0; };
const Shape kSlope = [](double u, double v, int c) { return (c == 0 ? 12.0 : c == 1 ? 8.0 : 5.0) * 0.25 * (u + v); };
const Shape kCorner = [](double u, double v, int c) { return (c == 0 ? 12.0 : c == 1 ? 8.0 : 5.0) * corner(u, v); };
const Shape kColours = [](double u, double v, int c) { return c == 0 ? 12.0 * corner(u, v) : c == 1 ? 3.0 * u : 8.0 * corner(-u, v); };

class Chance
{
public:
    explicit Chance(quint32 seed) : m_random(seed) {}
    double even() { return m_random() / 4294967296.0; }
    double grain(double width)
    {
        const double size = std::sqrt(-2.0 * std::log((m_random() + 1.0) / 4294967297.0));
        return width * size * std::cos(2.0 * M_PI * even());
    }

private:
    std::mt19937 m_random;
};

struct Night {
    int width = 540, height = 960, channels = 3;
    std::vector<float> plane[3];
    std::vector<float> object;
    double noise = 5.0;

    View view() const { return { width, height, channels, { &plane[0], &plane[1], &plane[2] } }; }
};

Night night(const Shape &glow, double radius = 0.0, double light = 0.0, double cx = 0.0, double cy = 0.0, int channels = 3, int width = 540, int height = 960, bool whole = true, quint32 seed = 11)
{
    Night n;
    n.width = width; n.height = height; n.channels = channels;
    Chance chance(seed);
    const size_t count = size_t(width) * height;
    n.object.assign(count, 0.0f);
    std::vector<float> stars(count, 0.0f);
    for (int k = 0; k < width * height / 700; ++k) {
        const int sx = int(chance.even() * width), sy = int(chance.even() * height);
        const double power = 3.0 * n.noise * std::min(400.0, 1.0 + 1.0 / std::pow(chance.even() + 1e-3, 0.9));
        for (int y = std::max(0, sy - 5); y < std::min(height, sy + 6); ++y)
            for (int x = std::max(0, sx - 5); x < std::min(width, sx + 6); ++x)
                stars[size_t(y) * width + x] += float(power * std::exp(-((x - sx) * (x - sx) + (y - sy) * (y - sy)) / 4.0));
    }
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const double u = 2.0 * (x + 0.5) / width - 1.0, v = 2.0 * (y + 0.5) / height - 1.0;
            if (radius > 0.0) n.object[size_t(y) * width + x] = float(light * n.noise * std::exp(-3.2 * std::hypot(u - cx, (v - cy) * height / width) / radius));
        }
    for (int c = 0; c < channels; ++c) {
        n.plane[c].resize(count);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const size_t p = size_t(y) * width + x;
                const double u = 2.0 * (x + 0.5) / width - 1.0, v = 2.0 * (y + 0.5) / height - 1.0;
                const double value = 1000.0 + n.noise * glow(u, v, c) + n.object[p] + stars[p] + chance.grain(n.noise);
                n.plane[c][p] = float(whole ? std::round(value) : value);
            }
    }
    return n;
}

struct Score { double left = 0.0, lost = 0.0; };

Score score(const Night &n, const Glow &found, const Shape &truth)
{
    Score out;
    double lost = 0.0, all = 0.0;
    for (int c = 0; c < n.channels; ++c) {
        std::vector<double> off;
        std::vector<std::pair<double, double>> on;
        for (int y = 6; y < n.height; y += 12)
            for (int x = 6; x < n.width; x += 12) {
                const double u = 2.0 * (x + 0.5) / n.width - 1.0, v = 2.0 * (y + 0.5) / n.height - 1.0;
                const double miss = found.at(c, x, y) / n.noise - truth(u, v, c), light = n.object[size_t(y) * n.width + x] / n.noise;
                if (light < 0.15) off.push_back(miss); else if (light > 0.3) on.push_back({ miss, light });
            }
        std::nth_element(off.begin(), off.begin() + off.size() / 2, off.end());
        const double middle = off[off.size() / 2];
        for (double &v : off) v = std::abs(v - middle);
        std::sort(off.begin(), off.end());
        out.left = std::max(out.left, off[off.size() * 95 / 100]);
        for (const auto &[miss, light] : on) { lost += miss - middle; all += light; }
    }
    out.lost = all > 0.0 ? 100.0 * lost / all : 0.0;
    return out;
}

std::shared_ptr<const Glow> fitted(const Cells &cells, Mode mode)
{
    Settings s;
    s.mode = mode;
    return fit(cells, s);
}

QByteArray skyCards(double ra, double dec, double arcsec, int width, int height, bool topFirst, const QString &object)
{
    using namespace SyntheticFits;
    const double d = arcsec / 3600.0;
    return numberCard("CRVAL1", QString::number(ra, 'f', 6)) + numberCard("CRVAL2", QString::number(dec, 'f', 6))
         + numberCard("CRPIX1", QString::number((width + 1) / 2.0)) + numberCard("CRPIX2", QString::number((height + 1) / 2.0))
         + numberCard("CD1_1", QString::number(-d, 'g', 10)) + numberCard("CD1_2", "0") + numberCard("CD2_1", "0")
         + numberCard("CD2_2", QString::number(topFirst ? -d : d, 'g', 10)) + textCard("OBJECT", object)
         + textCard("ROWORDER", topFirst ? "TOP-DOWN" : "BOTTOM-UP");
}

bool save(const QString &path, const Night &n, const QByteArray &cards = {}, bool upsideDown = false)
{
    using namespace SyntheticFits;
    QByteArray h = numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", n.channels == 3 ? "3" : "2")
                 + numberCard("NAXIS1", QString::number(n.width)) + numberCard("NAXIS2", QString::number(n.height));
    if (n.channels == 3) h += numberCard("NAXIS3", "3");
    h += cards + card("END");
    padToBlock(h, ' ');
    QByteArray data;
    data.reserve(qsizetype(n.width) * n.height * n.channels * 4 + 2880);
    std::vector<char> row(size_t(n.width) * 4);
    for (int c = 0; c < n.channels; ++c)
        for (int y = 0; y < n.height; ++y) {
            qToBigEndian<float>(n.plane[c].data() + size_t(upsideDown ? n.height - 1 - y : y) * n.width, n.width, row.data());
            data.append(row.data(), qsizetype(row.size()));
        }
    padToBlock(data, '\0');
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(h + data) == h.size() + data.size();
}

using Inside = std::function<bool(int, int)>;

Night framed(Night n, const Inside &inside, const std::array<float, 3> &value)
{
    for (int c = 0; c < n.channels; ++c)
        for (int y = 0; y < n.height; ++y)
            for (int x = 0; x < n.width; ++x) if (!inside(x, y)) n.plane[c][size_t(y) * n.width + x] = value[size_t(c)];
    return n;
}

EmptyBorder borderOf(const Night &n)
{
    return EmptyBorder::find(n.width, n.height, n.channels, [&](int c, qint64 at) { return n.plane[c][size_t(at)]; });
}

int farthest(const QImage &a, const QImage &b)
{
    if (a.size() != b.size()) return 999;
    int worst = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            worst = std::max({ worst, std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q)) });
        }
    return worst;
}

}

class TestSkyGlow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_skyglow");
        cleanupTestCase();
    }

    void cleanupTestCase()
    {
        PictureMaker::hold({});
        PictureMaker::forget();
        QVERIFY(SkyGlowStore::resultsFolder().contains("tst_skyglow") && SkyGlowStore::settingsFolder().contains("tst_skyglow"));
        QDir(SkyGlowStore::resultsFolder()).removeRecursively();
        QDir(SkyGlowStore::settingsFolder()).removeRecursively();
    }

    void removesGlow_data()
    {
        QTest::addColumn<int>("shape");
        QTest::addColumn<int>("channels");
        QTest::addColumn<double>("most");
        QTest::newRow("no glow") << 0 << 3 << 0.3;
        QTest::newRow("slope") << 1 << 3 << 0.3;
        QTest::newRow("corner") << 2 << 3 << 1.2;
        QTest::newRow("different per colour") << 3 << 3 << 1.3;
        QTest::newRow("one colour") << 2 << 1 << 1.2;
    }

    void removesGlow()
    {
        QFETCH(int, shape); QFETCH(int, channels); QFETCH(double, most);
        const Shape &truth = shape == 0 ? kNone : shape == 1 ? kSlope : shape == 2 ? kCorner : kColours;
        for (const bool whole : { true, false }) {
            const Night n = night(truth, 0.0, 0.0, 0.0, 0.0, channels, 540, 960, whole);
            const Cells cells = measure(n.view());
            QVERIFY(cells.usable());
            const auto strong = fitted(cells, Mode::Strong), gentle = fitted(cells, Mode::Gentle);
            const Score s = score(n, *strong, truth), g = score(n, *gentle, truth);
            QVERIFY2(s.left < most, qPrintable(QString("strong leaves %1, gentle %2").arg(s.left).arg(g.left)));
            if (shape >= 2) QVERIFY2(g.left > 2.5 * s.left, qPrintable(QString("strong leaves %1, gentle %2").arg(s.left).arg(g.left)));
            else QVERIFY2(g.left < 0.3, qPrintable(QString::number(g.left)));
        }
    }

    void keepsTheObject_data()
    {
        QTest::addColumn<double>("radius");
        QTest::addColumn<int>("shape");
        QTest::addColumn<double>("most");
        QTest::newRow("small, no glow") << 0.28 << 0 << 12.0;
        QTest::newRow("small, corner") << 0.28 << 2 << 12.0;
        QTest::newRow("large, no glow") << 0.9 << 0 << 35.0;
        QTest::newRow("large, corner") << 0.9 << 2 << 35.0;
    }

    void keepsTheObject()
    {
        QFETCH(double, radius); QFETCH(int, shape); QFETCH(double, most);
        const Shape &truth = shape ? kCorner : kNone;
        Settings known;
        known.mode = Mode::Strong;
        known.areas.push_back({ -1, 0.5, 0.5, radius * 0.625, {}, {} });
        double lost = 0.0;
        QStringList each;
        for (const quint32 seed : { 11, 12, 13, 14 }) {
            const Night n = night(truth, radius, 14.0, 0.0, 0.0, 3, 540, 960, true, seed);
            const Score s = score(n, *fit(measure(n.view()), known), truth);
            lost += s.lost / 4.0;
            each << QString::number(s.lost);
        }
        QVERIFY2(std::abs(lost) < most, qPrintable(QString("%1 percent lost, each %2").arg(lost).arg(each.join(' '))));
    }

    void staysCalmAtProtectedEdges()
    {
        const Night n = night(kSlope, 0.7, 20.0, 1.0, 1.0);
        const Cells cells = measure(n.view());
        Settings s;
        s.mode = Mode::Strong;
        s.areas.push_back({ -1, 1.0, 0.0, 0.7, {}, {} });
        s.areas.push_back({ -2, 0.0, 0.0, 0.0, { { 0.0, 0.6 }, { 0.4, 0.6 }, { 0.4, 1.0 }, { 0.0, 1.0 } }, {} });
        const auto glow = fit(cells, s);
        QCOMPARE(glow->areas.size(), size_t(2));
        QVERIFY(glow->areas[0].own);
        double worst = 0.0;
        for (int c = 0; c < 3; ++c)
            for (int y = 0; y < n.height; y += 7)
                for (int x = 0; x < n.width; x += 7)
                    worst = std::max(worst, std::abs((glow->at(c, x, y) - glow->middle[c]) / n.noise - kSlope(2.0 * (x + 0.5) / n.width - 1.0, 2.0 * (y + 0.5) / n.height - 1.0, c)));
        QVERIFY2(worst < 2.0, qPrintable(QString::number(worst)));
        for (const Spot &spot : glow->points) QVERIFY(spot.place.x > 0.4 || spot.place.y < 0.6);
    }

    void blackBordersStayOut()
    {
        Night n = night(kCorner);
        for (int c = 0; c < 3; ++c)
            for (int y = 0; y < n.height; ++y)
                for (int x = 0; x < n.width; ++x) if (x < 60 || (y > 700 && x > 400)) n.plane[c][size_t(y) * n.width + x] = 0.0f;
        const Cells cells = measure(n.view());
        QVERIFY(!cells.good[0]);
        const auto glow = fitted(cells, Mode::Strong);
        for (int c = 0; c < 3; ++c) QVERIFY(glow->middle[c] > 900.0 && glow->middle[c] < 1100.0);
        QTemporaryDir dir;
        const QString path = dir.filePath("border.fit");
        QVERIFY(save(path, n));
        for (const char *look : { "gl=3", "gl=3&auto=1", "f=1&gl=3", "gl=3&gv=1" }) {
            const QImage image = PictureMaker::make(path, Look::from(look));
            QCOMPARE(image.size(), QSize(540, 960));
            QCOMPARE(qGray(image.pixel(20, 480)), 0);
            QVERIFY2(qGray(image.pixel(200, 480)) > 0, look);
        }
    }

    void constantBordersCountAsEmpty_data()
    {
        QTest::addColumn<int>("shape");
        QTest::addColumn<int>("channels");
        QTest::newRow("wide") << 0 << 3;
        QTest::newRow("narrow") << 1 << 3;
        QTest::newRow("slanted") << 2 << 3;
        QTest::newRow("wide, one colour") << 0 << 1;
        QTest::newRow("narrow, one colour") << 1 << 1;
    }

    void constantBordersCountAsEmpty()
    {
        QFETCH(int, shape); QFETCH(int, channels);
        const QRect whole = shape == 0 ? QRect(48, 52, 444, 856) : QRect(10, 10, 520, 940);
        const Inside inside = [&](int x, int y) {
            return shape == 2 ? x + y / 5 > 150 && x + y / 5 < 560 && y - x / 5 > 20 && y - x / 5 < 850 : whole.contains(x, y);
        };
        const Night open = night(kCorner, 0.3, 12.0, 0.0, 0.0, channels);
        const Night zero = framed(open, inside, { 0.0f, 0.0f, 0.0f });
        double share = 0.0;
        for (const float v : zero.plane[0]) share += v == 0.0f;
        share /= double(zero.plane[0].size());
        QVERIFY2(shape == 0 ? share > 0.25 && share < 0.3 : shape == 1 ? share > 0.05 && share < 0.07 : share > 0.2, qPrintable(QString::number(share)));

        QTemporaryDir dir;
        const QString plain = dir.filePath("zero.fit"), path = dir.filePath("constant.fit");
        QVERIFY(save(plain, zero));
        for (const std::array<float, 3> &value : { std::array<float, 3> { 3.5f, 6.4f, -0.007f }, { 990.5f, 1004.5f, 996.5f } }) {
            const Night constant = framed(open, inside, value);
            QVERIFY(!borderOf(constant).isEmpty());
            QVERIFY(save(path, constant));
            PictureMaker::forget();

            const Cells a = measure(zero.view()), b = measure(constant.view());
            QCOMPARE(b.good, a.good);
            for (int c = 0; c < channels; ++c) QCOMPARE(b.middle[c], a.middle[c]);

            for (const char *look : { "auto=1", "a=0.1&p=99", "f=1", "f=1&gl=3", "f=1&gl=0", "gl=1", "gl=2&auto=1", "gl=3", "gl=3&gv=1", "auto=1&t=1", "f=1&t=1", "gl=3&t=1" })
                for (const bool deep : { false, true }) {
                    if (deep && value[0] > 100.0f) continue;
                    const QImage wanted = PictureMaker::make(plain, Look::from(look), deep), shown = PictureMaker::make(path, Look::from(look), deep);
                    QCOMPARE(shown.size(), wanted.size());
                    QVERIFY2(farthest(shown, wanted) == 0, qPrintable(QString("%1 deep %2 value %3: %4 apart").arg(look).arg(deep).arg(value[0]).arg(farthest(shown, wanted))));
                    if (QByteArray(look).contains("t=1")) {
                        if (shape != 2) QVERIFY(shown.width() >= whole.width() - 2 && shown.width() <= whole.width() + 2 && shown.height() >= whole.height() - 2 && shown.height() <= whole.height() + 2);
                        else QVERIFY(shown.width() < 540 && shown.height() < 960);
                    } else {
                        QCOMPARE(qGray(shown.pixel(2, 2)), 0);
                        QVERIFY(qGray(shown.pixel(270, 480)) > 0);
                    }
                }

            for (const Mode mode : { Mode::Automatic, Mode::Gentle, Mode::Strong }) {
                Settings settings;
                settings.mode = mode;
                const auto before = PictureMaker::skyIn(plain, settings), now = PictureMaker::skyIn(path, settings);
                QCOMPARE(int(now.glow->chosen), int(before.glow->chosen));
                QCOMPARE(int(now.glow->reason), int(before.glow->reason));
                QCOMPARE(int(now.glow->warning), int(before.glow->warning));
                const PictureMaker::Flat saved = PictureMaker::flat(path, settings, false), wanted = PictureMaker::flat(plain, settings, false);
                const PictureMaker::Flat glow = PictureMaker::flat(path, settings, true);
                for (int c = 0; c < channels; ++c)
                    for (int y = 0; y < open.height; ++y)
                        for (int x = 0; x < open.width; ++x) {
                            const size_t p = size_t(y) * open.width + x;
                            if (inside(x, y) ? saved.plane[c][p] == wanted.plane[c][p] : saved.plane[c][p] == value[size_t(c)] && glow.plane[c][p] == 0.0f) continue;
                            QFAIL(qPrintable(QString("saved %1 at %2, %3").arg(saved.plane[c][p]).arg(x).arg(y)));
                        }
            }
        }
    }

    void realSkyIsNotABorder()
    {
        for (const int channels : { 1, 3 }) {
            const Night open = night(kSlope, 0.0, 0.0, 0.0, 0.0, channels);
            const auto changed = [&](const std::function<float(float)> &how) {
                Night n = open;
                for (int c = 0; c < channels; ++c) for (float &v : n.plane[c]) v = how(v);
                return n;
            };
            QVERIFY(borderOf(open).isEmpty());
            for (const float black : { 990.0f, 1000.0f, 1005.0f, 1010.0f, 1015.0f, 1025.0f })
                QVERIFY2(borderOf(changed([&](float v) { return std::max(v, black); })).isEmpty(), qPrintable(QString::number(black)));
            for (const float coarse : { 5.0f, 20.0f, 60.0f, 200.0f })
                QVERIFY2(borderOf(changed([&](float v) { return std::round(v / coarse) * coarse; })).isEmpty(), qPrintable(QString::number(coarse)));
            QVERIFY(borderOf(changed([](float) { return 500.0f; })).isEmpty());
            if (channels == 1) QVERIFY(borderOf(framed(open, [](int x, int y) { return QRect(10, 10, 520, 940).contains(x, y); }, { 1000.0f, 0.0f, 0.0f })).isEmpty());
            QVERIFY(borderOf(framed(open, [](int x, int y) { return std::hypot(x, y - 300) > 40; }, { 65535.0f, 65535.0f, 65535.0f })).isEmpty());
        }
    }

    void oldAddressesLookTheSame()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("same.fit");
        QVERIFY(save(path, night(kColours, 0.3, 12.0)));
        for (const bool deep : { false, true }) {
            QCOMPARE(PictureMaker::make(path, Look::from("f=1&gl=2"), deep), PictureMaker::make(path, Look::from("f=1"), deep));
            QCOMPARE(PictureMaker::make(path, Look::from("f=1&gl=2&fg=0.4&fs=0.2"), deep), PictureMaker::make(path, Look::from("f=1&fg=0.4&fs=0.2"), deep));
            QCOMPARE(PictureMaker::make(path, Look::from("f=1&gl=0"), deep), PictureMaker::make(path, Look::from("f=1&fg=0"), deep));
            QCOMPARE(PictureMaker::make(path, Look::from("auto=1&gl=0"), deep), PictureMaker::make(path, Look::from("auto=1"), deep));
        }
        QCOMPARE(PictureMaker::make(path, Look::from("auto=1&gl=3&fg=0")), PictureMaker::make(path, Look::from("auto=1")));
        QVERIFY(PictureMaker::make(path, Look::from("f=1&gl=3")) != PictureMaker::make(path, Look::from("f=1")));
        QVERIFY(PictureMaker::make(path, Look::from("gl=3")) != PictureMaker::make(path, Look::from("gl=2")));
        QVERIFY(!PictureMaker::make(path, Look::from("gl=3"), true).isNull());
    }

    void choosesByItself_data()
    {
        QTest::addColumn<double>("ra");
        QTest::addColumn<double>("dec");
        QTest::addColumn<QString>("object");
        QTest::addColumn<int>("reason");
        QTest::newRow("no place") << -1.0 << 0.0 << "M 51" << int(Reason::NoPlace);
        QTest::newRow("M 51") << 202.47 << 47.2 << "M 51" << int(Reason::EnoughSky);
        QTest::newRow("M 31") << 10.68 << 41.27 << "M 31" << int(Reason::BigGalaxy);
    }

    void choosesByItself()
    {
        QFETCH(double, ra); QFETCH(double, dec); QFETCH(QString, object); QFETCH(int, reason);
        QTemporaryDir dir;
        const QString path = dir.filePath("auto.fit");
        const Night n = night(kCorner, 0.25, 12.0);
        QVERIFY(save(path, n, ra < 0 ? QByteArray() : skyCards(ra, dec, 5.0, n.width, n.height, true, object)));
        Settings s;
        s.mode = Mode::Automatic;
        const auto sky = PictureMaker::skyIn(path, s);
        QVERIFY(sky.glow);
        QCOMPARE(int(sky.glow->reason), reason);
        QCOMPARE(int(sky.glow->chosen), int(reason == int(Reason::EnoughSky) ? Mode::Strong : Mode::Gentle));
        s.mode = Mode::Strong;
        const auto asked = PictureMaker::skyIn(path, s);
        QCOMPARE(int(asked.glow->chosen), int(Mode::Strong));
        QCOMPARE(int(asked.glow->warning), int(reason == int(Reason::BigGalaxy) ? Warning::TakesObject : Warning::None));
        QCOMPARE(asked.glow->areas.empty(), ra < 0);
    }

    void widePatchyNebulaGetsTheGentleWay()
    {
        const Shape cloud = [](double u, double v, int c) {
            return (c == 0 ? 3.0 : 1.0) * std::max(0.0, std::sin(9.0 * u + 2.0) * std::sin(13.0 * v) + 0.6 * std::sin(21.0 * u * v + 1.0)) ;
        };
        const Night n = night(cloud);
        Cells cells = measure(n.view());
        cells.sky.ok = true;
        cells.sky.ra = 305.0; cells.sky.dec = 40.0;
        cells.sky.x = 270; cells.sky.y = 480;
        cells.sky.cd[0][0] = -0.0001; cells.sky.cd[1][1] = 0.0001;
        QCOMPARE(int(fitted(cells, Mode::Automatic)->reason), int(Reason::Nebula));
        cells.sky.ra = 192.0; cells.sky.dec = 27.0;
        QCOMPARE(int(fitted(cells, Mode::Automatic)->reason), int(Reason::EnoughSky));
    }

    void rowOrderDoesNotMatter()
    {
        QTemporaryDir dir;
        const QString down = dir.filePath("down.fit"), up = dir.filePath("up.fit");
        const Night n = night(kCorner, 0.3, 12.0, -0.3, -0.4);
        QVERIFY(save(down, n, skyCards(148.9, 69.1, 6.0, n.width, n.height, true, "M 81")));
        QVERIFY(save(up, n, skyCards(148.9, 69.1, 6.0, n.width, n.height, false, "M 81"), true));
        Settings s;
        s.mode = Mode::Strong;
        s.areas.push_back({ -1, 0.35, 0.3, 0.15, {}, {} });
        s.points.push_back({ -5, 0.9, 0.95 });
        PictureMaker::remember(501, down, s);
        PictureMaker::remember(502, up, s);
        const auto a = PictureMaker::skyIn(down, s), b = PictureMaker::skyIn(up, s);
        QVERIFY(a.cells->topFirst && !b.cells->topFirst);
        QCOMPARE(a.glow->areas.size(), b.glow->areas.size());
        QVERIFY(a.glow->areas.size() > 1);
        for (size_t k = 0; k < a.glow->areas.size(); ++k) {
            QVERIFY(std::abs(a.glow->areas[k].place.x - b.glow->areas[k].place.x) < 0.003);
            QVERIFY(std::abs(a.glow->areas[k].place.y - b.glow->areas[k].place.y) < 0.003);
        }
        for (const auto &sky : { a, b }) {
            const Spot &own = sky.glow->points.back();
            QVERIFY(own.own && own.used && own.place.id == -5);
            QCOMPARE(own.place.y, 0.95);
        }
        for (const char *look : { "gl=3&gv=1&gk=%1", "f=1&gl=3&gk=%1" }) {
            const QImage one = PictureMaker::make(down, Look::from(QString(look).arg(501))), two = PictureMaker::make(up, Look::from(QString(look).arg(502)));
            const QSize small(54, 96);
            const int off = farthest(one.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), two.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
            const int turned = farthest(one.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), two.transformed(QTransform::fromScale(1, -1)).scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
            QVERIFY2(off <= 6 && turned > 5 * off, qPrintable(QString("%1: %2 off, %3 when turned over").arg(look).arg(off).arg(turned)));
        }
    }

    void anySizeWorks_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("height");
        QTest::newRow("tiny") << 5 << 4;
        QTest::newRow("four cells") << 48 << 48;
        QTest::newRow("small") << 60 << 90;
        QTest::newRow("strip") << 2400 << 230;
    }

    void anySizeWorks()
    {
        QFETCH(int, width); QFETCH(int, height);
        QTemporaryDir dir;
        const QString path = dir.filePath("size.fit");
        for (const int channels : { 1, 3 }) {
            QVERIFY(save(path, night(kSlope, 0.0, 0.0, 0.0, 0.0, channels, width, height)));
            Settings s;
            s.divide = s.sameShape = true;
            s.points.push_back({ -1, 0.5, 0.5 });
            PictureMaker::remember(601, path, s);
            for (const char *look : { "gl=1", "gl=2", "gl=3", "f=1&gl=3", "gl=3&gv=1", "gl=3&gk=601", "gl=2&gk=601" })
                QCOMPARE(PictureMaker::make(path, Look::from(look)).size(), QSize(width, height));
        }
        for (const double level : { 0.0, 500.0 }) {
            Night flat = night(kNone, 0.0, 0.0, 0.0, 0.0, 3, 200, 300);
            for (auto &plane : flat.plane) std::fill(plane.begin(), plane.end(), float(level));
            QVERIFY(save(path, flat));
            for (const char *look : { "gl=1", "gl=3", "f=1&gl=3", "gl=3&gv=1" }) QCOMPARE(PictureMaker::make(path, Look::from(look)).size(), QSize(200, 300));
        }
    }

    void settingsDoWhatTheySay()
    {
        const Night n = night(kCorner);
        const Cells cells = measure(n.view());
        Settings s;
        s.mode = Mode::Gentle;
        s.straight = true;
        const auto straight = fit(cells, s);
        for (int c = 0; c < 3; ++c) for (size_t k = 3; k < 6; ++k) QCOMPARE(straight->surface[c][k], 0.0);
        QVERIFY(std::abs(straight->surface[0][1]) > 0.5);

        s = {};
        s.mode = Mode::Strong;
        const auto usual = fit(cells, s);
        QVERIFY(usual->points.size() <= 450 && usual->points.size() > 200);
        s.count = 0.1;
        const auto few = fit(cells, s);
        QCOMPARE(few->points.size(), size_t(170));
        s = {};
        s.mode = Mode::Strong;
        s.smoothness = 1.0;
        const auto smooth = fit(cells, s);
        QVERIFY(score(n, *smooth, kCorner).left > score(n, *usual, kCorner).left);

        s = {};
        s.mode = Mode::Strong;
        s.sameShape = true;
        const auto same = fit(cells, s);
        const double first = (same->at(0, 500, 900) - same->at(0, 40, 40)) / (same->at(1, 500, 900) - same->at(1, 40, 40));
        const double second = (same->at(0, 500, 500) - same->at(0, 40, 40)) / (same->at(1, 500, 500) - same->at(1, 40, 40));
        QVERIFY2(std::abs(first - second) < 0.01 && std::abs(first - 1.5) < 0.1, qPrintable(QString("%1 %2").arg(first).arg(second)));

        s = {};
        s.mode = Mode::Strong;
        s.divide = true;
        const auto divided = fit(cells, s);
        const double level = divided->at(0, 500, 900);
        QVERIFY(std::abs(divided->without(level, 0, 500, 900, 1.0) - divided->middle[0]) < 1e-3);
        QCOMPARE(divided->without(level, 0, 500, 900, 0.0), level);
    }

    void pointsByHandAreFollowed()
    {
        const Night n = night(kNone, 0.35, 10.0);
        const Cells cells = measure(n.view());
        Settings s;
        s.mode = Mode::Strong;
        const auto before = fit(cells, s);
        s.points.push_back({ -1, 0.5, 0.5 });
        const auto with = fit(cells, s);
        const double pulled = (with->at(0, 270, 480) - before->at(0, 270, 480)) / n.noise;
        QVERIFY2(pulled > 3.0, qPrintable(QString::number(pulled)));
        QVERIFY(with->points.back().used);
        s.points.clear();
        s.removedPoints.push_back(before->points.front().place.id);
        const auto without = fit(cells, s);
        for (const Spot &spot : without->points) QVERIFY(spot.place.id != s.removedPoints.front());
        s = {};
        s.mode = Mode::Strong;
        s.points.push_back({ -1, 0.5, 0.5 });
        s.areas.push_back({ -2, 0.5, 0.5, 2.0, {}, {} });
        const auto covered = fit(cells, s);
        QCOMPARE(int(covered->warning), int(Warning::TooFewPoints));
        QCOMPARE(covered->at(0, 10, 10), covered->middle[0]);
    }

    void saysWhenEdgesAreSharp()
    {
        Night n = night(kNone);
        for (int c = 0; c < 3; ++c)
            for (int y = 0; y < 260; ++y)
                for (int x = 540 - 260 + y; x < 540; ++x) n.plane[c][size_t(y) * 540 + x] += 500.0f;
        QCOMPARE(int(fitted(measure(n.view()), Mode::Strong)->warning), int(Warning::SharpEdges));
        QCOMPARE(int(fitted(measure(night(kCorner).view()), Mode::Strong)->warning), int(Warning::None));
    }

    void canBeStopped()
    {
        const Night n = night(kCorner);
        QAtomicInt state(PictureMaker::Stopped);
        Settings s;
        s.mode = Mode::Strong;
        QVERIFY(!fit(measure(n.view()), s, &state));
        QTemporaryDir dir;
        const QString path = dir.filePath("stop.fit");
        QVERIFY(save(path, n));
        QVERIFY(PictureMaker::make(path, Look::from("gl=3"), false, &state).isNull());
        QVERIFY(!PictureMaker::skyIn(path, s, &state).glow);
        state.storeRelaxed(PictureMaker::Running);
        QVERIFY(PictureMaker::skyIn(path, s, &state).glow);
    }

    void changesNeedNoSecondReading()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("once.fit"), other = dir.filePath("other.fit");
        QVERIFY(save(path, night(kCorner)));
        QVERIFY(save(other, night(kSlope)));
        PictureMaker::hold(path);
        const QImage first = PictureMaker::make(path, Look::from("gl=1"));
        QVERIFY(!first.isNull());
        QVERIFY(!PictureMaker::make(other, Look::from("f=1")).isNull());
        PictureMaker::forget();
        QVERIFY(QFile::remove(path));
        Settings s;
        for (int k = 1; k <= 5; ++k) {
            s.mode = Mode::Strong;
            s.smoothness = 0.2 * k;
            PictureMaker::remember(700 + k, path, s);
            const QImage image = PictureMaker::make(path, Look::from(QString("gl=3&gk=%1").arg(700 + k)));
            QCOMPARE(image.size(), first.size());
        }
        QVERIFY(PictureMaker::skyIn(path, s).glow);
        QVERIFY(!PictureMaker::make(path, Look::from("f=1&gl=3&gv=1")).isNull());
        PictureMaker::hold({});
        QVERIFY(PictureMaker::make(path, Look::from("gl=3")).isNull());
    }

    void aChangedPhotoIsReadAgain()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("changed.fit");
        QVERIFY(save(path, night(kCorner)));
        PictureMaker::hold(path);
        const QImage before = PictureMaker::make(path, Look::from("gl=3&gv=1"));
        QVERIFY(save(path, night(kNone, 0.0, 0.0, 0.0, 0.0, 1)));
        const QImage after = PictureMaker::make(path, Look::from("gl=3&gv=1"));
        QVERIFY(!before.isGrayscale() && after.isGrayscale());
        PictureMaker::hold({});
    }

    void resultsAreKept()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("kept.fit");
        QVERIFY(save(path, night(kCorner, 0.3, 12.0), skyCards(148.9, 69.1, 6.0, 540, 960, true, "M 81")));
        QVERIFY(!SkyGlowStore::find(path));
        for (const Mode mode : { Mode::Strong, Mode::Gentle }) {
            Settings s;
            s.mode = mode;
            const auto sky = PictureMaker::skyIn(path, s);
            QVERIFY(SkyGlowStore::keep(path, { sky.cells, s.signature(), sky.glow }));
            const auto back = SkyGlowStore::find(path);
            QVERIFY(back && back->glow);
            QCOMPARE(back->signature, s.signature());
            QVERIFY(back->cells->average[1] == sky.cells->average[1] && back->cells->good == sky.cells->good);
            QCOMPARE(back->glow->at(2, 77, 901), sky.glow->at(2, 77, 901));
            QCOMPARE(back->glow->points.size(), sky.glow->points.size());
            QCOMPARE(back->glow->areas.size(), sky.glow->areas.size());
            QCOMPARE(fit(*back->cells, s)->at(0, 300, 300), sky.glow->at(0, 300, 300));
        }
        const QString file = QDir(SkyGlowStore::resultsFolder()).entryInfoList(QDir::Files).first().absoluteFilePath();
        QVERIFY(QFileInfo(file).size() < 1024 * 1024);
        QFile whole(file);
        QVERIFY(whole.open(QIODevice::ReadOnly));
        const QByteArray good = whole.readAll();
        whole.close();
        const auto replace = [&](const QByteArray &bytes) {
            QFile out(file);
            return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size();
        };
        for (const qsizetype at : { qsizetype(0), qsizetype(5), qsizetype(40), good.size() / 2, good.size() - 1 }) {
            QByteArray bad = good;
            bad[at] = char(bad[at] ^ 0x5a);
            QVERIFY(replace(bad));
            QVERIFY2(!SkyGlowStore::find(path), qPrintable(QString::number(at)));
            QVERIFY(replace(good.left(at)));
            QVERIFY(!SkyGlowStore::find(path));
        }
        QVERIFY(replace(good));
        QVERIFY(SkyGlowStore::find(path));
        QVERIFY(save(path, night(kSlope, 0.0, 0.0, 0.0, 0.0, 1)));
        QVERIFY(!SkyGlowStore::find(path));
    }

    void theStoreHasALimit()
    {
        QDir(SkyGlowStore::resultsFolder()).removeRecursively();
        QTemporaryDir dir;
        const Night n = night(kNone, 0.0, 0.0, 0.0, 0.0, 1, 240, 240);
        SkyGlowStore::Kept kept { std::make_shared<Cells>(measure(n.view())), {}, {} };
        QStringList photos;
        qint64 each = 0;
        for (int k = 0; k < 6; ++k) {
            photos << dir.filePath(QString("%1.fit").arg(k));
            QVERIFY(save(photos.last(), n));
            QVERIFY(SkyGlowStore::keep(photos.last(), kept, k ? each * 3 + 10 : 1000000));
            const auto files = QDir(SkyGlowStore::resultsFolder()).entryInfoList(QDir::Files);
            if (!k) each = files.first().size();
            QVERIFY(files.size() <= 3);
            QTest::qWait(20);
        }
        QVERIFY(!SkyGlowStore::find(photos.first()));
        QVERIFY(SkyGlowStore::find(photos.last()));
    }

    void settingsAreKeptWithThePhoto()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("mine.fit");
        QVERIFY(save(path, night(kNone, 0.0, 0.0, 0.0, 0.0, 1, 60, 60)));
        QVERIFY(!SkyGlowStore::settings(path));
        Settings s;
        s.mode = Mode::Strong;
        s.count = 0.7; s.tolerance = 0.2; s.smoothness = 0.9; s.amount = 0.6;
        s.straight = s.divide = s.sameShape = true;
        s.points.push_back({ 3, 0.25, 0.75 });
        s.removedPoints = { 8, 9 };
        s.areas.push_back({ -4, 0.5, 0.4, 0.1, { { 0.1, 0.2 }, { 0.3, 0.2 }, { 0.2, 0.5 } }, {} });
        s.removedAreas << "NGC224";
        QVERIFY(SkyGlowStore::keepSettings(path, s));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList { "mine.fit" });
        QVERIFY(QDir().mkpath(dir.filePath("moved")));
        QVERIFY(QFile::rename(path, dir.filePath("moved/mine.fit")));
        const auto back = SkyGlowStore::settings(dir.filePath("moved/mine.fit"));
        QVERIFY(back);
        QCOMPARE(back->signature(), s.signature());
        QCOMPARE(int(back->mode), int(s.mode));
        QCOMPARE(back->amount, 0.6);
        const QString file = QDir(SkyGlowStore::settingsFolder()).entryInfoList(QDir::Files).first().absoluteFilePath();
        for (const QByteArray &bad : { QByteArray(), QByteArray("{"), QByteArray("[1]"), QByteArray("{\"version\":1,\"mode\":77}"), QByteArray("{\"version\":9,\"mode\":1}") }) {
            QFile out(file);
            QVERIFY(out.open(QIODevice::WriteOnly) && out.write(bad) == bad.size());
            out.close();
            QVERIFY(!SkyGlowStore::settings(dir.filePath("moved/mine.fit")));
        }
        QFile out(file);
        const QByteArray odd("{\"version\":1,\"mode\":3,\"count\":\"x\",\"tolerance\":99,\"points\":[[1,5,-3],[2],7],\"areas\":[{\"outline\":[[1e300,0]]},4]}");
        QVERIFY(out.open(QIODevice::WriteOnly) && out.write(odd) == odd.size());
        out.close();
        const auto tamed = SkyGlowStore::settings(dir.filePath("moved/mine.fit"));
        QVERIFY(tamed);
        QCOMPARE(tamed->count, 0.5);
        QCOMPARE(tamed->tolerance, 1.0);
        QCOMPARE(tamed->points.size(), size_t(1));
        QCOMPARE(tamed->points[0].x, 1.0);
        SkyGlowStore::dropSettings(dir.filePath("moved/mine.fit"));
        QVERIFY(!SkyGlowStore::settings(dir.filePath("moved/mine.fit")));
    }

    void manyAtOnce()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("many.fit"), other = dir.filePath("other.fit");
        QVERIFY(save(path, night(kCorner, 0.0, 0.0, 0.0, 0.0, 3, 300, 400)));
        QVERIFY(save(other, night(kSlope, 0.0, 0.0, 0.0, 0.0, 3, 300, 400)));
        PictureMaker::hold(path);
        std::vector<std::thread> threads;
        std::atomic<int> bad { 0 };
        for (int k = 0; k < 6; ++k)
            threads.emplace_back([&, k] {
                for (int n = 0; n < 12; ++n) {
                    const bool mine = (k + n) % 3;
                    if (PictureMaker::make(mine ? path : other, Look::from(n % 2 ? "gl=3&f=1" : "gl=1")).size() != QSize(300, 400)) ++bad;
                    if (n % 5 == 0) PictureMaker::forget();
                }
            });
        for (std::thread &t : threads) t.join();
        QCOMPARE(bad.load(), 0);
        PictureMaker::hold({});
    }
};

QTEST_MAIN(TestSkyGlow)
#include "tst_skyglow.moc"
