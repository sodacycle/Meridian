#include "fitsimageprovider.h"
#include "fitspixelreader.h"
#include "picturemaker.h"
#include "pictureservice.h"
#include "syntheticfits.h"

#include <QCryptographicHash>
#include <QPainter>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QHash>
#include <QImageReader>
#include <QRgba64>
#include <QtEndian>
#include <QtTest>
#include <cmath>
#include <functional>
#include <limits>

using PictureMaker::Look;

#ifdef Q_OS_WIN
constexpr int kStopLimit = 5000;
#else
constexpr int kStopLimit = 500;
#endif

class TestFinishing : public QObject
{
    Q_OBJECT

private:
    static bool write(const QString &path, int W, int H, int planes, const std::function<double(int, int, int)> &value)
    {
        using namespace SyntheticFits;
        QByteArray h = numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", planes > 1 ? "3" : "2")
                     + numberCard("NAXIS1", QString::number(W)) + numberCard("NAXIS2", QString::number(H));
        if (planes > 1) h += numberCard("NAXIS3", QString::number(planes));
        h += card("END");
        padToBlock(h, ' ');
        QByteArray data(qsizetype(W) * H * planes * 4, Qt::Uninitialized);
        char *to = data.data();
        for (int c = 0; c < planes; ++c)
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x, to += 4) {
                    const float v = float(value(x, y, c));
                    quint32 bits;
                    memcpy(&bits, &v, 4);
                    qToBigEndian(bits, to);
                }
        padToBlock(data, '\0');
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(h + data) == h.size() + data.size();
    }

    static bool nightSky(const QString &path, int planes = 3, bool ragged = false)
    {
        QRandomGenerator random(7);
        std::vector<std::array<double, 3>> stars;
        for (int i = 0; i < 160; ++i) stars.push_back({ random.generateDouble() * 480, random.generateDouble() * 360, 500 + 4000 * random.generateDouble() });
        std::vector<double> light(480 * 360, 0.0);
        for (const auto &s : stars)
            for (int y = std::max(0, int(s[1]) - 8); y < std::min(360, int(s[1]) + 9); ++y)
                for (int x = std::max(0, int(s[0]) - 8); x < std::min(480, int(s[0]) + 9); ++x)
                    light[size_t(y) * 480 + x] += s[2] * std::exp(-((x - s[0]) * (x - s[0]) + (y - s[1]) * (y - s[1])) / 4.0);
        return write(path, 480, 360, planes, [&](int x, int y, int c) {
            if (ragged && (x < 40 || (y > 300 && x > 380))) return 0.0;
            const double base[3] = { 900, 1500, 800 }, slope[3] = { 0.5, 1.1, 0.3 }, tint[3] = { 1.0, 1.6, 0.9 };
            const double cloud = 60 * std::exp(-((x - 260.0) * (x - 260.0) + (y - 170.0) * (y - 170.0)) / 1800.0) * (c == 0 ? 1.5 : 0.4);
            const double grain = (random.generateDouble() + random.generateDouble() + random.generateDouble() - 1.5) * 16;
            return base[c] + slope[c] * x + 0.0006 * y * y + tint[c] * light[size_t(y) * 480 + x] + cloud + grain;
        });
    }

    static std::array<double, 3> middle(const QImage &image, const QRect &part)
    {
        std::array<double, 3> out {};
        std::vector<int> list[3];
        for (int y = part.top(); y <= part.bottom(); ++y)
            for (int x = part.left(); x <= part.right(); ++x) {
                const QRgb p = image.pixel(x, y);
                list[0].push_back(qRed(p)); list[1].push_back(qGreen(p)); list[2].push_back(qBlue(p));
            }
        for (int c = 0; c < 3; ++c) {
            std::nth_element(list[c].begin(), list[c].begin() + list[c].size() / 2, list[c].end());
            out[size_t(c)] = list[c][list[c].size() / 2];
        }
        return out;
    }

private:
    static QImage plainTiff(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return {};
        const QByteArray data = file.readAll();
        if (data.size() < 10 || !data.startsWith(QByteArray("II*\0", 4))) return {};
        const auto two = [&](qsizetype at) { return qFromLittleEndian<quint16>(data.constData() + at); };
        const auto four = [&](qsizetype at) { return qFromLittleEndian<quint32>(data.constData() + at); };
        QHash<int, quint32> tags;
        const qsizetype directory = four(4);
        for (int i = 0; i < two(directory); ++i) {
            const qsizetype at = directory + 2 + i * 12;
            tags[two(at)] = two(at + 2) == 3 && four(at + 4) == 1 ? two(at + 8) : four(at + 8);
        }
        const int width = int(tags[256]), height = int(tags[257]), channels = int(tags[277]);
        if (tags[259] != 1 || qint64(tags[279]) != qint64(width) * height * channels * 2 || data.size() != qint64(tags[273]) + tags[279]) return {};
        QImage image(width, height, channels == 3 ? QImage::Format_RGBX64 : QImage::Format_Grayscale16);
        qsizetype at = tags[273];
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x, at += channels * 2) {
                if (channels == 3) reinterpret_cast<QRgba64 *>(image.scanLine(y))[x] = qRgba64(two(at), two(at + 2), two(at + 4), 0xffff);
                else reinterpret_cast<quint16 *>(image.scanLine(y))[x] = two(at);
            }
        return image;
    }

    QTemporaryDir m_settings;

private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_finishing");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QVERIFY(QSettings().fileName().startsWith(m_settings.path()));
    }

    void noisyEdgesDoNotWashOutTheSky();
    void finishEvensTheSky()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("sky.fit");
        QVERIFY(nightSky(path));
        const QImage done = PictureMaker::make(path, Look::from("f=1"));
        QCOMPARE(done.size(), QSize(480, 360));
        double low = 255, high = 0;
        for (const QRect &corner : { QRect(5, 5, 70, 60), QRect(400, 5, 70, 60), QRect(5, 290, 70, 60), QRect(400, 290, 70, 60) }) {
            const auto m = middle(done, corner);
            for (double v : m) { low = std::min(low, v); high = std::max(high, v); }
        }
        QVERIFY2(high - low < 10, qPrintable(QString("corners from %1 to %2").arg(low).arg(high)));
        QVERIFY2(low > 18 && high < 48, qPrintable(QString("sky at %1 to %2").arg(low).arg(high)));
        const auto cloud = middle(done, QRect(240, 170, 40, 40));
        QVERIFY2(cloud[0] > high + 25, qPrintable(QString("the nebula is at %1").arg(cloud[0])));
        QVERIFY(cloud[0] > cloud[1] + 8);

        const QImage left = PictureMaker::make(path, Look::from("f=1&fg=0"));
        const double uneven = std::abs(middle(left, QRect(5, 5, 70, 60))[1] - middle(left, QRect(400, 5, 70, 60))[1]);
        QVERIFY2(uneven > 2 * (high - low), qPrintable(QString("only %1 uneven").arg(uneven)));
        const QImage bright = PictureMaker::make(path, Look::from("f=1&fs=0.25"));
        QVERIFY(middle(bright, QRect(5, 5, 70, 60))[1] > high + 15);
    }

    void finishWorksOnAnything_data()
    {
        QTest::addColumn<int>("planes");
        QTest::addColumn<int>("kind");
        QTest::newRow("grey") << 1 << 0;
        QTest::newRow("ragged") << 3 << 1;
        QTest::newRow("flat") << 3 << 2;
        QTest::newRow("empty") << 3 << 3;
        QTest::newRow("tiny") << 1 << 4;
        QTest::newRow("not numbers") << 3 << 5;
    }

    void finishWorksOnAnything()
    {
        QFETCH(int, planes); QFETCH(int, kind);
        QTemporaryDir dir;
        const QString path = dir.filePath("any.fit");
        if (kind < 2) QVERIFY(nightSky(path, planes, kind == 1));
        else if (kind == 4) QVERIFY(write(path, 5, 4, planes, [](int x, int, int) { return x + 1.0; }));
        else QVERIFY(write(path, 200, 160, planes, [kind](int x, int y, int) { return kind == 2 ? 500.0 : kind == 3 ? 0.0 : (x + y) % 9 ? 300.0 + x % 7 : std::nan(""); }));
        for (bool deep : { false, true })
            for (const char *look : { "f=1", "f=1&t=1&tm=0.1", "t=1", "d=2&s=1.4&g=1.3&c=1.2&b=0.1", "f=1&d=3&s=0" }) {
                const QImage image = PictureMaker::make(path, Look::from(look), deep);
                if (kind < 2) QVERIFY(!image.isNull());
            }
        QVERIFY(PictureMaker::make(dir.filePath("gone.fit"), Look::from("f=1")).isNull());
    }

    void blackStaysBlack()
    {
        QTemporaryDir dir;
        for (const int planes : { 1, 3 }) {
            const QString photo = dir.filePath("black.fit");
            QVERIFY(write(photo, 60, 40, planes, [](int, int, int) { return 0.0; }));
            const QImage image = PictureMaker::make(photo, Look::from("f=1"), false);
            QCOMPARE(image.size(), QSize(60, 40));
            QCOMPARE(qGray(image.pixel(30, 20)), 0);
        }
    }

    void missingPixelsAreBlackEverywhere()
    {
        QTemporaryDir dir;
        const QString photo = dir.filePath("gap.fit");
        QVERIFY(write(photo, 80, 60, 1, [](int x, int y, int) { return x > 30 && x < 50 && y > 20 && y < 40 ? std::numeric_limits<double>::quiet_NaN() : 1000.0 + (x * 7 + y * 13) % 50; }));
        for (const bool deep : { false, true })
            for (const char *look : { "f=0", "f=1" })
                QCOMPARE(qGray(PictureMaker::make(photo, Look::from(look), deep).pixel(40, 30)), 0);
    }

    void largePhotos()
    {
        QTemporaryDir dir;
        QFile small(dir.filePath("small.fit")), large(dir.filePath("large.fit")), huge(dir.filePath("huge.fit"));
        QVERIFY(small.open(QIODevice::WriteOnly) && large.open(QIODevice::WriteOnly) && huge.open(QIODevice::WriteOnly));
        QVERIFY(small.resize(400LL * 1024 * 1024));
        QVERIFY(!FitsPixelReader::tooBig(small.fileName()));
        if (!large.resize(600LL * 1024 * 1024) || !huge.resize(8LL * 1024 * 1024 * 1024 * 1024)) QSKIP("this drive cannot hold sparse files");
        if (FitsPixelReader::freeMemory() > 3LL * 1024 * 1024 * 1024) QVERIFY(!FitsPixelReader::tooBig(large.fileName()));
        QVERIFY(FitsPixelReader::tooBig(huge.fileName()));
    }

    void trimsToTheWholePart()
    {
        QImage covered(900, 700, QImage::Format_Grayscale8);
        covered.fill(0);
        QPainter painter(&covered);
        painter.fillRect(60, 40, 700, 600, Qt::white);
        painter.fillRect(300, 0, 200, 700, Qt::white);
        painter.end();
        for (int i = 0; i < 40; ++i) covered.setPixelColor(100 + i * 11, 100 + i * 7, Qt::black);
        const QRect part = PictureMaker::wholePart(covered);
        QVERIFY2(QRect(60, 40, 700, 600).contains(part), qPrintable(QString("%1 %2 %3 %4").arg(part.x()).arg(part.y()).arg(part.width()).arg(part.height())));
        QVERIFY(part.width() * part.height() < 700 * 600 + 1);

        QTemporaryDir dir;
        const QString path = dir.filePath("ragged.fit");
        QVERIFY(nightSky(path, 3, true));
        const QImage trimmed = PictureMaker::make(path, Look::from("f=1&t=1"));
        QCOMPARE(trimmed.height(), 301);
        QCOMPARE(trimmed.width(), 440);
        for (const QPoint &p : { QPoint(0, 0), QPoint(439, 0), QPoint(0, 300), QPoint(439, 300) }) QVERIFY(qGray(trimmed.pixel(p)) > 0);
        const QImage more = PictureMaker::make(path, Look::from("f=1&t=1&tm=0.1"));
        QCOMPARE(more.height(), 301 - 60);
    }

    void savedLooksLikeShown()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("sky.fit");
        QVERIFY(nightSky(path));
        for (const char *query : { "a=0.1&p=99", "a=0.3&p=97&d=2&b=0.05&c=1.2&g=1.3&s=1.5" }) {
            const Look look = Look::from(query);
            const QImage shown = PictureMaker::make(path, look), deep = PictureMaker::make(path, look, true).convertToFormat(QImage::Format_RGB32);
            QCOMPARE(shown.size(), deep.size());
            int worst = 0;
            for (int y = 0; y < 360; y += 3)
                for (int x = 0; x < 480; x += 3) {
                    const QRgb a = shown.pixel(x, y), b = deep.pixel(x, y);
                    worst = std::max({ worst, std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b)) });
                }
            QVERIFY2(worst <= 6, qPrintable(QString("%1 differs by %2").arg(query).arg(worst)));
        }
    }

    void saves_data()
    {
        QTest::addColumn<QString>("ending");
        QTest::addColumn<int>("planes");
        for (const char *ending : { "jpg", "png", "tif" })
            for (int planes : { 1, 3 }) QTest::addRow("%s %d", ending, planes) << QString(ending) << planes;
    }

    void saves()
    {
        QFETCH(QString, ending); QFETCH(int, planes);
        QTemporaryDir dir;
        const QString path = dir.filePath("sky é.fit"), target = dir.filePath("my picture é." + ending);
        QVERIFY(nightSky(path, planes));
        const auto sum = [&] { QFile f(path); if (!f.open(QIODevice::ReadOnly)) return QByteArray(); return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Md5); };
        const QByteArray before = sum();
        PictureService service;
        QSignalSpy finished(&service, &PictureService::finished);
        service.save(path, "f=1&t=1", target);
        QVERIFY(service.saving());
        QVERIFY(finished.wait(20000));
        QVERIFY2(finished[0][0].toBool(), qPrintable(service.lastError()));
        QCOMPARE(service.savedPath(), target);
        QCOMPARE(sum(), before);
        const QImage shown = PictureMaker::make(path, Look::from("f=1&t=1"));
        const bool ownReader = ending == "tif" && !QImageReader::supportedImageFormats().contains("tiff");
        QImage back = ownReader ? plainTiff(target) : QImage(target);
        QCOMPARE(back.size(), shown.size());
        if (ending == "tif") QCOMPARE(back.pixelFormat().redSize() + back.pixelFormat().blackSize(), 16);
        const auto a = middle(shown.convertToFormat(QImage::Format_RGB32), QRect(200, 150, 60, 60)), b = middle(back.convertToFormat(QImage::Format_RGB32), QRect(200, 150, 60, 60));
        for (size_t c = 0; c < 3; ++c) QVERIFY2(std::abs(a[c] - b[c]) <= 3, qPrintable(QString("%1 against %2").arg(a[c]).arg(b[c])));
    }

    void refuses()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("sky.fit");
        QVERIFY(nightSky(path));
        QDir().mkpath(dir.filePath("scope"));
        PictureService service;
        service.setTelescope(dir.filePath("scope"));
        QSignalSpy finished(&service, &PictureService::finished);
        service.save(path, "f=1", path);
        service.save(path, "f=1", dir.filePath("x.fits"));
        service.save(path, "f=1", dir.filePath("scope/x.jpg"));
        QCOMPARE(finished.size(), 3);
        service.save(dir.filePath("gone.fit"), "f=1", dir.filePath("x.jpg"));
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 4, 10000);
        service.save(path, "f=1", dir.filePath("no/such/folder/x.jpg"));
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 5, 10000);
        for (const auto &call : finished) QVERIFY(!call[0].toBool() && !call[2].toString().isEmpty());
        QCOMPARE(QDir(dir.path()).entryList({ "*.jpg", "*.fits" }).size(), 0);
    }

    void stoppedSavesLeaveNothing_data()
    {
        QTest::addColumn<QString>("ending");
        QTest::addColumn<QString>("look");
        for (const char *ending : { "jpg", "png", "tif" })
            for (const char *look : { "f=1&t=1&d=2", "f=0" }) QTest::addRow("%s %s", ending, look) << QString(ending) << QString(look);
    }

    void stoppedSavesLeaveNothing()
    {
        QFETCH(QString, ending); QFETCH(QString, look);
        QTemporaryDir dir;
        const QString path = dir.filePath("sky.fit"), target = dir.filePath("picture." + ending);
        QVERIFY(write(path, 1000, 800, 3, [](int x, int y, int c) { return 900.0 + 40 * c + x * 0.1 + (x * 7919 + y * 104729) % 53; }));
        const auto contents = [&] { QFile f(target); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        PictureService service;
        QSignalSpy finished(&service, &PictureService::finished);
        QElapsedTimer whole;
        whole.start();
        service.save(path, look, target);
        QVERIFY(finished.wait(20000) && finished[0][0].toBool());
        const int usual = int(whole.elapsed());
        const QByteArray done = contents();
        QVERIFY(done.size() > 1000);

        int stops = 0;
        for (int round = 0; round < 9; ++round) {
            const bool there = round % 2;
            QFile::remove(target);
            if (there) { QFile f(target); QVERIFY(f.open(QIODevice::WriteOnly) && f.write("earlier") == 7); }
            finished.clear();
            service.cancel();
            QCOMPARE(finished.size(), 0);
            service.forget();
            service.save(path, look, target);
            if (round > 1) QTest::qWait(int(QRandomGenerator::global()->bounded(usual + 5)));
            QElapsedTimer since;
            since.start();
            service.cancel();
            QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 2 * kStopLimit + 4000);
            QVERIFY(since.elapsed() < kStopLimit && !service.saving());
            if (service.stopped()) {
                ++stops;
                QVERIFY(!finished[0][0].toBool() && service.savedPath().isEmpty() && !service.lastError().isEmpty());
                QTest::qWait(round % 3 ? 0 : 2 * usual);
                QCOMPARE(contents(), there ? QByteArray("earlier") : QByteArray());
            } else {
                QVERIFY(finished[0][0].toBool());
                QCOMPARE(contents(), done);
            }
        }
        QVERIFY(stops > 1);
        finished.clear();
        service.save(path, look, target);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
        QVERIFY(finished[0][0].toBool() && !service.stopped());
        QCOMPARE(contents(), done);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 2);
    }

    void quittingWhileSaving()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("sky.fit");
        QVERIFY(nightSky(path));
        for (int round = 0; round < 10; ++round) {
            PictureService service;
            service.save(path, "f=1", dir.filePath("a.png"));
            QTest::qWait(round * 3);
        }
        QCOMPARE(QDir(dir.path()).entryList({ "a.png?*" }, QDir::Files | QDir::Hidden).size(), 0);
    }
};

void TestFinishing::noisyEdgesDoNotWashOutTheSky()
{
    QTemporaryDir dir;
    QRandomGenerator random(3);
    const auto noise = [&] { double sum = 0; for (int i = 0; i < 6; ++i) sum += random.generateDouble() - 0.5; return sum * 1.41; };
    const auto greyOfSky = [&](const QString &name, bool ragged) {
        const QString path = dir.filePath(name);
        const bool written = write(path, 400, 300, 3, [&](int x, int y, int) {
            const bool star = x % 40 < 3 && y % 40 < 3;
            return 1473.0 + (ragged && x < 20 ? 90.0 : 7.0) * noise() + (star ? 400.0 : 0.0);
        });
        const QImage image = written ? FitsImageProvider::plain(path, Look()) : QImage();
        std::vector<int> greys;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 40; x < image.width(); ++x) greys.push_back(qGray(image.pixel(x, y)));
        if (greys.empty()) return -1;
        std::nth_element(greys.begin(), greys.begin() + greys.size() / 2, greys.end());
        return greys[greys.size() / 2];
    };
    const int even = greyOfSky("even.fit", false), ragged = greyOfSky("ragged.fit", true);
    QVERIFY(even > 0);
    QVERIFY2(std::abs(ragged - even) < 30, qPrintable(QString("%1 %2").arg(even).arg(ragged)));
}

QTEST_MAIN(TestFinishing)
#include "tst_finishing.moc"
