#include "fitsparser.h"
#include "fitspixelreader.h"
#include "metadatamodel.h"
#include "framecullingservice.h"
#include "picturemaker.h"
#include "sirilservice.h"
#include "skymosaic.h"
#include "skyplacement.h"
#include "stackingservice.h"
#include "fitsscanner.h"
#include "syntheticfits.h"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>
#include <functional>
#include <limits>
#include <memory>
#include <QJSEngine>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSemaphore>
#include <QThreadPool>

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Star { double x, y, peak; };

struct Shot {
    int width = 320, height = 320;
    double originX = 0, originY = 0;
    double sigma = 1.6, noise = 0;
    quint32 seed = 1;
    QString bayer;
    std::vector<Star> stars;
    std::function<double(double, double, int)> sky = [](double, double, int) { return 1000.0; };
    QByteArray cards;
};

double erfRange(double from, double to, double centre, double sigma)
{
    const double k = 1.0 / (sigma * std::sqrt(2.0));
    return 0.5 * (std::erf((to - centre) * k) - std::erf((from - centre) * k));
}

bool take(const QString &path, const Shot &s)
{
    std::vector<double> px(size_t(s.width) * s.height);
    QRandomGenerator random(s.seed);
    const auto colour = [&](int x, int y) {
        if (s.bayer.isEmpty()) return 0;
        const QChar c = s.bayer.at(((y & 1) << 1) | (x & 1));
        return c == 'R' ? 1 : c == 'B' ? 3 : 2;
    };
    for (int y = 0; y < s.height; ++y)
        for (int x = 0; x < s.width; ++x)
            px[size_t(y) * s.width + x] = s.sky(x + s.originX, y + s.originY, colour(x, y))
                + (random.generateDouble() + random.generateDouble() + random.generateDouble() - 1.5) * 2.0 * s.noise;
    for (const Star &star : s.stars) {
        const double cx = star.x - s.originX, cy = star.y - s.originY;
        const double flux = star.peak * 2 * kPi * s.sigma * s.sigma;
        const int reach = int(std::ceil(s.sigma * 6));
        for (int y = std::max(0, int(cy) - reach); y <= std::min(s.height - 1, int(cy) + reach); ++y)
            for (int x = std::max(0, int(cx) - reach); x <= std::min(s.width - 1, int(cx) + reach); ++x)
                px[size_t(y) * s.width + x] += flux * erfRange(x - 0.5, x + 0.5, cx, s.sigma) * erfRange(y - 0.5, y + 0.5, cy, s.sigma);
    }
    using namespace SyntheticFits;
    QByteArray h;
    h += numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", "2")
       + numberCard("NAXIS1", QString::number(s.width)) + numberCard("NAXIS2", QString::number(s.height));
    if (!s.bayer.isEmpty()) h += textCard("BAYERPAT", s.bayer);
    h += s.cards + card("END");
    padToBlock(h, ' ');
    QByteArray data(qsizetype(px.size()) * 4, Qt::Uninitialized);
    for (size_t i = 0; i < px.size(); ++i) {
        const float v = float(px[i]);
        quint32 bits;
        memcpy(&bits, &v, 4);
        qToBigEndian(bits, data.data() + i * 4);
    }
    padToBlock(data, '\0');
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(h + data) == h.size() + data.size();
}

std::vector<Star> scatter(double x0, double y0, double x1, double y1, int count, quint32 seed, double gap = 22)
{
    QRandomGenerator random(seed);
    std::vector<Star> stars;
    for (int tries = 0; tries < 50000 && int(stars.size()) < count; ++tries) {
        const Star s { x0 + random.generateDouble() * (x1 - x0), y0 + random.generateDouble() * (y1 - y0), 3000 + 6000 * random.generateDouble() };
        if (std::none_of(stars.begin(), stars.end(), [&](const Star &o) { return std::hypot(o.x - s.x, o.y - s.y) < gap; })) stars.push_back(s);
    }
    return stars;
}

struct Spot { double flux, x, y, width; };

Spot measure(const std::vector<float> &plane, int W, double cx, double cy, int reach, double background)
{
    double f = 0, fx = 0, fy = 0;
    for (int y = int(cy) - reach; y <= int(cy) + reach; ++y)
        for (int x = int(cx) - reach; x <= int(cx) + reach; ++x) {
            const double v = plane[size_t(y) * W + x] - background;
            f += v; fx += v * x; fy += v * y;
        }
    fx /= f; fy /= f;
    double s = 0;
    for (int y = int(cy) - reach; y <= int(cy) + reach; ++y)
        for (int x = int(cx) - reach; x <= int(cx) + reach; ++x)
            s += (plane[size_t(y) * W + x] - background) * ((x - fx) * (x - fx) + (y - fy) * (y - fy));
    return { f, fx, fy, std::sqrt(s / f / 2) };
}

double average(const std::vector<float> &plane, int W, int x0, int y0, int x1, int y1)
{
    double sum = 0;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) sum += plane[size_t(y) * W + x];
    return sum / ((x1 - x0) * double(y1 - y0));
}

}

class TestStacking : public QObject
{
    Q_OBJECT

private:
    struct Outcome { bool ok; QString error, warning; FitsColorData data; int used = 0, setAside = 0; QString path; };

    static Outcome stack(const QStringList &paths, const QString &mode, const QString &combine, bool align, const QVariantMap &options,
                         const QVariantMap &calibration = {}, const QVariantList &panels = {}, bool balance = false)
    {
        StackingService service;
        QSignalSpy done(&service, &StackingService::finished);
#ifdef OLD_ENGINE
        service.integrate(paths, paths.first(), "Test", align, combine, mode, balance, calibration, panels, !panels.isEmpty());
#else
        service.integrate(paths, paths.first(), "Test", align, combine, mode, balance, calibration, panels, !panels.isEmpty(), options);
#endif
        if (done.isEmpty()) done.wait(50000);
        Outcome o { done.size() == 1 && done[0][0].toBool(), service.lastError(), service.lastWarning(), {}, service.framesUsed(), 0, service.resultPath() };
#ifndef OLD_ENGINE
        o.setAside = service.framesSetAside();
#endif
        if (o.ok) o.data = FitsPixelReader::readColor(service.resultPath(), true, true);
        return o;
    }

    static QByteArray checksum(const FitsColorData &d)
    {
        QCryptographicHash hash(QCryptographicHash::Md5);
        for (const auto *plane : { &d.luma, &d.r, &d.g, &d.b })
            hash.addData(QByteArrayView(reinterpret_cast<const char *>(plane->data()), qsizetype(plane->size() * 4)));
        return hash.result().toHex().left(12);
    }

    static QList<int> sketch(const FitsColorData &d)
    {
        constexpr int kCells = 6;
        QList<int> values;
        for (int cy = 0; cy < kCells; ++cy) {
            for (int cx = 0; cx < kCells; ++cx) {
                double sum = 0.0, brightest = 0.0;
                int count = 0;
                for (int y = d.height * cy / kCells; y < d.height * (cy + 1) / kCells; ++y) {
                    for (int x = d.width * cx / kCells; x < d.width * (cx + 1) / kCells; ++x) {
                        const double value = d.luma[size_t(y) * d.width + x];
                        if (!std::isfinite(value)) continue;
                        sum += value;
                        brightest = std::max(brightest, value);
                        ++count;
                    }
                }
                values << qRound(count ? sum / count : 0.0) << qRound(brightest);
            }
        }
        return values;
    }

    static QStringList shots(const QTemporaryDir &dir, int count, const std::function<void(Shot &, int)> &change = {}, const QString &folder = "lights")
    {
        const auto stars = scatter(10, 10, 310, 310, 60, 21);
        QStringList paths;
        for (int i = 0; i < count; ++i) {
            Shot s;
            s.stars = stars; s.noise = 10; s.seed = 3000 + i;
            if (change) change(s, i);
            paths << dir.filePath(QString("%1/s%2.fit").arg(folder).arg(i, 2, 10, QLatin1Char('0')));
            if (!take(paths.last(), s)) return {};
        }
        return paths;
    }

    static double middleOf(std::vector<float> values)
    {
        std::nth_element(values.begin(), values.begin() + values.size() / 2, values.end());
        return values[values.size() / 2];
    }

    static double rowMiddle(const FitsColorData &d, int row)
    {
        return middleOf(std::vector<float>(d.luma.begin() + size_t(row) * d.width, d.luma.begin() + size_t(row + 1) * d.width));
    }

    struct CometSet { QStringList paths; std::vector<Star> heads; };

    static CometSet cometSet(const QTemporaryDir &dir, const std::function<QByteArray(int, const QDateTime &)> &cards, const std::function<QString(int, const QDateTime &)> &name)
    {
        const auto stars = scatter(-20, -20, 440, 440, 70, 12, 40);
        const QDateTime begin = QDateTime::fromString("2026-04-01T03:00:00Z", Qt::ISODate);
        CometSet set;
        for (int i = 0; i < 8; ++i) {
            Shot s;
            s.width = s.height = 420; s.stars = stars; s.noise = 6; s.seed = 160 + i; s.sigma = 1.8;
            s.originX = i * 0.8; s.originY = -i * 0.5;
            const double cx = 170 + 4.0 * i, cy = 230 - 2.5 * i;
            s.sky = [cx, cy](double x, double y, int) { return 1000.0 + 2500.0 * std::exp(-((x - cx) * (x - cx) + (y - cy) * (y - cy)) / 40.0); };
            const QDateTime when = begin.addSecs(180 * i);
            s.cards = cards(i, when);
            set.heads.push_back({ cx - s.originX, cy - s.originY, 0 });
            set.paths << dir.filePath(name(i, when));
            if (!take(set.paths.last(), s)) return {};
        }
        return set;
    }
    static QVariantMap cometMark(const CometSet &set, int i, bool topFirst = false)
    {
        const double down = (set.heads[size_t(i)].y + 0.5) / 420.0;
        return { { "path", set.paths.at(i) }, { "x", (set.heads[size_t(i)].x + 0.5) / 420.0 }, { "y", topFirst ? down : 1.0 - down } };
    }
    static QByteArray startCard(const QDateTime &when) { return SyntheticFits::textCard("DATE-OBS", when.toString("yyyy-MM-ddTHH:mm:ss.zzz")); }

    static double shadeAt(double x, double y) { return 1.0 - 0.35 * ((x - 160) * (x - 160) + (y - 160) * (y - 160)) / (2 * 160.0 * 160.0); }

    static double cornerAgainstMiddle(const FitsColorData &d)
    {
        const auto level = [&](int x0, int y0) {
            std::vector<float> v;
            for (int y = y0; y < y0 + 40; ++y) for (int x = x0; x < x0 + 40; ++x) v.push_back(d.luma[size_t(y) * d.width + x]);
            return middleOf(v);
        };
        return (level(4, 4) + level(276, 4) + level(4, 276) + level(276, 276)) / 4 / level(140, 140);
    }

private slots:
    void defaultsUnchanged_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("combine");
        QTest::addColumn<bool>("mosaic");
        QTest::addColumn<QByteArray>("expected");
        QTest::addColumn<QList<int>>("rough");
        QTest::newRow("mono average false") << QString("mono") << QString("average") << false << QByteArray("d8bc8d1edb45") << QList<int>{ 1068, 9174, 939, 3698, 962, 7620, 980, 6308, 899, 1163, 964, 7578, 1040, 6101, 1068, 6918, 1085, 8580, 1013, 5501, 1032, 8243, 1047, 7004, 1013, 8555, 995, 7997, 945, 7496, 951, 7399, 899, 950, 943, 5142, 981, 5100, 981, 7815, 1014, 7308, 905, 912, 899, 907, 922, 6724, 972, 7448, 1003, 7282, 945, 5429, 981, 8377, 959, 5892, 943, 7970, 981, 8666, 990, 8334, 967, 5663, 960, 8514, 899, 913, 938, 4499 };
QTest::newRow("mono average true") << QString("mono") << QString("average") << true << QByteArray("cc36511d5a65") << QList<int>{ 1031, 9213, 985, 7659, 977, 6410, 955, 7692, 921, 6767, 898, 4185, 1071, 6142, 1121, 8666, 1046, 5593, 1102, 8366, 1051, 8542, 1078, 8464, 1029, 8583, 1022, 8039, 978, 7511, 957, 5227, 967, 7053, 1029, 8366, 1036, 7853, 1014, 7387, 953, 4399, 936, 946, 966, 6829, 1005, 8768, 1001, 7488, 1010, 7325, 1009, 8502, 981, 5984, 996, 8083, 965, 7261, 998, 8707, 993, 5744, 980, 8635, 950, 3666, 971, 6643, 950, 7835 };
QTest::newRow("mono sigma false") << QString("mono") << QString("sigma") << false << QByteArray("53abb57badc4") << QList<int>{ 1068, 9174, 939, 3698, 962, 7620, 980, 6308, 899, 1163, 964, 7578, 964, 6101, 986, 6258, 1004, 8580, 934, 4851, 953, 8243, 969, 6371, 1013, 8555, 995, 7997, 945, 7496, 951, 7399, 899, 950, 943, 5142, 981, 5100, 981, 7815, 1014, 7308, 905, 912, 899, 906, 922, 6724, 972, 7448, 1003, 7282, 945, 5429, 981, 8377, 959, 5892, 943, 7970, 981, 8666, 990, 8334, 967, 5663, 960, 8514, 899, 913, 938, 4499 };
QTest::newRow("mono sigma true") << QString("mono") << QString("sigma") << true << QByteArray("84bc4dae370e") << QList<int>{ 1031, 9213, 985, 7659, 977, 6410, 955, 7692, 921, 6767, 898, 4185, 997, 6142, 1043, 8666, 968, 4936, 1025, 8366, 976, 8542, 1009, 8464, 1029, 8583, 1022, 8039, 978, 7511, 957, 5227, 967, 7053, 1028, 8366, 1036, 7853, 1014, 7387, 953, 4399, 936, 946, 966, 6829, 1005, 8768, 1001, 7488, 1010, 7325, 1009, 8502, 981, 5984, 996, 8083, 965, 7261, 998, 8707, 993, 5744, 980, 8635, 950, 3666, 971, 6643, 950, 7835 };
QTest::newRow("colorfull average false") << QString("colorfull") << QString("average") << false << QByteArray("3a3eaad1eeda") << QList<int>{ 1482, 8611, 1345, 3769, 1365, 7339, 1380, 6137, 1294, 1640, 1356, 7109, 1453, 5990, 1477, 6678, 1489, 8204, 1414, 5496, 1428, 7767, 1441, 6831, 1424, 8057, 1402, 7504, 1348, 7195, 1350, 6967, 1294, 1373, 1334, 4989, 1392, 5060, 1388, 7478, 1419, 7022, 1304, 1311, 1294, 1301, 1313, 6519, 1383, 7166, 1411, 7029, 1348, 5361, 1381, 7997, 1355, 5746, 1335, 7597, 1392, 8266, 1397, 7811, 1370, 5570, 1359, 8099, 1294, 1317, 1330, 4437 };
QTest::newRow("colorfull average true") << QString("colorfull") << QString("average") << true << QByteArray("7147de7be269") << QList<int>{ 1434, 8651, 1371, 7381, 1349, 6232, 1318, 7212, 1280, 6622, 1261, 4202, 1481, 6031, 1531, 8288, 1451, 5584, 1502, 7878, 1446, 8121, 1467, 8060, 1438, 8092, 1432, 7543, 1381, 7070, 1355, 5070, 1359, 6785, 1417, 7848, 1446, 7518, 1423, 7101, 1357, 4753, 1334, 1343, 1359, 6609, 1393, 8313, 1414, 7207, 1420, 7072, 1412, 8113, 1380, 5834, 1388, 7703, 1353, 6948, 1413, 8306, 1402, 5661, 1384, 8212, 1347, 3771, 1364, 6286, 1337, 7341 };
QTest::newRow("colorfull sigma false") << QString("colorfull") << QString("sigma") << false << QByteArray("4c80522bff56") << QList<int>{ 1482, 8611, 1345, 3769, 1365, 7339, 1380, 6137, 1294, 1640, 1356, 7109, 1375, 5990, 1394, 6000, 1408, 8204, 1333, 4837, 1348, 7767, 1361, 6187, 1424, 8057, 1402, 7503, 1348, 7194, 1350, 6967, 1294, 1373, 1334, 4989, 1392, 5060, 1388, 7478, 1419, 7022, 1304, 1311, 1294, 1300, 1313, 6498, 1383, 7166, 1411, 7029, 1348, 5360, 1381, 7997, 1355, 5746, 1335, 7597, 1392, 8266, 1397, 7811, 1370, 5570, 1359, 8099, 1294, 1317, 1330, 4437 };
QTest::newRow("colorfull sigma true") << QString("colorfull") << QString("sigma") << true << QByteArray("5bd1a9ac4a6d") << QList<int>{ 1434, 8651, 1372, 7381, 1349, 6232, 1318, 7212, 1280, 6622, 1261, 4202, 1406, 6031, 1452, 8288, 1372, 4919, 1424, 7878, 1370, 8120, 1397, 8059, 1438, 8092, 1432, 7543, 1381, 7070, 1355, 5070, 1359, 6785, 1417, 7848, 1446, 7518, 1424, 7101, 1357, 4753, 1334, 1343, 1359, 6599, 1393, 8313, 1414, 7207, 1420, 7072, 1412, 8113, 1380, 5834, 1388, 7703, 1352, 6914, 1413, 8306, 1402, 5651, 1384, 8212, 1347, 3771, 1364, 6286, 1337, 7340 };
QTest::newRow("color average false") << QString("color") << QString("average") << false << QByteArray("c737308c6b76") << QList<int>{ 1482, 8360, 1345, 3509, 1365, 7261, 1380, 5786, 1294, 1480, 1356, 6516, 1450, 5999, 1476, 6513, 1489, 7339, 1414, 5310, 1428, 6761, 1441, 5885, 1425, 7351, 1402, 6603, 1348, 6724, 1350, 6364, 1294, 1333, 1334, 4508, 1392, 4710, 1388, 6897, 1419, 6199, 1304, 1310, 1294, 1300, 1313, 6252, 1383, 6818, 1411, 6015, 1348, 4649, 1381, 6878, 1355, 5121, 1335, 6964, 1392, 7519, 1397, 7629, 1370, 4802, 1359, 6927, 1294, 1306, 1330, 4160 };
QTest::newRow("color average true") << QString("color") << QString("average") << true << QByteArray("59fc5246fbdc") << QList<int>{ 1443, 8417, 1413, 7305, 1392, 5880, 1311, 5088, 1287, 6610, 1250, 3972, 1459, 6041, 1526, 7384, 1454, 5398, 1503, 6875, 1445, 7576, 1466, 6996, 1418, 7389, 1430, 6820, 1380, 6458, 1355, 4580, 1358, 6229, 1413, 7572, 1429, 6935, 1424, 6244, 1354, 2205, 1334, 1342, 1355, 6347, 1394, 7512, 1393, 6862, 1418, 6062, 1414, 6969, 1377, 5212, 1392, 7073, 1351, 6355, 1399, 7666, 1401, 4883, 1383, 7021, 1347, 3448, 1363, 5637, 1336, 6415 };
QTest::newRow("color sigma false") << QString("color") << QString("sigma") << false << QByteArray("5dabc7da19d3") << QList<int>{ 1482, 8360, 1345, 3509, 1365, 7262, 1380, 5786, 1294, 1480, 1356, 6516, 1375, 5999, 1394, 5820, 1408, 7339, 1333, 4636, 1348, 6761, 1361, 5662, 1425, 7351, 1402, 6603, 1348, 6724, 1350, 6364, 1294, 1333, 1334, 4508, 1392, 4710, 1388, 6897, 1419, 6199, 1304, 1310, 1294, 1300, 1313, 6253, 1383, 6818, 1411, 6015, 1348, 4649, 1381, 6878, 1355, 5121, 1335, 6964, 1392, 7519, 1397, 7629, 1370, 4802, 1359, 6927, 1294, 1306, 1330, 4160 };
QTest::newRow("color sigma true") << QString("color") << QString("sigma") << true << QByteArray("115d32a2a605") << QList<int>{ 1443, 8417, 1413, 7305, 1392, 5880, 1311, 5088, 1287, 6610, 1250, 3972, 1387, 6041, 1447, 7385, 1376, 4717, 1425, 6875, 1369, 7576, 1395, 6996, 1418, 7389, 1430, 6820, 1380, 6458, 1355, 4580, 1358, 6229, 1413, 7573, 1429, 6935, 1424, 6244, 1354, 2205, 1334, 1343, 1355, 6347, 1394, 7512, 1393, 6862, 1418, 6062, 1414, 6969, 1377, 5212, 1393, 7073, 1350, 6355, 1397, 7667, 1401, 4884, 1383, 7021, 1347, 3448, 1363, 5637, 1336, 6415 };
QTest::newRow("g average false") << QString("g") << QString("average") << false << QByteArray("4f3fefb63326") << QList<int>{ 1478, 8253, 1345, 3395, 1364, 6928, 1379, 5543, 1294, 1504, 1355, 6213, 1448, 5741, 1474, 6254, 1486, 7040, 1412, 5115, 1426, 6461, 1438, 5715, 1424, 7413, 1401, 6297, 1348, 6435, 1350, 6073, 1294, 1338, 1333, 4321, 1391, 4532, 1387, 6606, 1417, 5967, 1304, 1311, 1294, 1301, 1312, 5966, 1382, 6521, 1410, 5813, 1347, 4505, 1379, 6628, 1354, 4935, 1333, 6665, 1391, 7202, 1396, 7271, 1369, 4654, 1358, 6679, 1294, 1308, 1329, 3998 };
QTest::newRow("g average true") << QString("g") << QString("average") << true << QByteArray("3f69361e3942") << QList<int>{ 1441, 8305, 1413, 6979, 1391, 5641, 1310, 4993, 1286, 6312, 1250, 3831, 1457, 5786, 1523, 7093, 1453, 5207, 1500, 6576, 1444, 7245, 1463, 6743, 1417, 7457, 1429, 6537, 1380, 6170, 1354, 4395, 1357, 5982, 1411, 7233, 1428, 6649, 1423, 6018, 1354, 2275, 1334, 1344, 1355, 6068, 1393, 7204, 1393, 6570, 1417, 5864, 1413, 6725, 1377, 5029, 1391, 6778, 1350, 6082, 1397, 7315, 1401, 4737, 1383, 6778, 1347, 3345, 1362, 5400, 1335, 6117 };
QTest::newRow("g sigma false") << QString("g") << QString("sigma") << false << QByteArray("7ca967f6d9bf") << QList<int>{ 1478, 8253, 1345, 3395, 1364, 6928, 1379, 5543, 1294, 1504, 1355, 6213, 1374, 5741, 1393, 5585, 1406, 7040, 1332, 4467, 1347, 6461, 1360, 5413, 1424, 7413, 1401, 6297, 1348, 6435, 1350, 6073, 1294, 1338, 1333, 4321, 1391, 4532, 1387, 6606, 1417, 5967, 1304, 1311, 1294, 1301, 1312, 5966, 1382, 6521, 1410, 5813, 1347, 4505, 1379, 6628, 1354, 4935, 1333, 6665, 1391, 7202, 1396, 7271, 1369, 4654, 1358, 6679, 1294, 1308, 1329, 3998 };
QTest::newRow("g sigma true") << QString("g") << QString("sigma") << true << QByteArray("77692c055496") << QList<int>{ 1441, 8305, 1413, 6979, 1391, 5641, 1310, 4993, 1286, 6312, 1250, 3831, 1386, 5786, 1446, 7093, 1375, 4551, 1424, 6576, 1368, 7245, 1393, 6743, 1417, 7457, 1429, 6537, 1380, 6170, 1354, 4395, 1357, 5982, 1411, 7233, 1428, 6649, 1423, 6018, 1354, 2275, 1334, 1344, 1354, 6068, 1393, 7204, 1393, 6570, 1417, 5864, 1413, 6725, 1377, 5029, 1391, 6778, 1349, 6082, 1396, 7315, 1401, 4737, 1383, 6778, 1347, 3345, 1362, 5400, 1335, 6117 };

    }

    void defaultsUnchanged()
    {
        QFETCH(QString, mode); QFETCH(QString, combine); QFETCH(bool, mosaic); QFETCH(QByteArray, expected); QFETCH(QList<int>, rough);
        QTemporaryDir dir;
        QStringList paths, darks, flats, bias;
        QVariantList panels;
        const auto stars = scatter(0, 0, 420, 300, 70, 5);
        for (int i = 0; i < 24; ++i) {
            Shot s;
            s.width = 300; s.height = 300; s.stars = stars; s.noise = 10; s.seed = 40 + i;
            s.originX = (mosaic && i > 11 ? 110 : 0) + (i % 12) * 1.3; s.originY = (i % 12) * 0.7;
            s.sky = [i, mosaic](double x, double y, int c) { return (i % 12 == 5 && std::abs(y - 90) < 3 ? 8000.0 : 0.0) + 1000.0 + c * 200 + (mosaic && i > 11 ? 60 : 0) + x * 0.05; };
            if (mode != "mono") s.bayer = "GRBG";
            paths << dir.filePath(QString("l%1.fit").arg(i));
            QVERIFY(take(paths.last(), s));
            panels << (mosaic ? i / 12 : 0);
            Shot c = s;
            c.stars.clear();
            c.sky = [](double, double, int) { return 100.0; }; c.seed += 100;
            darks << dir.filePath(QString("d%1.fit").arg(i)); QVERIFY(take(darks.last(), c));
            c.sky = [](double, double, int) { return 50.0; }; c.seed += 100;
            bias << dir.filePath(QString("b%1.fit").arg(i)); QVERIFY(take(bias.last(), c));
            c.sky = [](double x, double, int) { return 5000.0 + x; }; c.originX = 0; c.seed += 100;
            flats << dir.filePath(QString("f%1.fit").arg(i)); QVERIFY(take(flats.last(), c));
        }
        const Outcome o = stack(paths, mode, combine, true, {}, { { "darks", darks }, { "flats", flats }, { "bias", bias } },
                                mosaic ? panels : QVariantList(), true);
        QVERIFY2(o.ok, qPrintable(o.error));
        const QList<int> seen = sketch(o.data);
        QCOMPARE(seen.size(), rough.size());
        for (int i = 0; i < seen.size(); ++i) {
            const double room = i % 2 ? std::max(3.0, rough[i] * 0.005) : 1.0;
            QVERIFY2(std::abs(seen[i] - rough[i]) <= room, qPrintable(QString("part %1: %2, not %3").arg(i / 2).arg(seen[i]).arg(rough[i])));
        }
#if defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64) && !defined(__FMA__)
        QCOMPARE(checksum(o.data), expected);
#endif
    }

#ifndef OLD_ENGINE
    void medianMasters_data()
    {
        QTest::addColumn<int>("count");
        QTest::newRow("odd") << 5;
        QTest::newRow("even") << 6;
    }

    void medianMasters()
    {
        QFETCH(int, count);
        QTemporaryDir dir;
        Shot light;
        light.width = 60; light.height = 50;
        QStringList lights, darks;
        for (int i = 0; i < 2; ++i) { lights << dir.filePath(QString("l%1.fit").arg(i)); QVERIFY(take(lights.last(), light)); }
        std::vector<std::vector<double>> values(3000);
        for (int i = 0; i < count; ++i) {
            Shot dark = light;
            dark.sky = [i](double x, double y, int) { return i == 2 ? 40000.0 : std::fmod((x * 7 + y * 13 + i * 31), 97.0); };
            for (int y = 0; y < 50; ++y) for (int x = 0; x < 60; ++x) values[size_t(y) * 60 + x].push_back(dark.sky(x, y, 0));
            darks << dir.filePath(QString("d%1.fit").arg(i));
            QVERIFY(take(darks.last(), dark));
        }
        const Outcome o = stack(lights, "mono", "average", false, { { "master", "median" } }, { { "darks", darks } });
        QVERIFY(o.ok);
        for (size_t p = 0; p < values.size(); ++p) {
            auto &v = values[p];
            std::sort(v.begin(), v.end());
            const double median = count % 2 ? v[count / 2] : (v[count / 2] + v[count / 2 - 1]) / 2;
            QVERIFY(std::abs(o.data.luma[p] - (1000.0 - median)) < 0.01);
        }
    }

    void drizzleSharpens_data()
    {
        QTest::addColumn<double>("scale");
        QTest::addColumn<QString>("combine");
        QTest::newRow("2 average") << 2.0 << "average";
        QTest::newRow("2 sigma")   << 2.0 << "sigma";
        QTest::newRow("1.5 sigma") << 1.5 << "sigma";
    }

    void drizzleSharpens()
    {
        QFETCH(double, scale); QFETCH(QString, combine);
        QTemporaryDir dir;
        const auto stars = scatter(25, 25, 230, 230, 40, 9, 26);
        QStringList paths;
        for (int i = 0; i < 24; ++i) {
            Shot s;
            s.width = s.height = 256; s.sigma = 0.75; s.stars = stars; s.noise = 2; s.seed = 900 + i;
            s.originX = i == 0 ? 0 : std::fmod(i * 0.618034, 1.0) * 3 - 1.5;
            s.originY = i == 0 ? 0 : std::fmod(i * 0.754878, 1.0) * 3 - 1.5;
            paths << dir.filePath(QString("l%1.fit").arg(i, 2, 10, QChar('0')));
            QVERIFY(take(paths.last(), s));
        }
        const Outcome plain = stack(paths, "mono", combine, true, {});
        const Outcome fine = stack(paths, "mono", combine, true, { { "drizzle", scale }, { "dropSize", 0.6 } });
        QVERIFY2(plain.ok && fine.ok, qPrintable(plain.error + fine.error));
        QCOMPARE(fine.data.width, int(std::ceil(256 * scale)));
        QVERIFY2(fine.warning.isEmpty(), qPrintable(fine.warning));
        double wide = 0, narrow = 0, flux = 0, truth = 0, off = 0;
        for (const Star &star : stars) {
            const Spot a = measure(plain.data.luma, plain.data.width, std::lround(star.x), std::lround(star.y), 5, 1000);
            const double ex = (star.x + 0.5) * scale - 0.5, ey = (star.y + 0.5) * scale - 0.5;
            const Spot b = measure(fine.data.luma, fine.data.width, std::lround(ex), std::lround(ey), int(5 * scale), 1000);
            wide += a.width; narrow += b.width / scale;
            flux += b.flux / (scale * scale); truth += star.peak * 2 * kPi * 0.75 * 0.75;
            off = std::max(off, std::hypot(b.x - ex, b.y - ey) / scale);
        }
        qInfo("width plain %.3f drizzled %.3f true 0.750, flux ratio %.4f, worst centre %.3f px", wide / 40, narrow / 40, flux / truth, off);
        QVERIFY(narrow < wide * 0.95);
        QVERIFY(std::abs(flux / truth - 1) < 0.01);
        QVERIFY(off < 0.1);
    }

    void drizzleRejectsTrails()
    {
        QTemporaryDir dir;
        const auto stars = scatter(20, 20, 180, 180, 30, 3);
        QStringList paths;
        for (int i = 0; i < 20; ++i) {
            Shot s;
            s.width = s.height = 200; s.stars = stars; s.noise = 5; s.seed = 60 + i;
            s.originX = std::fmod(i * 0.618, 1.0); s.originY = std::fmod(i * 0.755, 1.0);
            if (i == 7) s.sky = [](double, double y, int) { return std::abs(y - 100) < 1.5 ? 9000.0 : 1000.0; };
            paths << dir.filePath(QString("l%1.fit").arg(i));
            QVERIFY(take(paths.last(), s));
        }
        const Outcome rough = stack(paths, "mono", "average", true, { { "drizzle", 2 } });
        const Outcome clean = stack(paths, "mono", "sigma", true, { { "drizzle", 2 } });
        QVERIFY(rough.ok && clean.ok);
        std::vector<float> a, b;
        for (int x = 10; x < 390; ++x) { a.push_back(rough.data.luma[size_t(201) * rough.data.width + x]); b.push_back(clean.data.luma[size_t(201) * clean.data.width + x]); }
        std::sort(a.begin(), a.end()); std::sort(b.begin(), b.end());
        QVERIFY(a[190] > 1250);
        QVERIFY2(std::abs(b[190] - 1000) < 5, qPrintable(QString::number(b[190])));
    }

    void drizzleKeepsColoursApart()
    {
        for (const QString pattern : { "RGGB", "GRBG", "GBRG", "BGGR" }) {
            QTemporaryDir dir;
            const auto stars = scatter(20, 20, 140, 140, 25, 3);
            QStringList paths;
            for (int i = 0; i < 20; ++i) {
                Shot s;
                s.width = s.height = 160; s.bayer = pattern; s.stars = stars; s.sigma = 1.8;
                s.originX = i ? std::fmod(i * 0.618, 1.0) * 4 - 2 : 0; s.originY = i ? std::fmod(i * 0.755, 1.0) * 4 - 2 : 0;
                s.sky = [](double, double, int c) { return c * 1000.0; };
                paths << dir.filePath(QString("l%1.fit").arg(i));
                QVERIFY(take(paths.last(), s));
            }
            const Outcome o = stack(paths, "colorfull", "average", true, { { "drizzle", 2 }, { "dropSize", 1.0 } });
            QVERIFY2(o.ok, qPrintable(o.error));
            QCOMPARE(o.data.channels, 3);
            std::vector<float> r = o.data.r, g = o.data.g, b = o.data.b;
            for (auto *v : { &r, &g, &b }) std::nth_element(v->begin(), v->begin() + v->size() / 2, v->end());
            QVERIFY(std::abs(r[r.size() / 2] - 1000) < 1 && std::abs(g[g.size() / 2] - 2000) < 1 && std::abs(b[b.size() / 2] - 3000) < 1);
        }
    }

    void drizzleWarns()
    {
        QTemporaryDir dir;
        QStringList paths;
        for (int i = 0; i < 4; ++i) {
            Shot s;
            s.width = s.height = 100;
            paths << dir.filePath(QString("l%1.fit").arg(i));
            QVERIFY(take(paths.last(), s));
        }
        const Outcome o = stack(paths, "mono", "average", false, { { "drizzle", 2 }, { "dropSize", 0.4 } });
        QVERIFY(o.ok);
        QVERIFY(o.warning.contains("15"));
        for (const float v : o.data.luma) QVERIFY(std::abs(v - 1000) < 0.5);
    }

    void mosaicSeams()
    {
        QTemporaryDir dir;
        const auto stars = scatter(0, 0, 560, 320, 130, 21);
        const auto nebula = [](double x, double y) { return 300 * std::exp(-((x - 275) * (x - 275) + (y - 160) * (y - 160)) / (2 * 45.0 * 45.0)); };
        QStringList paths;
        QVariantList panels;
        for (int i = 0; i < 8; ++i) {
            const bool second = i > 3;
            Shot s;
            s.stars = stars; s.noise = 6; s.seed = 300 + i;
            s.originX = (second ? 180 : 0) + (i % 4) * 0.8; s.originY = (i % 4) * 0.6;
            s.sky = [=](double x, double y, int) { return 1000 + nebula(x, y) + (second ? 120 + 0.25 * (x - 390) - 0.2 * (y - 160) : 0); };
            paths << dir.filePath(QString("l%1.fit").arg(i));
            panels << (second ? 1 : 0);
            QVERIFY(take(paths.last(), s));
        }
        const auto error = [&](const Outcome &o, int x) {
            std::vector<float> misses;
            for (int y = 25; y < 295; ++y) misses.push_back(float(o.data.luma[size_t(y) * o.data.width + x] - 1000 - nebula(x, y)));
            std::nth_element(misses.begin(), misses.begin() + misses.size() / 2, misses.end());
            return double(misses[misses.size() / 2]);
        };
        const auto worstStep = [&](const Outcome &o) {
            double worst = 0;
            for (int x = 160; x < 340; ++x) worst = std::max(worst, std::abs(error(o, x + 3) - error(o, x)));
            return worst;
        };
        const Outcome plain = stack(paths, "mono", "average", true, {}, {}, panels);
        const Outcome good = stack(paths, "mono", "average", true, { { "feather", true }, { "gradients", true } }, {}, panels);
        const Outcome clipped = stack(paths, "mono", "sigma", true, { { "feather", true }, { "gradients", true } }, {}, panels);
        QVERIFY2(plain.ok && good.ok && clipped.ok, qPrintable(plain.error + good.error + clipped.error));
        qInfo("canvas %d x %d, note: %s", good.data.width, good.data.height, qPrintable(good.warning));
        qInfo("worst step plain %.2f, blended %.2f, blended and clipped %.2f; at far edge %.2f", worstStep(plain), worstStep(good), worstStep(clipped), error(good, 470));
        QVERIFY(plain.data.width > 480 && good.data.width > 480 && clipped.data.width > 480);
        const auto bend = [&](const Outcome &o) { return error(o, 275) - (error(o, 40) + (error(o, 470) - error(o, 40)) * 235 / 430); };
        QVERIFY(worstStep(plain) > 6);
        for (const Outcome *o : { &good, &clipped }) {
            QVERIFY(worstStep(*o) < 4);
            QVERIFY2(std::abs(bend(*o)) < 9, qPrintable(QString::number(bend(*o))));
        }
        const Outcome fine = stack(paths, "mono", "average", true, { { "feather", true }, { "gradients", true }, { "drizzle", 1.5 } }, {}, panels);
        QVERIFY2(fine.ok, qPrintable(fine.error));
        const double drizzled = average(fine.data.luma, fine.data.width, 60, 60, 75, 75), ordinary = average(good.data.luma, good.data.width, 40, 40, 50, 50),
                     flat = average(plain.data.luma, plain.data.width, 40, 40, 50, 50);
        QVERIFY2(std::abs(drizzled - ordinary) < 40 && std::abs(ordinary - flat) < 40, qPrintable(QString("%1 %2 %3").arg(drizzled).arg(ordinary).arg(flat)));
        qInfo("sky %.1f drizzled, %.1f evened, %.1f plain", drizzled, ordinary, flat);
    }

    void pointingMaps_data()
    {
        QTest::addColumn<double>("ra");
        QTest::addColumn<double>("dec");
        QTest::addColumn<double>("dRa");
        QTest::addColumn<double>("dDec");
        QTest::newRow("across zero hours") << 359.6 << 10.0 << 1.0 << 0.0;
        QTest::newRow("orion")    << 83.8 << -5.4 << 0.0 << 1.1;
        QTest::newRow("near pole") << 40.0 << 85.0 << 11.0 << 0.2;
        QTest::newRow("south")    << 201.3 << -47.0 << 1.2 << -0.7;
    }

    void pointingMaps()
    {
        QFETCH(double, ra); QFETCH(double, dec); QFETCH(double, dRa); QFETCH(double, dDec);
        constexpr int W = 1920, H = 1080;
        constexpr double scale = 2.4 / 3600;
        const auto header = [&](double r, double d, double turn) {
            const double c = std::cos(turn), s = std::sin(turn);
            return QHash<QString, QVariant> { { "NAXIS1", W }, { "CRVAL1", QString::number(r, 'g', 12) }, { "CRVAL2", QString::number(d, 'g', 12) },
                { "CRPIX1", "960.5" }, { "CRPIX2", "540.5" }, { "CD1_1", QString::number(-scale * c, 'g', 12) }, { "CD1_2", QString::number(scale * s, 'g', 12) },
                { "CD2_1", QString::number(scale * s, 'g', 12) }, { "CD2_2", QString::number(scale * c, 'g', 12) } };
        };
        const auto pixel = [&](double r, double d, double turn, double r0, double d0) {
            const auto unit = [](double a, double b) { a *= kPi / 180; b *= kPi / 180; return std::array<double, 3> { std::cos(b) * std::cos(a), std::cos(b) * std::sin(a), std::sin(b) }; };
            const auto dot = [](const auto &a, const auto &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
            const auto v = unit(r, d), z = unit(r0, d0), north = unit(r0, d0 + 90);
            const std::array<double, 3> east { -std::sin(r0 * kPi / 180), std::cos(r0 * kPi / 180), 0 };
            const double xi = dot(v, east) / dot(v, z) * 180 / kPi / scale, eta = dot(v, north) / dot(v, z) * 180 / kPi / scale;
            const double c = std::cos(turn), s = std::sin(turn);
            return QPointF(-c * xi + s * eta + 959.5, s * xi + c * eta + 539.5);
        };
        const double ra2 = ra + dRa, dec2 = dec + dDec;
        const auto a = SkyPlacement::read(header(ra, dec, 0.3), W, H), b = SkyPlacement::read(header(ra2 >= 360 ? ra2 - 360 : ra2, dec2, 0.1), W, H);
        QVERIFY(a.ok && b.ok && a.rotationKnown);
        const auto map = SkyPlacement::between(a, b, W, H);
        QVERIFY(map.ok);
        double worst = 0;
        for (int i = 0; i < 200; ++i) {
            const double r = ra2 + (std::fmod(i * 0.618, 1.0) - 0.5) * 1.1 / std::cos(dec2 * kPi / 180), d = dec2 + (std::fmod(i * 0.755, 1.0) - 0.5) * 0.6;
            const QPointF p = pixel(r, d, 0.3, ra, dec), q = pixel(r, d, 0.1, ra2, dec2);
            worst = std::max(worst, std::hypot(map.a * p.x() + map.b * p.y() + map.tx - q.x(), map.c * p.x() + map.d * p.y() + map.ty - q.y()));
        }
        qInfo("worst %.3f px", worst);
        QVERIFY(worst < 2.0);
    }

    void pointingTexts()
    {
        const auto at = [](const QString &ra, const QString &dec, const QString &rows = {}) {
            return SkyPlacement::read({ { "NAXIS1", 1920 }, { "OBJCTRA", ra }, { "OBJCTDEC", dec }, { "FOCALLEN", 250 }, { "XPIXSZ", 2.9 }, { "ROWORDER", rows } }, 960, 540);
        };
        const auto p = at("05 35 17.3", "-05 23 28");
        QVERIFY(p.ok && !p.rotationKnown);
        QVERIFY(std::abs(p.ra - 83.82208) < 1e-4 && std::abs(p.dec + 5.39111) < 1e-4);
        QVERIFY(std::abs(p.cd[1][1] * 3600 - 2 * 2.9 / 250 * 206.264806) < 1e-4);
        QVERIFY(at("5h35m17.3s", "-0:30:00", "TOP-DOWN").dec == -0.5);
        QVERIFY(at("83.8", "2", "TOP-DOWN").cd[1][1] < 0);
        QVERIFY(!at("", "").ok);
    }

    void panelsPlacedByPointing()
    {
        QTemporaryDir dir;
        constexpr double scale = 10.0 / 3600;
        const auto field = scatter(-20, -20, 1000, 340, 260, 33);
        const double turn = 0.35;
        const auto cards = [&](double middleX) {
            const double px = middleX - 160, xi = -scale * px, x = std::cos(turn) * xi, y = std::sin(turn) * xi;
            return SyntheticFits::numberCard("RA", QString::number(std::fmod(720 + std::atan2(x * kPi / 180, 1) * 180 / kPi, 360), 'f', 7))
                 + SyntheticFits::numberCard("DEC", QString::number(std::atan2(y * kPi / 180, std::hypot(1, x * kPi / 180)) * 180 / kPi, 'f', 7))
                 + SyntheticFits::numberCard("FOCALLEN", "206.264806") + SyntheticFits::numberCard("XPIXSZ", "10");
        };
        QStringList paths;
        QVariantList panels;
        const double origins[3] = { 0, 220, 620 };
        for (int i = 0; i < 6; ++i) {
            Shot s;
            s.originX = origins[i / 2]; s.stars = field; s.noise = 3; s.seed = 70 + i; s.cards = cards(origins[i / 2] + 160);
            paths << dir.filePath(QString("l%1.fit").arg(i));
            panels << i / 2;
            QVERIFY(take(paths.last(), s));
        }
        const Outcome without = stack(paths, "mono", "average", true, {}, {}, panels);
        const Outcome with = stack(paths, "mono", "average", true, { { "placeByPointing", true }, { "gradients", true }, { "feather", true } }, {}, panels);
        QVERIFY2(without.ok && with.ok, qPrintable(without.error + with.error));
        QVERIFY(without.data.width < 560);
        QVERIFY2(std::abs(with.data.width - 940) <= 4, qPrintable(QString::number(with.data.width)));
        const int down = (with.data.height - 320 + 1) / 2;
        double worst = 0;
        int seen = 0;
        for (const Star &star : field) {
            if (star.x < 640 || star.x > 915 || star.y < 25 || star.y > 295) continue;
            for (int shift = 0; shift <= down * 2; ++shift) {
                const Spot spot = measure(with.data.luma, with.data.width, star.x, star.y + shift, 6, 1000);
                if (std::hypot(spot.x - star.x, spot.y - star.y - shift) < 1.0) { worst = std::max(worst, std::hypot(spot.x - star.x, spot.y - star.y - shift)); ++seen; break; }
            }
        }
        qInfo("%d stars of the far panel found, canvas %d x %d", seen, with.data.width, with.data.height);
        QVERIFY(seen > 25);
        QVERIFY2(with.warning.contains("2") && with.warning.contains("6"), qPrintable(with.warning));
        QVERIFY(without.warning.contains("2"));
    }

    void sweptSky_data()
    {
        QTest::addColumn<bool>("pointed");
        QTest::addColumn<double>("dec");
        QTest::addColumn<bool>("topDown");
        QTest::newRow("cygnus") << true << 44.0 << false;
        QTest::newRow("cygnus, rows from the top") << true << 44.0 << true;
        QTest::newRow("near the pole") << true << 84.0 << false;
        QTest::newRow("south, across zero hours") << true << -47.0 << false;
        QTest::newRow("no positions recorded") << false << 44.0 << false;
    }

    void sweptSky()
    {
        QFETCH(bool, pointed); QFETCH(double, dec); QFETCH(bool, topDown);
        constexpr int W = 1080, H = 1920;
        constexpr double f = 51724, rad = kPi / 180;
        const double ra = dec < 0 ? 359.0 : 314.0;
        using V = std::array<double, 3>;
        const auto dot = [](const V &a, const V &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
        const auto to = [&](double r, double d) { r *= rad; d *= rad; return V { std::cos(d) * std::cos(r), std::cos(d) * std::sin(r), std::sin(d) }; };
        const auto see = [&](const V &star, double r, double d, double turn, double &x, double &y) {
            const V out = to(r, d), north = to(r, d + 90), east { -std::sin(r * rad), std::cos(r * rad), 0 };
            const double z = dot(star, out);
            if (z < 0.5) return false;
            const double e = -f * dot(star, east) / z, n = (topDown ? -1 : 1) * f * dot(star, north) / z;
            x = (W - 1) / 2.0 + e * std::cos(turn) - n * std::sin(turn);
            y = (H - 1) / 2.0 + e * std::sin(turn) + n * std::cos(turn);
            return x > 2 && y > 2 && x < W - 3 && y < H - 3;
        };
        QRandomGenerator random(77);
        const auto wobble = [&](double size) { return (random.generateDouble() + random.generateDouble() - 1) * size; };
        struct Point { V at; double flux; };
        std::vector<Point> sky;
        while (sky.size() < 3600) {
            const double d = dec + wobble(5), r = ra + wobble(6) / std::max(0.02, std::cos(d * rad));
            sky.push_back({ to(r, d), 100 / std::pow(random.generateDouble() + 0.01, 0.8) });
        }
        std::vector<SkyMosaic::Shot> shots;
        std::vector<std::vector<int>> truth;
        for (int i = 0; i < 160; ++i) {
            const double d = dec + (i / 16 - 4.5) * 0.35 + wobble(0.05), r = ra + ((i % 16) - 7.5) * 0.2 / std::cos(d * rad);
            const double turn = wobble(0.05) + (i % 7 == 3 ? kPi : 0) + (i > 100 ? 0.3 : 0);
            SkyMosaic::Shot shot;
            std::vector<std::pair<StarPoint, int>> seen;
            for (int s = 0; s < int(sky.size()); ++s) {
                double x, y;
                if (see(sky[size_t(s)].at, r, d, turn, x, y) && random.generateDouble() < 0.9)
                    seen.push_back({ { x + wobble(0.4), y + wobble(0.4), sky[size_t(s)].flux * (1 + wobble(0.3)) }, s });
            }
            for (int j = 0; j < 12; ++j) seen.push_back({ { random.generateDouble() * W, random.generateDouble() * H, 200 + 300 * random.generateDouble() }, -1 });
            if (i == 50) for (auto &s : seen) s = { { random.generateDouble() * W, random.generateDouble() * H, s.first.flux }, -1 };
            if (i == 51) seen.resize(3);
            if (i == 52) for (auto &s : seen) { s.first.x = random.generateDouble() * W; s.first.y = random.generateDouble() * H; s.second = -1; }
            std::sort(seen.begin(), seen.end(), [](const auto &a, const auto &b) { return a.first.flux > b.first.flux; });
            if (seen.size() > 150) seen.resize(150);
            truth.emplace_back();
            for (const auto &s : seen) { shot.stars.push_back(s.first); truth.back().push_back(s.second); }
            if (pointed)
                shot.pointing = SkyPlacement::read({ { "NAXIS1", W }, { "RA", QString::number(std::fmod(r + (i == 52 ? 60 : 0) + 360, 360) + wobble(0.01), 'f', 6) }, { "DEC", QString::number(d + wobble(0.01), 'f', 6) },
                    { "FOCALLEN", 150 }, { "XPIXSZ", 2.9 }, { "ROWORDER", topDown ? "TOP-DOWN" : "BOTTOM-UP" } }, W, H);
            shots.push_back(shot);
        }
        QElapsedTimer clock; clock.start();
        const auto layout = SkyMosaic::place(shots, 70, W, H, true, [](int, int) {}, [] { return false; });
        qInfo("%d placed, %d left out, canvas %d x %d, typical miss %.2f px, %lld ms", layout.byStars, layout.leftOut, layout.width, layout.height, layout.typicalMiss, clock.elapsed());
        QCOMPARE(layout.byStars, 157);
        QCOMPARE(layout.byPointing, 0);
        QVERIFY(!layout.views[50].ok && !layout.views[51].ok && !layout.views[52].ok);
        QVERIFY(layout.width < 6000 && layout.height < 6000);
        std::vector<QPointF> spots(sky.size(), QPointF(-1, -1));
        double worst = 0;
        for (size_t i = 0; i < shots.size(); ++i) {
            SkyMosaic::View back;
            if (!layout.views[i].ok || !layout.views[i].inverse(back)) continue;
            for (size_t s = 0; s < truth[i].size(); ++s) {
                if (truth[i][s] < 0) continue;
                double x, y;
                back.at(shots[i].stars[s].x, shots[i].stars[s].y, x, y);
                QVERIFY(x >= 0 && y >= 0 && x < layout.width && y < layout.height);
                QPointF &spot = spots[size_t(truth[i][s])];
                if (spot.x() < 0) spot = { x, y };
                else worst = std::max(worst, std::hypot(spot.x() - x, spot.y() - y));
            }
        }
        qInfo("worst disagreement between two photos of one star %.2f px", worst);
        QVERIFY(worst < 2.2);
        double far = 0;
        for (int s = 0; s < 3000; ++s) {
            const size_t a = size_t(random.bounded(int(sky.size()))), b = size_t(random.bounded(int(sky.size())));
            if (spots[a].x() < 0 || spots[b].x() < 0) continue;
            const auto ray = [&](const QPointF &p) { return V { (p.x() - layout.middleX) / f, (p.y() - layout.middleY) / f, 1 }; };
            const V u = ray(spots[a]), v = ray(spots[b]);
            const double angle = std::acos(std::min(1.0, dot(u, v) / std::sqrt(dot(u, u) * dot(v, v)))), real = std::acos(std::min(1.0, dot(sky[a].at, sky[b].at)));
            far = std::max(far, std::abs(angle - real) * f);
        }
        qInfo("worst error in the distance between any two stars %.2f px", far);
        QVERIFY(far < (pointed ? 4 : 12));
    }

    void bestPhotosCountMore()
    {
        QTemporaryDir dir;
        const auto stars = scatter(10, 10, 300, 300, 60, 8);
        QStringList paths;
        for (int i = 0; i < 16; ++i) {
            Shot s;
            s.stars = stars; s.seed = 900 + i;
            const bool poor = i % 4 == 3;
            s.noise = poor ? 90 : 12;
            s.sigma = poor ? 2.3 : 1.5;
            s.sky = [poor](double, double, int) { return poor ? 1600.0 : 1000.0; };
            paths << dir.filePath(QString("p%1.fit").arg(i));
            QVERIFY(take(paths.last(), s));
        }
        const auto grain = [](const FitsColorData &d) {
            std::vector<float> v(d.luma);
            std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
            const double middle = v[v.size() / 2];
            for (float &x : v) x = std::abs(x - float(middle));
            std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
            return std::pair<double, double>(middle, v[v.size() / 2]);
        };
        const Outcome plain = stack(paths, "mono", "average", true, {});
        const Outcome best = stack(paths, "mono", "average", true, { { "favourBest", true } });
        QVERIFY(plain.ok && best.ok);
        QVERIFY2(grain(best.data).second < grain(plain.data).second * 0.7, qPrintable(QString("%1 %2").arg(grain(best.data).second).arg(grain(plain.data).second)));
        QVERIFY2(std::abs(grain(best.data).first - 1000.0) < 15, "the sky was not evened out between the photos");

        StackingService service;
        QSignalSpy done(&service, &StackingService::finished);
        service.integrate(paths, paths.first(), "Test", true, "sigma", "mono", false, {}, {}, false, { { "keepBest", 75 }, { "favourBest", true } });
        QVERIFY(done.wait(40000));
        QVERIFY2(done[0][0].toBool(), qPrintable(service.lastError()));
        QCOMPARE(service.framesUsed(), 12);
        QVERIFY(grain(FitsPixelReader::readColor(service.resultPath(), true, true)).second < grain(plain.data).second * 0.6);
    }

    void cometFollowed_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("bayer");
        QTest::addColumn<bool>("topFirst");
        QTest::newRow("mono") << "mono" << "" << false;
        QTest::newRow("full colour") << "colorfull" << "GRBG" << false;
        QTest::newRow("half colour") << "color" << "GRBG" << false;
        QTest::newRow("Seestar") << "mono" << "" << true;
        QTest::newRow("Seestar, full colour") << "colorfull" << "GRBG" << true;
    }

    void cometFollowed()
    {
        QFETCH(QString, mode); QFETCH(QString, bayer); QFETCH(bool, topFirst);
        QTemporaryDir dir;
        const auto stars = scatter(-20, -20, 440, 440, 70, 12, 40);
        const double perPhoto[2] = { 4.0, -2.5 }, start[2] = { 170, 130 };
        QStringList paths;
        QVariantMap marks[2];
        for (int i = 0; i < 12; ++i) {
            Shot s;
            s.width = s.height = 420; s.stars = stars; s.noise = 6; s.seed = 60 + i; s.bayer = bayer; s.sigma = 1.8;
            s.originX = i * 0.8; s.originY = -i * 0.5;
            const double cx = start[0] + perPhoto[0] * i, cy = start[1] + perPhoto[1] * i;
            s.sky = [cx, cy](double x, double y, int) { return 1000.0 + 2500.0 * std::exp(-((x - cx) * (x - cx) + (y - cy) * (y - cy)) / 40.0); };
            s.cards = SyntheticFits::textCard("DATE-OBS", QString("2025-01-05T22:%1:30.123456").arg(i * 3, 2, 10, QChar('0')));
            if (topFirst) s.cards += SyntheticFits::textCard("INSTRUME", "Seestar S30");
            paths << dir.filePath(QString("c%1.fit").arg(i));
            QVERIFY(take(paths.last(), s));
            if (i == 0 || i == 11)
                marks[i ? 1 : 0] = { { "path", paths.last() }, { "x", (cx - s.originX + 3.0) / 420.0 }, { "y", topFirst ? (cy - s.originY - 2.5) / 420.0 : 1.0 - (cy - s.originY - 2.5) / 420.0 } };
        }
        for (const QVariantMap &mark : marks) {
            const QImage shown = PictureMaker::make(mark["path"].toString(), PictureMaker::Look::from("d=3")).convertToFormat(QImage::Format_Grayscale8);
            const auto light = [&](double down) { return qGray(shown.pixel(int(mark["x"].toDouble() * shown.width()), int(down * shown.height()))); };
            QVERIFY2(light(mark["y"].toDouble()) > light(1.0 - mark["y"].toDouble()) + 60, "the marked spot is not where the comet is shown");
        }
        const QVariantMap options { { "comet", QVariantMap { { "first", marks[0] }, { "last", marks[1] } } } };
        const Outcome o = stack(paths, mode, "average", true, options);
        QVERIFY2(o.ok, qPrintable(o.error));
        const double scale = mode == "color" ? 0.5 : 1.0;
        const Spot head = measure(o.data.luma, o.data.width, start[0] * scale, start[1] * scale, int(14 * scale), 1000);
        QVERIFY2(std::hypot(head.x - start[0] * scale, head.y - start[1] * scale) < 1.6, qPrintable(QString("comet at %1 %2").arg(head.x).arg(head.y)));
        const double peak = *std::max_element(o.data.luma.begin(), o.data.luma.end());
        QVERIFY2(o.data.luma[size_t(std::lround(start[1] * scale)) * o.data.width + size_t(std::lround(start[0] * scale))] > 1000 + 2500 * 0.8,
                 qPrintable(QString("the comet is blurred, peak %1").arg(peak)));
        const Outcome still = stack(paths, mode, "average", true, {});
        QVERIFY(still.data.luma[size_t(std::lround(start[1] * scale)) * still.data.width + size_t(std::lround(start[0] * scale))] < 1000 + 2500 * 0.5);

        QVariantMap same = options["comet"].toMap();
        same["last"] = same["first"];
        const Outcome bad = stack(paths, mode, "average", true, { { "comet", same } });
        QVERIFY(!bad.ok && !bad.error.isEmpty());
    }

    void stacksComeOutTheSameWayRound()
    {
        using namespace SyntheticFits;
        const QByteArray position = numberCard("CRVAL1", "270.0") + numberCard("CRVAL2", "10.0") + numberCard("CRPIX1", "150.5") + numberCard("CRPIX2", "140.5")
                                  + numberCard("CD1_1", "-0.001") + numberCard("CD2_2", "-0.001");
        const QByteArray seestar = textCard("CREATOR", "ZWO Seestar S30") + textCard("INSTRUME", "Seestar S30");
        const QByteArray camera = textCard("INSTRUME", "ZWO ASI533MC"), top = textCard("ROWORDER", "TOP-DOWN");
        for (const QByteArray &cards : { seestar, seestar + position, QByteArray(), camera, camera + top, camera + position, seestar + textCard("PROGRAM", "Siril 1.2.6") })
            for (const bool mosaic : { false, true }) {
                QTemporaryDir dir;
                const auto stars = scatter(-20, -20, 480, 320, 90, 12, 40);
                QStringList paths;
                QVariantList panels;
                for (int i = 0; i < 6; ++i) {
                    Shot s;
                    s.width = 300; s.height = 280; s.stars = stars; s.noise = 5; s.seed = 90 + i; s.originX = mosaic && i > 2 ? 120 : i; s.cards = cards;
                    paths << dir.filePath(QString("w%1.fit").arg(i));
                    panels << (mosaic && i > 2 ? 1 : 0);
                    QVERIFY(take(paths.last(), s));
                }
                const Outcome o = stack(paths, "mono", "average", true, {}, {}, mosaic ? panels : QVariantList());
                QVERIFY2(o.ok, qPrintable(o.error));
                const bool photo = SkyPlacement::topRowFirst(FitsParser::parseHeader(paths.first())), made = SkyPlacement::topRowFirst(FitsParser::parseHeader(o.path));
                QVERIFY(photo || !cards.startsWith(seestar) || cards.contains("Siril"));
                QVERIFY2(photo == made, qPrintable(QString("photo %1, stack %2, %3").arg(photo).arg(made).arg(QString::fromLatin1(cards).simplified())));
            }
    }

    void libraryMatching()
    {
        QTemporaryDir dir;
        using SyntheticFits::numberCard, SyntheticFits::textCard;
        const auto make = [&](const QString &name, const QString &kind, double exposure, double temperature, const QString &filter,
                              const QString &camera, int gain, int size, const QString &date) {
            Shot s;
            s.width = s.height = size;
            s.cards = textCard("IMAGETYP", kind) + numberCard("EXPTIME", QString::number(exposure)) + numberCard("CCD-TEMP", QString::number(temperature))
                    + textCard("FILTER", filter) + textCard("INSTRUME", camera) + numberCard("GAIN", QString::number(gain)) + textCard("DATE-OBS", date);
            const QString path = dir.filePath(name);
            return take(path, s) ? path : QString();
        };
        const QString light = make("M 1/lights/l.fit", "Light", 10, 20, "LP", "CamA", 80, 40, "2026-03-10T03:00:00");
        const QString dark  = make("cal/good_d.fit", "Dark", 10, 22, "", "CamA", 80, 40, "2026-01-01T03:00:00");
        const QString zero  = make("cal/good_z.fit", "Bias", 0, 20, "", "CamA", 80, 40, "2026-01-01T03:00:00");
        const QString flat  = make("cal/good_f.fit", "Flat", 1, 20, "LP", "CamA", 80, 40, "2026-03-11T03:00:00");
        QStringList library { dark, zero, flat,
            make("cal/f_old.fit", "Flat", 1, 20, "LP", "CamA", 80, 40, "2025-03-11T03:00:00"), make("cal/f_filter.fit", "Flat", 1, 20, "IR", "CamA", 80, 40, "2026-03-10T03:00:00"),
            make("cal/d_long.fit", "Dark", 30, 20, "", "CamA", 80, 40, "2026-03-10T03:00:00"), make("cal/d_cold.fit", "Dark", 10, -10, "", "CamA", 80, 40, "2026-03-10T03:00:00"),
            make("cal/d_cam.fit", "Dark", 10, 20, "", "CamB", 80, 40, "2026-03-10T03:00:00"), make("cal/d_gain.fit", "Dark", 10, 20, "", "CamA", 200, 40, "2026-03-10T03:00:00"),
            make("cal/d_size.fit", "Dark", 10, 20, "", "CamA", 80, 44, "2026-03-10T03:00:00"), make("cal/not_a_dark.fit", "Light", 10, 20, "", "CamA", 80, 40, "2026-03-10T03:00:00") };
        StackingService service;
        QVariantMap found = service.autoMatchCalibration({ light }, library);
        QCOMPARE(found["darks"].toStringList(), QStringList(dark));
        QCOMPARE(found["bias"].toStringList(), QStringList(zero));
        QCOMPARE(found["flats"].toStringList(), QStringList(flat));
        QCOMPARE(found["flatsFrom"].toString(), QString("library"));
        QVERIFY(service.autoMatchCalibration({ light })["darks"].toStringList().isEmpty());
        const QString beside = make("M 1/darks/near.fit", "", 10, 20, "", "CamA", 80, 40, "2024-01-01T03:00:00");
        const QString zeros = make("M 1/bias/z.fit", "Zero", 0, 20, "", "CamA", 80, 40, "2024-01-01T03:00:00");
        found = service.autoMatchCalibration({ light }, library);
        QCOMPARE(found["darks"].toStringList(), QStringList(beside));
        QCOMPARE(found["darksFrom"].toString(), QString("beside"));
        QCOMPARE(found["bias"].toStringList(), QStringList(zeros));
        QCOMPARE(found["flatsFrom"].toString(), QString("library"));
    }

    void cancelEverywhere()
    {
        QTemporaryDir dir;
        const auto stars = scatter(0, 0, 900, 600, 200, 4);
        QStringList paths;
        QVariantList panels;
        for (int i = 0; i < 8; ++i) {
            Shot s;
            s.width = 640; s.height = 600; s.stars = stars; s.noise = 5; s.seed = i; s.originX = i > 3 ? 260 : 0;
            paths << dir.filePath(QString("l%1.fit").arg(i));
            panels << i / 4;
            QVERIFY(take(paths.last(), s));
        }
        const QVariantMap options { { "drizzle", 2 }, { "feather", true }, { "gradients", true }, { "placeByPointing", true }, { "master", "median" } };
        for (const QString &phase : { "Master dark", "Finding the stars", "Placing the photos on the sky", "Measuring the sky", "Measuring", "Combining", "Drizzling", "Writing" }) {
            StackingService service;
            QSignalSpy done(&service, &StackingService::finished);
            QElapsedTimer since;
            connect(&service, &StackingService::progressChanged, &service, [&] {
                if (service.phase() == StackingService::tr(phase.toUtf8().constData()) && !since.isValid()) { service.cancel(); since.start(); }
            });
            service.integrate(paths, paths.first(), "Test", true, "sigma", "mono", false, { { "darks", paths } }, panels, true, options);
            QVERIFY(done.wait(40000));
            QVERIFY2(since.isValid(), qPrintable(phase + " never seen"));
            QVERIFY2(since.elapsed() < 1500, qPrintable(QString("%1 took %2 ms").arg(phase).arg(since.elapsed())));
            QVERIFY(!done[0][0].toBool() && service.stopped() && service.resultPath().isEmpty());
            QVERIFY2(!QFileInfo::exists(dir.filePath("stacked")), qPrintable(phase + " left the folder"));
        }
    }

    void stoppedAtAnyMoment_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *kind : { "ordinary", "median", "comet", "mosaic" }) QTest::newRow(kind) << kind;
    }
    void stoppedAtAnyMoment()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        const bool mosaic = kind == "mosaic";
        const auto stars = scatter(0, 0, 460, 280, 110, 14);
        QStringList paths;
        for (int i = 0; i < 8; ++i) {
            Shot s;
            s.width = 300; s.height = 280; s.stars = stars; s.noise = 5; s.seed = 30 + i; s.originX = mosaic && i > 3 ? 140 : i % 3;
            s.cards = SyntheticFits::textCard("DATE-OBS", QString("2026-05-01T00:0%1:00").arg(i));
            paths << dir.filePath(QString("l%1.fit").arg(i));
            QVERIFY(take(paths.last(), s));
        }
        QVariantMap options { { "drizzle", 2 }, { "favourBest", true }, { "keepBest", 75 }, { "gradients", true }, { "feather", true } };
        if (kind == "median") options["master"] = "median";
        if (kind == "comet") options["comet"] = QVariantMap { { "first", QVariantMap { { "path", paths[0] }, { "x", 0.5 }, { "y", 0.5 } } },
                                                              { "last", QVariantMap { { "path", paths[7] }, { "x", 0.52 }, { "y", 0.5 } } } };
        const QVariantMap masters = kind == "comet" ? QVariantMap() : QVariantMap { { "darks", paths } };
        const auto begin = [&](StackingService &service) {
            service.integrate(paths, paths.first(), "Test", true, "sigma", "mono", false, masters, mosaic ? QVariantList(8, 0) : QVariantList(), mosaic, options);
        };
        const auto leftovers = [&] { return QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size() - 8; };

        StackingService service;
        QSignalSpy done(&service, &StackingService::finished);
        QElapsedTimer clock;
        clock.start();
        begin(service);
        QVERIFY(done.wait(40000));
        QVERIFY2(done[0][0].toBool(), qPrintable(service.lastError()));
        QVERIFY(!service.stopped());
        const qint64 whole = clock.elapsed();
        const int used = service.framesUsed();
        QVERIFY(QDir(dir.filePath("stacked")).removeRecursively());
        int stopped = 0;
        for (int round = 0; round < 6; ++round) {
            done.clear();
            begin(service);
            QTest::qWait(int(QRandomGenerator::global()->bounded(whole + 1)));
            if (!service.isStacking()) {
                QVERIFY(QDir(dir.filePath("stacked")).removeRecursively());
                continue;
            }
            clock.start();
            service.cancel();
            QVERIFY(!done.isEmpty() || done.wait(10000));
            QVERIFY2(clock.elapsed() < 1500, qPrintable(QString::number(clock.elapsed())));
            QVERIFY(service.stopped() && !service.isStacking() && service.resultPath().isEmpty());
            QCOMPARE(leftovers(), 0);
            ++stopped;
        }
        QVERIFY(stopped > 0);
        done.clear();
        begin(service);
        QVERIFY(done.wait(40000));
        QVERIFY2(done[0][0].toBool(), qPrintable(service.lastError()));
        QCOMPARE(service.framesUsed(), used);
        QVERIFY(!service.stopped());
        QCOMPARE(leftovers(), 1);
    }

    void worksWhileOtherJobsWait()
    {
        QTemporaryDir dir;
        const auto stars = scatter(0, 0, 300, 280, 60, 14);
        QStringList paths;
        for (int i = 0; i < 6; ++i) {
            Shot s;
            s.width = 300; s.height = 280; s.stars = stars; s.noise = 5; s.seed = 30 + i; s.originX = i % 3;
            paths << dir.filePath(QString("l%1.fit").arg(i));
            QVERIFY(take(paths.last(), s));
        }
        QThreadPool &shared = *QThreadPool::globalInstance();
        QSemaphore go;
        const int busy = shared.maxThreadCount();
        for (int i = 0; i < busy; ++i) shared.start([&go] { go.acquire(); });
        const auto release = qScopeGuard([&] { go.release(busy); shared.waitForDone(); });

        StackingService service;
        QSignalSpy done(&service, &StackingService::finished), found(&service, &StackingService::calibrationFound);
        const auto begin = [&] { service.integrate(paths, paths.first(), "Test", true, "sigma", "mono", false, {}, {}, false, { { "drizzle", 2 } }); };
        begin();
        QVERIFY(done.wait(20000));
        QVERIFY2(done[0][0].toBool(), qPrintable(service.lastError()));
        begin();
        service.cancel();
        QVERIFY(done.size() == 2 || done.wait(1000));
        QVERIFY(service.stopped());
        service.searchCalibration(paths, {});
        QVERIFY(found.wait(5000));

        FitsScanner scanner;
        QSignalSpy scanned(&scanner, &FitsScanner::scanCompleted);
        scanner.scanDirectory(dir.path());
        QVERIFY(scanned.wait(5000));
    }

    void groupsPhotosAcrossZeroHours_data()
    {
        QTest::addColumn<double>("middle");
        for (const double middle : { 180.0, 0.0, 359.95, 0.05 }) QTest::newRow(qPrintable(QString::number(middle))) << middle;
    }
    void groupsPhotosAcrossZeroHours()
    {
        QFETCH(double, middle);
        QFile page(QFINDTESTDATA("../qml/StackingView.qml"));
        QVERIFY(page.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString text = QString::fromUtf8(page.readAll());
        QString code;
        for (const char *name : { "angSep", "clusterIds" }) {
            const auto found = QRegularExpression(QString("^    function %1\\(.*?^    \\}$").arg(name),
                                                  QRegularExpression::MultilineOption | QRegularExpression::DotMatchesEverythingOption).match(text);
            QVERIFY(found.hasMatch());
            code += found.captured() + '\n';
        }
        QJSEngine engine;
        QVERIFY(!engine.evaluate(code).isError());
        QJSValue places = engine.newObject(), paths = engine.newArray();
        for (int i = 0; i < 40; ++i) {
            const double ra = middle + (i % 2 ? 0.5 : 0.0) + (i / 2 % 2 ? 0.08 : -0.08) + (i % 5) * 0.002;
            QJSValue place = engine.newObject();
            place.setProperty("ra", std::fmod(ra + 360, 360));
            place.setProperty("dec", 10.0);
            places.setProperty(QString::number(i), place);
            paths.setProperty(quint32(i), QString::number(i));
        }
        engine.globalObject().setProperty("places", places);
        engine.evaluate("var metadataModel = { pointingsForPaths: function(paths) { return places } }");
        const QJSValue result = engine.evaluate("clusterIds").call({ paths });
        QVERIFY2(!result.isError(), qPrintable(result.toString()));
        QCOMPARE(result.property("count").toInt(), 2);
        QCOMPARE(result.property("significant").toInt(), 2);
        for (int i = 0; i < 40; ++i) QCOMPARE(result.property("ids").property(quint32(i)).toInt(), i % 2);
        QVERIFY(std::abs(result.property("wide").toNumber() - 0.5 * std::cos(10 * std::acos(-1.0) / 180)) < 0.01);
    }

    void searchCanBeStopped()
    {
        QTemporaryDir dir;
        QStringList lights, darks;
        Shot s;
        s.width = s.height = 40;
        s.cards = SyntheticFits::numberCard("EXPTIME", "10.0");
        for (int i = 0; i < 3; ++i) { lights << dir.filePath(QString("M 1/lights/l%1.fit").arg(i)); QVERIFY(take(lights.last(), s)); }
        for (int i = 0; i < 600; ++i) { darks << dir.filePath(QString("M 1/darks/d%1.fit").arg(i)); QVERIFY(take(darks.last(), s)); }
        StackingService service;
        QSignalSpy found(&service, &StackingService::calibrationFound);
        service.searchCalibration(lights, {});
        QVERIFY(service.searching());
        QVERIFY(found.wait(20000));
        QVERIFY(!service.searching() && !found[0][1].toBool());
        QCOMPARE(found[0][0].toMap(), service.autoMatchCalibration(lights));
        QCOMPARE(found[0][0].toMap()["darks"].toStringList().size(), 600);

        service.searchCalibration(lights, {});
        service.stopSearch();
        QVERIFY(found.wait(5000));
        QVERIFY(found[1][1].toBool() && found[1][0].toMap().isEmpty() && !service.searching());

        service.searchCalibration(lights, {});
        service.searchCalibration(lights, {});
        QVERIFY(found.wait(20000));
        QTest::qWait(200);
        QCOMPARE(found.size(), 3);
        QVERIFY(!found[2][1].toBool());

        const auto closing = std::make_unique<StackingService>();
        closing->searchCalibration(lights, {});
    }

    void everyPlaceKeepsItsShare_data()
    {
        QTest::addColumn<int>("keep");
        for (const int keep : { 95, 90, 75, 50 }) QTest::newRow(qPrintable(QString::number(keep))) << keep;
    }
    void everyPlaceKeepsItsShare()
    {
        QFETCH(int, keep);
        std::vector<SkyMosaic::View> views;
        std::vector<double> scores;
        std::vector<int> place;
        QRandomGenerator random(7);
        for (int p = 0; p < 12; ++p)
            for (int i = 0; i < 8; ++i) {
                SkyMosaic::View v;
                v.ok = true;
                v.m[2] = -(p % 4) * 240.0 - random.generateDouble() * 8;
                v.m[5] = -(p / 4) * 240.0 - random.generateDouble() * 8;
                views.push_back(v);
                scores.push_back(p == 5 ? 0.2 + 0.01 * i : p == 6 && i < 7 ? 0.3 : 0.9 + 0.2 * random.generateDouble());
                place.push_back(p);
            }
        const std::vector<int> out = SkyMosaic::weakest(views, scores, 300, 300, 1040, 800, keep, 0);
        QVERIFY(std::find(out.begin(), out.end(), 0) == out.end());
        QVERIFY(int(out.size()) <= 96 * (100 - keep) / 100);
        std::vector<int> dropped(12, 0);
        for (const int i : out) ++dropped[size_t(place[size_t(i)])];
        const int share = 8 - int(std::lround(8 * keep / 100.0));
        for (int p = 0; p < 12; ++p) QVERIFY2(dropped[size_t(p)] <= share + 1, qPrintable(QString("place %1 lost %2 of 8").arg(p).arg(dropped[size_t(p)])));
        if (keep <= 75) QVERIFY2(int(out.size()) >= 96 * (100 - keep) / 100 * 3 / 4, qPrintable(QString::number(out.size())));
        if (keep == 75) QVERIFY(dropped[5] >= 1 && dropped[6] >= 1);
    }

    void brokenPixels_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("combine");
        QTest::addColumn<bool>("endless");
        QTest::addColumn<bool>("mosaic");
        QTest::addColumn<double>("drizzle");
        for (const bool endless : { true, false })
            for (const char *combine : { "average", "sigma" }) {
                const QByteArray name = QByteArray(endless ? "endless " : "missing ") + combine;
                QTest::newRow(name + " mono") << "mono" << combine << endless << false << 1.0;
                QTest::newRow(name + " colour") << "colorfull" << combine << endless << false << 1.0;
                QTest::newRow(name + " mosaic") << "mono" << combine << endless << true << 1.0;
                QTest::newRow(name + " drizzle") << "mono" << combine << endless << false << 2.0;
            }
    }

    void brokenPixels()
    {
        QFETCH(QString, mode); QFETCH(QString, combine); QFETCH(bool, endless); QFETCH(bool, mosaic); QFETCH(double, drizzle);
        QTemporaryDir dir;
        const double bad = endless ? std::numeric_limits<double>::infinity() : std::numeric_limits<double>::quiet_NaN();
        const QStringList paths = shots(dir, 9, [&](Shot &s, int i) {
            if (mode != "mono") s.bayer = "GRBG";
            if (i == 4) s.sky = [bad](double x, double y, int) { return x >= 100 && x < 130 && y >= 200 && y < 205 ? bad : 1000.0; };
        });
        QVariantList panels;
        if (mosaic) for (int i = 0; i < 9; ++i) panels << i % 2;
        const Outcome o = stack(paths, mode, combine, true, { { "drizzle", drizzle }, { "favourBest", true } }, {}, panels);
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.used, 9);
        for (const auto *plane : { &o.data.luma, &o.data.r, &o.data.g, &o.data.b })
            QVERIFY(std::all_of(plane->begin(), plane->end(), [](float v) { return std::isfinite(v); }));
        const double at = drizzle;
        QVERIFY(std::abs(average(o.data.luma, o.data.width, int(104 * at), int(201 * at), int(126 * at), int(204 * at)) - middleOf(o.data.luma)) < 400);
    }

    void fewPhotosLoseTrails_data()
    {
        QTest::addColumn<int>("photos");
        QTest::addColumn<int>("trails");
        QTest::addColumn<bool>("drizzled");
        QTest::newRow("4") << 4 << 1 << false;
        QTest::newRow("6") << 6 << 1 << false;
        QTest::newRow("10") << 10 << 1 << false;
        QTest::newRow("10 drizzled") << 10 << 1 << true;
        QTest::newRow("20 with two at one place") << 20 << 2 << false;
        QTest::newRow("20 with three at one place") << 20 << 3 << false;
    }

    void fewPhotosLoseTrails()
    {
        QFETCH(int, photos); QFETCH(int, trails); QFETCH(bool, drizzled);
        QTemporaryDir dir;
        const QStringList paths = shots(dir, photos, [&](Shot &s, int i) {
            const bool trail = i >= 1 && i <= trails;
            s.sky = [trail](double, double y, int) { return 1000.0 + (trail && y >= 150 && y < 154 ? 3000.0 : 0.0); };
        });
        const QVariantMap options { { "drizzle", drizzled ? 2.0 : 1.0 } };
        const Outcome plain = stack(paths, "mono", "average", true, options);
        const Outcome clipped = stack(paths, "mono", "sigma", true, options);
        QVERIFY(plain.ok && clipped.ok);
        const int row = drizzled ? 304 : 152;
        QVERIFY(rowMiddle(plain.data, row) - middleOf(plain.data.luma) > 100);
        QVERIFY2(std::abs(rowMiddle(clipped.data, row) - middleOf(clipped.data.luma)) < 12, qPrintable(QString::number(rowMiddle(clipped.data, row))));
        QVERIFY(!clipped.warning.contains("fewer than 4"));
        QVERIFY(stack(paths.mid(0, 3), "mono", "sigma", true, {}).warning.contains("fewer than 4"));
    }

    void fewDarksLoseSpikes()
    {
        QTemporaryDir dir;
        const QStringList lights = shots(dir, 5);
        const QStringList darks = shots(dir, 7, [](Shot &s, int i) {
            s.stars.clear(); s.noise = 3;
            s.sky = [i](double x, double y, int) { return 200.0 + (i == 2 && x >= 40 && x < 44 && y >= 60 && y < 64 ? 30000.0 : 0.0); };
        }, "darks");
        const Outcome o = stack(lights, "mono", "average", false, { { "master", "clip" } }, { { "darks", darks } });
        QVERIFY(o.ok);
        QVERIFY2(std::abs(average(o.data.luma, o.data.width, 40, 60, 44, 64) - average(o.data.luma, o.data.width, 40, 66, 44, 70)) < 30, "a spike in one dark is left in the picture");
    }

    void brighterPhotoIsEvened()
    {
        QTemporaryDir dir;
        const QStringList paths = shots(dir, 12, [](Shot &s, int i) { s.sky = [i](double, double, int) { return i == 5 ? 1600.0 : 1000.0; }; });
        for (const bool align : { true, false }) {
            const Outcome o = stack(paths, "mono", "average", align, {});
            QVERIFY(o.ok);
            QVERIFY2(std::abs(middleOf(o.data.luma) - 1000.0) < 5, qPrintable(QString::number(middleOf(o.data.luma))));
        }
    }

    void leftOutPhotosAreCounted()
    {
        QTemporaryDir dir;
        QStringList paths = shots(dir, 6);
        QVERIFY(!stack(paths, "mono", "average", true, {}).warning.contains("could not be used"));
        QFile broken(dir.filePath("broken.fit"));
        QVERIFY(broken.open(QIODevice::WriteOnly) && broken.write("nothing") == 7);
        broken.close();
        paths << broken.fileName() << dir.filePath("gone.fit");
        const Outcome o = stack(paths, "mono", "average", true, {});
        QVERIFY(o.ok);
        QCOMPARE(o.used, 6);
        QVERIFY2(o.warning.contains("2 of 8"), qPrintable(o.warning));
    }

    void keepBestWithFewPhotos()
    {
        QTemporaryDir dir;
        const QStringList paths = shots(dir, 4, [](Shot &s, int i) { if (i == 2) { s.noise = 60; s.sigma = 2.4; } });
        const Outcome four = stack(paths, "mono", "average", true, { { "keepBest", 75 } });
        QVERIFY(four.ok);
        QCOMPARE(four.used, 3);
        QCOMPARE(four.setAside, 1);
        QVERIFY(!four.warning.contains("could not be used"));
        const Outcome two = stack(paths.mid(0, 2), "mono", "average", true, { { "keepBest", 50 } });
        QVERIFY(two.ok);
        QCOMPARE(two.setAside, 0);
    }

    void coloursLineUp_data()
    {
        QTest::addColumn<QString>("pattern");
        QTest::addColumn<double>("drizzle");
        for (const char *pattern : { "RGGB", "GRBG", "GBRG", "BGGR" })
            for (const double drizzle : { 1.0, 2.0 })
                QTest::newRow(qPrintable(QString("%1 %2").arg(pattern).arg(drizzle))) << pattern << drizzle;
    }

    void coloursLineUp()
    {
        QFETCH(QString, pattern); QFETCH(double, drizzle);
        QTemporaryDir dir;
        const QStringList paths = shots(dir, 6, [&](Shot &s, int i) {
            s.bayer = pattern; s.sigma = 3.2; s.noise = 1; s.originX = i * 1.3; s.originY = i * 0.7;
            s.stars = { { 60, 60, 9000 }, { 160, 70, 7000 }, { 250, 100, 8000 }, { 80, 170, 9000 }, { 170, 180, 6000 }, { 260, 200, 9000 }, { 100, 260, 7000 }, { 200, 265, 8000 } };
        });
        const Outcome o = stack(paths, "color", "average", true, { { "drizzle", drizzle } });
        QVERIFY2(o.ok, qPrintable(o.error));
        for (const auto &[x, y] : { std::pair(60.0, 60.0), std::pair(260.0, 200.0), std::pair(170.0, 180.0) }) {
            const double cx = ((x + 0.5) / 2) * drizzle - 0.5, cy = ((y + 0.5) / 2) * drizzle - 0.5;
            for (const auto *plane : { &o.data.r, &o.data.g, &o.data.b }) {
                const Spot spot = measure(*plane, o.data.width, cx, cy, int(7 * drizzle), middleOf(*plane));
                QVERIFY2(std::hypot(spot.x - cx, spot.y - cy) < 0.12 * drizzle, qPrintable(QString("%1 %2 instead of %3 %4").arg(spot.x).arg(spot.y).arg(cx).arg(cy)));
            }
        }
    }

    void resultTellsItsStory()
    {
        using SyntheticFits::numberCard, SyntheticFits::textCard;
        QTemporaryDir dir;
        const QStringList paths = shots(dir, 4, [](Shot &s, int i) {
            s.bayer = "GRBG";
            s.cards = numberCard("EXPTIME", i == 3 ? "30" : "10") + textCard("DATE-OBS", QString("2026-03-10T03:00:%1").arg(50 - i * 10)) + textCard("FILTER", "LP")
                    + textCard("INSTRUME", "CamA") + textCard("TELESCOP", "Scope") + numberCard("GAIN", "80") + numberCard("XPIXSZ", "2.9") + numberCard("RA", "83.8") + numberCard("DEC", "-5.4");
        });
        const Outcome o = stack(paths, "mono", "average", true, {});
        QVERIFY(o.ok);
        const auto header = FitsParser::parseHeader(o.path);
        QCOMPARE(header.value("EXPTIME").toDouble(), 10.0);
        QCOMPARE(header.value("TOTALEXP").toDouble(), 60.0);
        QCOMPARE(header.value("STACKCNT").toInt(), 4);
        QVERIFY(header.value("DATE-OBS").toString().startsWith("2026-03-10T03:00:20"));
        QCOMPARE(header.value("FILTER").toString().trimmed(), QString("LP"));
        QCOMPARE(header.value("INSTRUME").toString().trimmed(), QString("CamA"));
        QCOMPARE(header.value("GAIN").toDouble(), 80.0);
        QCOMPARE(header.value("XPIXSZ").toDouble(), 5.8);
        QCOMPARE(header.value("RA").toDouble(), 83.8);
        QCOMPARE(header.value("DEC").toDouble(), -5.4);
    }

    void resultNames_data()
    {
        QTest::addColumn<QString>("object");
        QTest::addColumn<QString>("file");
        QTest::addColumn<QByteArray>("card");
        QTest::newRow("quote") << "Barnard's Star" << "Stacked_Barnard_s_Star_2f_avg_mono.fit" << QByteArray("OBJECT  = 'Barnard''s Star'");
        QTest::newRow("other letters") << QString::fromUtf8("星雲") << QString::fromUtf8("Stacked_星雲_2f_avg_mono.fit") << QByteArray();
        QTest::newRow("greek") << QString::fromUtf8("ζ Ori") << QString::fromUtf8("Stacked_ζ_Ori_2f_avg_mono.fit") << QByteArray("OBJECT  = 'zeta Ori'");
        QTest::newRow("raised") << QString::fromUtf8("Omicron² Cygni") << QString::fromUtf8("Stacked_Omicron²_Cygni_2f_avg_mono.fit") << QByteArray("OBJECT  = 'Omicron2 Cygni'");
        QTest::newRow("long") << QString(300, 'x') << "Stacked_" + QString(120, 'x') + "_2f_avg_mono.fit" << "OBJECT  = '" + QByteArray(68, 'x') + "'";
        QTest::newRow("folders") << "../../M 1" << "Stacked__M_1_2f_avg_mono.fit" << QByteArray("OBJECT  = '../../M 1'");
    }

    void resultNames()
    {
        QFETCH(QString, object); QFETCH(QString, file); QFETCH(QByteArray, card);
        QTemporaryDir dir;
        const QStringList paths = shots(dir, 2);
        StackingService service;
        QSignalSpy done(&service, &StackingService::finished);
        service.integrate(paths, paths.first(), object, false, "average", "mono", false, {});
        QVERIFY(done.wait(40000));
        QVERIFY2(done[0][0].toBool(), qPrintable(service.lastError()));
        QCOMPARE(QFileInfo(service.resultPath()).fileName(), file);
        QFile result(service.resultPath());
        QVERIFY(result.open(QIODevice::ReadOnly));
        const QByteArray header = result.read(2880);
        for (const char c : header) QVERIFY(c >= 32 && c < 127);
        if (card.isEmpty()) QVERIFY(!header.contains("OBJECT"));
        else QVERIFY2(header.contains(card), header.constData());
    }

    void darksFollowTheExposure()
    {
        using SyntheticFits::numberCard, SyntheticFits::textCard;
        QTemporaryDir dir;
        const auto timed = [](double seconds) { return numberCard("EXPTIME", QString::number(seconds)) + textCard("IMAGETYP", "Dark"); };
        const QStringList lights = shots(dir, 6, [&](Shot &s, int i) {
            const double seconds = i < 3 ? 10 : 30;
            s.cards = timed(seconds); s.noise = 1;
            s.sky = [seconds](double x, double, int) { return 1000.0 + (x >= 100 && x < 140 ? seconds * 20 : 0.0); };
        });
        const QStringList darks = shots(dir, 6, [&](Shot &s, int i) {
            const double seconds = i < 3 ? 10 : 30;
            s.stars.clear(); s.cards = timed(seconds); s.noise = 1;
            s.sky = [seconds](double x, double, int) { return 100.0 + (x >= 100 && x < 140 ? seconds * 20 : 0.0); };
        }, "darks");
        StackingService service;
        QCOMPARE(service.autoMatchCalibration(lights)["darks"].toStringList().size(), 6);
        QCOMPARE(service.autoMatchCalibration(lights.mid(3))["darks"].toStringList().size(), 3);
        const Outcome o = stack(lights, "mono", "average", true, {}, { { "darks", darks } });
        QVERIFY(o.ok);
        std::vector<float> band, beside;
        for (int y = 10; y < 300; ++y)
            for (int x = 102; x < 138; ++x) { band.push_back(o.data.luma[size_t(y) * o.data.width + x]); beside.push_back(o.data.luma[size_t(y) * o.data.width + x + 50]); }
        QVERIFY2(std::abs(middleOf(band) - middleOf(beside)) < 2, qPrintable(QString::number(middleOf(band) - middleOf(beside))));
        QVERIFY(!o.warning.contains("exposure"));
        QVERIFY(stack(lights.mid(3), "mono", "average", true, {}, { { "darks", darks.mid(0, 3) } }).warning.contains("exposure"));
    }

    void cometWithMissingTimes_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<int>("lands");
        QTest::addColumn<int>("used");
        QTest::addColumn<QString>("says");
        QTest::newRow("all have times") << "full" << 0 << 8 << "";
        QTest::newRow("reference without") << "reference" << 2 << 7 << "lined up to another photo";
        QTest::newRow("reference without, time in its name") << "reference named" << 0 << 8 << "file name";
        QTest::newRow("others without") << "others" << 0 << 6 << "2 of 8 photos were left out";
        QTest::newRow("others without, times in their names") << "others named" << 0 << 8 << "file name";
        QTest::newRow("names that do not fit") << "wrong names" << 2 << 7 << "lined up to another photo";
        QTest::newRow("names from another hour") << "shifted names" << 2 << 7 << "lined up to another photo";
        QTest::newRow("Seestar, reference without") << "reference seestar" << 2 << 7 << "lined up to another photo";
        QTest::newRow("Seestar, others without") << "others seestar" << 0 << 6 << "2 of 8 photos were left out";
        QTest::newRow("only a day") << "day" << 2 << 7 << "lined up to another photo";
        QTest::newRow("day and time apart") << "apart" << 0 << 8 << "";
        QTest::newRow("only times in names") << "all named" << 0 << 8 << "file name";
        QTest::newRow("marked photo without") << "marked" << -1 << 0 << "no time";
        QTest::newRow("none at all") << "none" << -1 << 0 << "no time";
    }

    void cometWithMissingTimes()
    {
        QFETCH(QString, kind); QFETCH(int, lands); QFETCH(int, used); QFETCH(QString, says);
        QTemporaryDir dir;
        const bool named = kind.contains("name");
        const auto missing = [&](int i) {
            return kind == "none" || kind == "all named" || (kind.startsWith("reference") && i == 0) || (kind.endsWith(" names") && i == 0)
                || (kind.startsWith("others") && (i == 3 || i == 5)) || (kind == "marked" && i == 7);
        };
        const bool seestar = kind.contains("seestar");
        const CometSet set = cometSet(dir, [&](int i, const QDateTime &when) {
            if (seestar) return SyntheticFits::textCard("INSTRUME", "Seestar S30") + (missing(i) ? QByteArray() : startCard(when));
            if (kind == "day" && i == 0) return SyntheticFits::textCard("DATE-OBS", when.toString("yyyy-MM-dd"));
            if (kind == "apart") return SyntheticFits::textCard("DATE-OBS", when.toString("yyyy-MM-dd")) + SyntheticFits::textCard("TIME-OBS", when.toString("HH:mm:ss"));
            return missing(i) ? QByteArray() : startCard(when);
        }, [&](int i, const QDateTime &when) {
            if (!named) return QString("c%1.fit").arg(i);
            const QDateTime clock = when.addSecs((kind == "shifted names" ? -14000 : -14388) + (kind == "wrong names" ? i * i * 40 : i % 3));
            return QString("Light_C 2026 A1_10.0s_LP_%1.fit").arg(clock.toString("yyyyMMdd-HHmmss"));
        });
        QVERIFY(!set.paths.isEmpty());
        const QVariantMap options { { "comet", QVariantMap { { "first", cometMark(set, 2, seestar) }, { "last", cometMark(set, 7, seestar) } } } };
        const Outcome o = stack(set.paths, "mono", "average", true, options);
        if (lands < 0) {
            QVERIFY(!o.ok);
            QVERIFY2(o.error.contains(says), qPrintable(o.error));
            QVERIFY(QDir(dir.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
            return;
        }
        QVERIFY2(o.ok, qPrintable(o.error));
        const Star &wanted = set.heads[size_t(lands)];
        const Spot head = measure(o.data.luma, 420, wanted.x, wanted.y, 14, 1000);
        const Spot asked = measure(o.data.luma, 420, set.heads[0].x, set.heads[0].y, 14, 1000);
        qInfo("off by %.2f px, from the reference photo's place %.2f px, used %d, says \"%s\"", std::hypot(head.x - wanted.x, head.y - wanted.y),
              std::hypot(asked.x - set.heads[0].x, asked.y - set.heads[0].y), o.used, qPrintable(o.warning));
        QVERIFY(std::hypot(head.x - wanted.x, head.y - wanted.y) < 0.8);
        QCOMPARE(o.used, used);
        QCOMPARE(SkyPlacement::topRowFirst(FitsParser::parseHeader(o.path)), seestar);
        if (says.isEmpty()) QCOMPARE(o.warning, QString());
        else QVERIFY2(o.warning.contains(says), qPrintable(o.warning));
    }

    void tooBrightDarks_data()
    {
        QTest::addColumn<double>("dark");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("balance");
        QTest::addColumn<bool>("bias");
        QTest::addColumn<bool>("saysDarks");
        QTest::addColumn<bool>("saysBalance");
        QTest::newRow("good darks") << 300.0 << "colorfull" << true << false << false << false;
        QTest::newRow("one colour below") << 900.0 << "colorfull" << true << false << true << true;
        QTest::newRow("all colours below") << 2000.0 << "colorfull" << true << false << true << true;
        QTest::newRow("half size") << 900.0 << "color" << true << false << true << true;
        QTest::newRow("balance off") << 900.0 << "colorfull" << false << false << true << false;
        QTest::newRow("mono") << 2000.0 << "mono" << true << false << true << false;
        QTest::newRow("bias frames") << 900.0 << "colorfull" << true << true << true << true;
    }

    void tooBrightDarks()
    {
        QFETCH(double, dark); QFETCH(QString, mode); QFETCH(bool, balance); QFETCH(bool, bias); QFETCH(bool, saysDarks); QFETCH(bool, saysBalance);
        QTemporaryDir dir;
        const QStringList lights = shots(dir, 4, [](Shot &s, int) { s.bayer = "GRBG"; s.sky = [](double, double, int c) { return c == 1 ? 700.0 : c == 3 ? 1100.0 : 1500.0; }; });
        const QStringList darks = shots(dir, 3, [&](Shot &s, int) { s.stars.clear(); s.bayer = "GRBG"; s.sky = [dark](double, double, int) { return dark; }; }, "darks");
        const Outcome o = stack(lights, mode, "average", true, {}, { { bias ? "bias" : "darks", darks } }, {}, balance);
        QVERIFY2(o.ok, qPrintable(o.error));
        qInfo("level %.0f, says \"%s\"", middleOf(o.data.luma), qPrintable(o.warning));
        QCOMPARE(o.warning.contains("as bright as the photos"), saysDarks);
        QCOMPARE(o.warning.contains("Auto colour balance was skipped"), saysBalance);
    }

    void flatsWithoutBias_data()
    {
        QTest::addColumn<QString>("with");
        QTest::addColumn<double>("least");
        QTest::addColumn<double>("most");
        QTest::addColumn<QString>("says");
        QTest::newRow("bias") << "bias" << 0.985 << 1.015 << "";
        QTest::newRow("nothing") << "" << 1.05 << 1.30 << "too bright";
        QTest::newRow("short darks") << "short" << 0.985 << 1.015 << "";
        QTest::newRow("long darks only") << "long" << 0.97 << 1.03 << "";
        QTest::newRow("long and short darks") << "long short" << 0.985 << 1.015 << "";
        QTest::newRow("short darks at another gain") << "gain" << 1.05 << 1.30 << "too bright";
        QTest::newRow("photos without a level") << "clean" << 0.97 << 1.03 << "too bright";
    }

    void flatsWithoutBias()
    {
        using SyntheticFits::numberCard, SyntheticFits::textCard;
        QFETCH(QString, with); QFETCH(double, least); QFETCH(double, most); QFETCH(QString, says);
        QTemporaryDir dir;
        const double level = with == "clean" ? 0 : 500;
        const auto cards = [](const char *kind, double seconds, int gain) {
            return numberCard("EXPTIME", QString::number(seconds)) + textCard("IMAGETYP", kind) + numberCard("GAIN", QString::number(gain));
        };
        const auto frames = [&](const char *kind, double seconds, int gain, const QString &folder, const std::function<double(double, double)> &sky) {
            return shots(dir, 4, [&](Shot &s, int i) {
                if (folder != "lights") s.stars.clear();
                s.noise = 4; s.seed = 400 + i + uint(seconds * 10); s.cards = cards(kind, seconds, gain);
                s.sky = [sky](double x, double y, int) { return sky(x, y); };
            }, folder);
        };
        const QStringList lights = frames("Light", 10, 80, "lights", [&](double x, double y) { return level + 1000 * shadeAt(x, y); });
        const QStringList flats = frames("Flat", 0.02, 80, "flats", [&](double x, double y) { return level + 20000 * shadeAt(x, y); });
        QStringList darks, bias;
        if (with == "bias") bias = frames("Bias", 0, 80, "bias", [&](double, double) { return level; });
        if (with.contains("long")) darks += frames("Dark", 10, 80, "long", [&](double, double) { return level + 20; });
        if (with.contains("short")) darks += frames("Dark", 0.02, 80, "short", [&](double, double) { return level; });
        if (with == "gain") darks += frames("Dark", 0.02, 200, "short", [&](double, double) { return level + 300; });
        const Outcome o = stack(lights, "mono", "average", true, {}, { { "darks", with.contains("long") ? darks : QStringList() }, { "flats", flats }, { "bias", bias }, { "flatDarks", with.contains("long") ? QStringList() : darks } });
        QVERIFY2(o.ok, qPrintable(o.error));
        const double ratio = cornerAgainstMiddle(o.data);
        qInfo("corners against middle %.3f, says \"%s\"", ratio, qPrintable(o.warning));
        QVERIFY2(ratio > least && ratio < most, qPrintable(QString::number(ratio)));
        if (says.isEmpty()) QCOMPARE(o.warning, QString());
        else QVERIFY2(o.warning.contains(says), qPrintable(o.warning));
    }

    void findsShortDarksForFlats()
    {
        using SyntheticFits::numberCard, SyntheticFits::textCard;
        QTemporaryDir dir;
        const auto make = [&](const QString &name, const char *kind, double seconds, int gain) {
            Shot s;
            s.width = s.height = 40;
            s.cards = numberCard("EXPTIME", QString::number(seconds)) + textCard("IMAGETYP", kind) + numberCard("GAIN", QString::number(gain));
            return take(dir.filePath(name), s) ? dir.filePath(name) : QString();
        };
        const QString light = make("M 1/lights/l.fit", "Light", 10, 80);
        QStringList library { make("cal/long.fit", "Dark", 10, 80), make("cal/short.fit", "Dark", 2, 80), make("cal/gain.fit", "Dark", 2, 200) };
        const auto found = [&] { return StackingService().autoMatchCalibration({ light }, library); };
        QCOMPARE(found()["flatDarks"].toStringList(), QStringList());
        make("M 1/flats/a.fit", "Flat", 2, 80);
        QCOMPARE(found()["flatDarks"].toStringList(), QStringList(library[1]));
        QCOMPARE(found()["darks"].toStringList(), QStringList(library[0]));
        const QString beside = make("M 1/Dark Flats/d.fit", "Dark", 2, 80);
        QCOMPARE(found()["flatDarks"].toStringList(), QStringList(beside));
        make("M 1/flats/b.fit", "Flat", 6, 80);
        QCOMPARE(found()["flatDarks"].toStringList(), QStringList());
        const QString six = make("M 1/darks/six.fit", "Dark", 6, 80);
        QStringList both { beside, six };
        both.sort(Qt::CaseInsensitive);
        QCOMPARE(found()["flatDarks"].toStringList(), both);
        QVERIFY(found()["darks"].toStringList() == QStringList(library[0]));
        library << make("cal/bias.fit", "Bias", 0, 80);
        QCOMPARE(found()["flatDarks"].toStringList(), QStringList());
        QCOMPARE(found()["bias"].toStringList(), QStringList(library.last()));
    }

    void cometTimesCanBeStopped()
    {
        QTemporaryDir dir;
        const CometSet set = cometSet(dir, [](int i, const QDateTime &when) { return i == 0 ? QByteArray() : startCard(when); },
                                      [](int i, const QDateTime &) { return QString("c%1.fit").arg(i); });
        const QVariantMap options { { "comet", QVariantMap { { "first", cometMark(set, 2) }, { "last", cometMark(set, 7) } } } };
        for (const int wait : { 0, 1, 3, 10, 30, 60 }) {
            StackingService service;
            QSignalSpy done(&service, &StackingService::finished);
            service.integrate(set.paths, set.paths.first(), "Test", true, "sigma", "mono", false, {}, {}, false, options);
            if (wait) QTest::qSleep(wait);
            service.cancel();
            QVERIFY(done.size() == 1 || done.wait(10000));
            QVERIFY(service.stopped() && service.resultPath().isEmpty() && service.lastWarning().isEmpty());
            QVERIFY(QDir(dir.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
        }
    }

    void nightKeepsPhotosWithoutTime()
    {
        MetadataTableModel model;
        const auto row = [](const QString &path, const QString &start) { return QVariant(QVariantMap { { "Path", path }, { "Start Time UTC", start }, { "Frame Type", "LIGHT" } }); };
        const QString a = "/p/Light_X_20260331-230110.fit", b = "/p/Light_X_20260331-230510.fit", c = "/p/Light_X_20260331-230310.fit", d = "/p/plain.fit", e = "/p/Light_X_20260420-230310.fit";
        const QStringList all { a, b, c, d, e };
        model.setData({ row(a, "2026-04-01 03:01:00"), row(b, "2026-04-01 03:05:00"), row(c, "Unknown"), row(d, "Unknown"), row(e, "Unknown") }, { "Path", "Start Time UTC", "Frame Type" });
        QCOMPARE(model.nightAround(all, a), QStringList({ a, c, b }));
        QCOMPARE(model.nightAround(all, c), QStringList({ a, c, b }));
        QCOMPARE(model.withoutTime(all), QStringList(d));
        QCOMPARE(model.withoutTime({ a, b }), QStringList());
    }

    void emptyFlatsAreMentioned()
    {
        QTemporaryDir dir;
        const QStringList lights = shots(dir, 3);
        const QStringList flats = shots(dir, 3, [](Shot &s, int) { s.stars.clear(); s.noise = 0; s.sky = [](double, double, int) { return 0.0; }; }, "flats");
        const Outcome o = stack(lights, "mono", "average", true, {}, { { "flats", flats } });
        QVERIFY(o.ok);
        QVERIFY2(o.warning.contains("flats"), qPrintable(o.warning));
        QVERIFY(std::abs(middleOf(o.data.luma) - 1000.0) < 5);
    }

    void evenBackgroundKeepsTheLevel()
    {
        QTemporaryDir dir;
        const auto stars = scatter(0, 0, 320, 900, 170, 12);
        QStringList paths;
        QVariantList panels;
        for (int i = 0; i < 9; ++i) {
            Shot s;
            s.stars = stars; s.noise = 5; s.seed = 70 + i; s.originY = (i % 3) * 230;
            s.sky = [](double x, double y, int) { return 1000.0 + 0.25 * x + 0.2 * y; };
            paths << dir.filePath(QString("t%1.fit").arg(i));
            panels << i % 3;
            QVERIFY(take(paths.last(), s));
        }
        const Outcome plain = stack(paths, "mono", "average", true, {}, {}, panels);
        const Outcome even = stack(paths, "mono", "average", true, { { "gradients", true } }, {}, panels);
        QVERIFY(plain.ok && even.ok);
        const auto level = [](const FitsColorData &d) {
            std::vector<float> filled;
            for (const float v : d.luma) if (v != 0.0f) filled.push_back(v);
            return middleOf(filled);
        };
        QVERIFY2(std::abs(level(plain.data) - level(even.data)) < 20, qPrintable(QString("%1 %2").arg(level(plain.data)).arg(level(even.data))));
    }

    void photoCheck()
    {
        QTemporaryDir dir;
        const auto stars = scatter(10, 10, 630, 630, 170, 31);
        const auto shoot = [&](const QString &name, const std::function<void(Shot &)> &change) {
            Shot s;
            s.width = s.height = 640; s.stars = stars; s.noise = 20; s.seed = quint32(qHash(name));
            change(s);
            return take(dir.filePath(name), s) ? dir.filePath(name) : QString();
        };
        const auto dimmed = [](double part) { return [part](Shot &s) { for (Star &star : s.stars) star.peak *= part; }; };
        const auto smeared = [](Shot &s) {
            std::vector<Star> longer;
            for (const Star &star : s.stars) for (int k = -4; k <= 4; ++k) longer.push_back({ star.x + k * 1.5, star.y, star.peak / 4 });
            s.stars = longer;
        };
        const QString control = shoot("control.fit", [](Shot &) {}), good = shoot("good.fit", [](Shot &) {}), bright = shoot("bright.fit", dimmed(1.4)),
                      cloud = shoot("cloud.fit", dimmed(0.55)), smear = shoot("smear.fit", smeared), blank = shoot("blank.fit", [](Shot &s) { s.stars.clear(); });
        QFile broken(dir.filePath("broken.fit"));
        QVERIFY(broken.open(QIODevice::WriteOnly) && broken.write("nothing") == 7);
        broken.close();

        FrameCullingService service;
        const auto take = [&](const QString &path) {
            QSignalSpy looked(&service, &FrameCullingService::controlAnalyzed);
            service.analyzeControl(path);
            return (!looked.isEmpty() || looked.wait(20000)) && looked[0][0].toBool();
        };
        const auto judged = [&](const QStringList &checks) {
            QSignalSpy batch(&service, &FrameCullingService::batchResultsChanged);
            service.analyzeBatch({ good, bright, cloud, smear, blank, broken.fileName() }, "balanced", checks);
            QStringList out;
            if (batch.isEmpty() && !batch.wait(30000)) return out;
            for (const QVariant &frame : service.batchResults()) out << frame.toMap()["classification"].toString();
            return out;
        };
        QVERIFY(take(control));
        QVERIFY(service.controlValid());
        const QStringList all = judged({ "fwhm", "starcount", "brightness", "eccentricity", "noise" });
        QCOMPARE(all.size(), 6);
        QCOMPARE(all[0], QString("PASS"));
        QCOMPARE(all[1], QString("PASS"));
        QCOMPARE(all[2], QString("REJECT"));
        QCOMPARE(all[3], QString("REJECT"));
        QCOMPARE(all[4], QString("INSUFFICIENT"));
        QCOMPARE(all[5], QString("INSUFFICIENT"));
        QVERIFY(service.batchResults()[4].toMap()["primaryReason"] != service.batchResults()[5].toMap()["primaryReason"]);
        QCOMPARE(service.unreadableCount(), 1);
        QCOMPARE(service.rejectionPaths().size(), 2);
        service.setRejectUnclear(true);
        QCOMPARE(service.rejectionPaths().size(), 4);
        service.setFrameDecision(4, "keep");
        QCOMPARE(service.rejectionPaths().size(), 3);
        service.setRejectUnclear(false);
        QCOMPARE(judged({ "brightness" }).value(2), QString("REJECT"));
        QCOMPARE(judged({ "eccentricity" }).value(3), QString("REJECT"));
        QVERIFY(!take(blank));
        QVERIFY(!service.controlValid());
        QVERIFY(!service.controlWarning().isEmpty());
        QVERIFY(service.batchResults().isEmpty());
        QVERIFY(!take(broken.fileName()));
        QVERIFY(!service.controlWarning().isEmpty());
    }

    void sirilTakesSingleFrames()
    {
        const QString three = SirilService::script(true, true, true, true, false, true, { "dark", "flat", "bias" });
        for (const char *several : { "stack bias", "stack dark", "stack flat", "stack pp_flat" }) QVERIFY(!three.contains(several));
        QVERIFY(three.contains("calibrate_single flat_stacked -bias=bias_stacked\n"));
        QVERIFY(three.contains("calibrate light -dark=../masters/dark_stacked -cc=dark -flat=../masters/pp_flat_stacked -cfa -equalize_cfa -debayer\n"));
        const QString flat = SirilService::script(true, false, true, false, false, true, { "flat" });
        QVERIFY(!flat.contains("calibrate_single"));
        QVERIFY(flat.contains("-flat=../masters/flat_stacked"));
    }
#endif
};

QTEST_MAIN(TestStacking)
#include "tst_stacking.moc"
