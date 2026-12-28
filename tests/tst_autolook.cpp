#include "appsettings.h"
#include "catalogservice.h"
#include "fitsimageprovider.h"
#include "fitspixelreader.h"
#include "librarypictures.h"
#include "objectpictures.h"
#include "photogallerymodel.h"
#include "picturemaker.h"
#include "pictureservice.h"
#include "syntheticfits.h"
#include "webstore.h"

#include <QCryptographicHash>
#include <QImageReader>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>
#include <cmath>
#include <functional>
#include <limits>

using PictureMaker::Look;

namespace {

constexpr int W = 480, H = 360;

bool writePhoto(const QString &path, int w, int h, int planes, const QByteArray &extra, const std::function<double(int, int, int)> &value, int bits = -32)
{
    using namespace SyntheticFits;
    QByteArray head = numberCard("SIMPLE", "T") + numberCard("BITPIX", QString::number(bits)) + numberCard("NAXIS", planes > 1 ? "3" : "2")
                    + numberCard("NAXIS1", QString::number(w)) + numberCard("NAXIS2", QString::number(h));
    if (planes > 1) head += numberCard("NAXIS3", QString::number(planes));
    head += extra + card("END");
    padToBlock(head, ' ');
    const int each = std::abs(bits) / 8;
    QByteArray data(qsizetype(w) * h * planes * each, Qt::Uninitialized);
    char *to = data.data();
    for (int c = 0; c < planes; ++c)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x, to += each) {
                const double light = value(x, y, c);
                if (bits == 8) *to = char(uchar(light));
                else if (bits == 16) qToBigEndian(qint16(light), to);
                else qToBigEndian(float(light), to);
            }
    padToBlock(data, '\0');
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(head + data) == head.size() + data.size();
}

enum Kind { RawColour, Mono, ColourStack, VeryDark, VeryBright, Moonlit, Mosaic, BadPixels };

bool night(const QString &path, Kind kind, quint32 seed = 7)
{
    QRandomGenerator random(seed);
    std::vector<double> light(W * H, 0.0);
    for (int i = 0; i < 90; ++i) {
        const double sx = random.generateDouble() * W, sy = random.generateDouble() * H, power = 300 + 6000 * std::pow(random.generateDouble(), 3);
        for (int y = std::max(0, int(sy) - 8); y < std::min(H, int(sy) + 9); ++y)
            for (int x = std::max(0, int(sx) - 8); x < std::min(W, int(sx) + 9); ++x)
                light[size_t(y) * W + x] += power * std::exp(-((x - sx) * (x - sx) + (y - sy) * (y - sy)) / 3.0);
    }
    const double base[3] = { 900, 1500, 800 }, tint[3] = { 0.8, 1.5, 0.9 };
    const double scale = kind == VeryDark ? 0.0005 : kind == VeryBright ? 6.0 : 1.0;
    const double lift = kind == VeryBright ? 45000.0 : 0.0;
    const int planes = kind == RawColour || kind == Mono ? 1 : 3;
    return writePhoto(path, W, H, planes, kind == RawColour ? SyntheticFits::card("BAYERPAT= 'GRBG    '") : QByteArray(), [&](int x, int y, int c) {
        if (kind == RawColour) c = y % 2 == 0 ? (x % 2 == 0 ? 1 : 0) : (x % 2 == 0 ? 2 : 1);
        if (kind == Mosaic && (x < 60 || y < 40 || (x > 380 && y > 280))) return 0.0;
        if (kind == BadPixels) {
            const int k = (x * 7919 + y * 104729) % 997;
            if (k == 0) return std::numeric_limits<double>::quiet_NaN();
            if (k == 1) return std::numeric_limits<double>::infinity();
            if (k == 2) return 65535.0;
        }
        double grain = 0;
        for (int k = 0; k < 6; ++k) grain += random.generateDouble() - 0.5;
        const double cloud = 60 * std::exp(-((x - 240.0) * (x - 240.0) + (y - 180.0) * (y - 180.0)) / 900.0);
        const double moon = kind == Moonlit ? 0.8 * x + 0.4 * y : 0.0;
        return lift + scale * (base[c] + tint[c] * (light[size_t(y) * W + x] + cloud) + moon + grain * 21);
    });
}

std::array<double, 3> middle(const QImage &image, const QRect &part)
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

double average(const QImage &image, const QRect &part)
{
    double sum = 0;
    for (int y = part.top(); y <= part.bottom(); ++y)
        for (int x = part.left(); x <= part.right(); ++x) sum += qGray(image.pixel(x, y));
    return sum / (part.width() * part.height());
}

int worst(const QImage &a, const QImage &b)
{
    int most = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            most = std::max({ most, std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q)) });
        }
    return most;
}

QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

}

class TestAutoLook : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    CatalogService m_catalog;

    static QVariantMap photo(const QString &path, const QString &target, const QString &start)
    {
        return { { "Frame Type", "LIGHT" }, { "Path", path }, { "Target", target }, { "Start Time UTC", start },
                 { "Rejected", QFile::exists(path + ".mrj") } };
    }
    static QVariantMap target(const QString &name) { return { { "Target", name }, { "FITS Count", 1 } }; }
    static void mark(const QString &path) { QFile file(path + ".mrj"); QVERIFY(file.open(QIODevice::WriteOnly)); }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_autolook");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    }

    void init()
    {
        QSettings().clear();
        QDir(WebStore::picturesFolder()).removeRecursively();
    }

    void suitsEveryPhoto_data()
    {
        QTest::addColumn<int>("kind");
        QTest::newRow("raw colour") << int(RawColour);
        QTest::newRow("mono") << int(Mono);
        QTest::newRow("colour stack") << int(ColourStack);
        QTest::newRow("very dark") << int(VeryDark);
        QTest::newRow("very bright") << int(VeryBright);
        QTest::newRow("moonlit") << int(Moonlit);
        QTest::newRow("mosaic") << int(Mosaic);
        QTest::newRow("bad pixels") << int(BadPixels);
    }

    void suitsEveryPhoto()
    {
        QFETCH(int, kind);
        const QString path = m_dir.filePath("sky.fit");
        QVERIFY(night(path, Kind(kind)));
        const QByteArray before = contents(path);
        const QImage image = PictureMaker::make(path, Look::from("auto=1"));
        QCOMPARE(image.size(), QSize(W, H));
        const auto sky = middle(image, QRect(70, 90, 340, 180));
        const auto [low, high] = std::minmax({ sky[0], sky[1], sky[2] });
        QVERIFY2(low > 18 && high < 60, qPrintable(QString("sky from %1 to %2").arg(low).arg(high)));
        QVERIFY2(high - low <= 8, qPrintable(QString("tinted sky, %1 to %2").arg(low).arg(high)));
        const double cloud = average(image, QRect(232, 172, 16, 16));
        const double around = 0.5 * (average(image, QRect(150, 172, 16, 16)) + average(image, QRect(314, 172, 16, 16)));
        if (kind != Moonlit) QVERIFY2(cloud > around + 25, qPrintable(QString("faint cloud %1, sky %2").arg(cloud).arg(around)));
        else QVERIFY2(cloud > around + 6, qPrintable(QString("faint cloud %1, sky %2").arg(cloud).arg(around)));
        int blown = 0, brightest = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int grey = qGray(image.pixel(x, y));
                blown += grey >= 254;
                brightest = std::max(brightest, grey);
            }
        QVERIFY2(blown < W * H / 400, qPrintable(QString("%1 blown out").arg(blown)));
        QVERIFY2(brightest > 180, qPrintable(QString("brightest is %1").arg(brightest)));
        if (kind == Mosaic) QVERIFY(qGray(image.pixel(20, H - 1 - 200)) < 5);
        QCOMPARE(contents(path), before);
    }

    void faintObjectsShowInSinglePhotos()
    {
        const auto scene = [&](const QString &path, double grain, double power) {
            QRandomGenerator random(5);
            return writePhoto(path, W, H, 1, SyntheticFits::card("BAYERPAT= 'GRBG    '"), [&, grain, power](int x, int y, int) {
                double noise = 0;
                for (int k = 0; k < 6; ++k) noise += random.generateDouble() - 0.5;
                const double object = 25 * std::exp(-((x - 240.0) * (x - 240.0) + (y - 180.0) * (y - 180.0)) / 500.0);
                const double star = x % 37 == 10 && y % 31 == 10 ? power : 0.0;
                return 1000 + object + star + noise * grain * std::sqrt(2.0);
            });
        };
        const auto look = [&](const QString &path, const char *query, double &sky) {
            const QImage small = PictureMaker::make(path, Look::from(query)).convertToFormat(QImage::Format_RGB32).scaled(W / 3, H / 3, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            sky = 0.5 * (average(small, QRect(20, 45, 20, 30)) + average(small, QRect(120, 45, 20, 30)));
            return average(small, QRect(77, 57, 6, 6)) - sky;
        };
        double sky = 0, oldSky = 0;
        const QString single = m_dir.filePath("single.fit"), clean = m_dir.filePath("clean.fit");
        QVERIFY(scene(single, 25, 300) && scene(clean, 12, 9000));
        const double now = look(single, "auto=1", sky), before = look(single, "a=0.1&p=99", oldSky);
        QVERIFY2(now >= before, qPrintable(QString("object %1 above the sky, was %2").arg(now).arg(before)));
        QVERIFY2(sky > 40 && sky < 75 && oldSky > 110, qPrintable(QString("sky %1, was %2").arg(sky).arg(oldSky)));
        QVERIFY(FitsImageProvider::levels(single, Look::from("auto=1"))->noisy == 1.0);
        QVERIFY(FitsImageProvider::levels(clean, Look::from("auto=1"))->noisy == 0.0);
        look(clean, "auto=1", sky);
        QVERIFY2(sky > 28 && sky < 46, qPrintable(QString("sky of a clean picture is %1").arg(sky)));
    }

    void findsTheObject_data()
    {
        QTest::addColumn<QByteArray>("cards");
        QTest::addColumn<double>("ra");
        QTest::addColumn<double>("dec");
        QTest::addColumn<double>("radius");
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        using namespace SyntheticFits;
        const auto solved = [](double a, double b, double c, double d) {
            return numberCard("CRVAL1", "270.0") + numberCard("CRVAL2", "0.0") + numberCard("CRPIX1", "240.5") + numberCard("CRPIX2", "180.5")
                 + numberCard("CD1_1", QString::number(a)) + numberCard("CD1_2", QString::number(b))
                 + numberCard("CD2_1", QString::number(c)) + numberCard("CD2_2", QString::number(d));
        };
        const auto aimed = [](const char *mode, const char *camera) {
            return numberCard("RA", "150.3664") + numberCard("DEC", "19.8722") + numberCard("EQMODE", mode) + textCard("INSTRUME", camera)
                 + numberCard("FOCALLEN", "150") + numberCard("XPIXSZ", "2.9") + textCard("DATE-OBS", "2026-07-01T04:00:00");
        };
        const double none = -9;
        QTest::newRow("upright") << solved(-0.001, 0, 0, -0.001) << 269.9 << 0.09 << 0.1 << 340 / 480.0 << 90 / 360.0;
        QTest::newRow("turned") << solved(0, -0.001, 0.001, 0) << 269.9 << 0.09 << 0.1 << 330 / 480.0 << 280 / 360.0;
        QTest::newRow("mirrored") << solved(0.001, 0, 0, -0.001) << 269.9 << 0.09 << 0.1 << 140 / 480.0 << 1 - 90 / 360.0;
        QTest::newRow("just outside") << solved(-0.001, 0, 0, -0.001) << 270.0 << 0.3 << 0.2 << 0.5 << -120 / 360.0;
        QTest::newRow("far outside") << solved(-0.001, 0, 0, -0.001) << 270.0 << 0.5 << 0.2 << none << none;
        QTest::newRow("other side of the sky") << solved(-0.001, 0, 0, -0.001) << 90.0 << 0.0 << 1.0 << none << none;
        QTest::newRow("very large") << solved(-0.001, 0, 0, -0.001) << 269.7 << 0.0 << 1.5 << 540 / 480.0 << 0.5;
        QTest::newRow("no position") << QByteArray() << 269.9 << 0.09 << 0.1 << none << none;
        QTest::newRow("aimed") << aimed("1", "Seestar S30") << 150.0 << 20.0 << 0.1 << 0.5 << 0.5;
        QTest::newRow("bottom row first") << solved(-0.001, 0, 0, 0.001) << 269.9 << 0.09 << 0.1 << 340 / 480.0 << 1 - 270 / 360.0;
        QTest::newRow("aimed, off to a side") << aimed("1", "Seestar S30") << 150.0 << 20.1 << 0.1 << 0.5 << 0.5 - 0.1 / 0.0011077 / 360.0;
        QTest::newRow("aimed, bottom row first") << aimed("1", "Seestar S30") + textCard("ROWORDER", "BOTTOM-UP") << 150.0 << 20.1 << 0.1 << 0.5 << 0.5 - 0.1 / 0.0011077 / 360.0;
        QTest::newRow("aimed, tilt unknown") << aimed("0", "Seestar S30") << 150.0 << 20.0 << 0.1 << none << none;
        QTest::newRow("aimed, other camera") << aimed("1", "Another") << 150.0 << 20.0 << 0.1 << none << none;
    }

    void findsTheObject()
    {
        QFETCH(QByteArray, cards);
        QFETCH(double, ra);
        QFETCH(double, dec);
        QFETCH(double, radius);
        QFETCH(double, x);
        QFETCH(double, y);
        const QString path = m_dir.filePath("Light_mosaic_Somewhere.fit");
        QVERIFY(writePhoto(path, W, H, 1, cards, [](int, int, int) { return 1.0; }));
        const auto at = ObjectPictures::whereIs(ObjectPictures::Place { ra, dec, radius }, path);
        QCOMPARE(at.has_value(), x > -9);
        if (at) QVERIFY2(std::hypot((at->x() - x) * W, (at->y() - y) * H) < 3, qPrintable(QString("found at %1, %2").arg(at->x()).arg(at->y())));
        QVERIFY(!ObjectPictures::whereIs(std::nullopt, path));
        if (cards.contains("EQMODE")) {
            const QString stack = m_dir.filePath("Stacked_9_mosaic_Somewhere_10.0s_LP_20260701-040000.fit");
            QFile::remove(stack);
            QVERIFY(QFile::copy(path, stack));
            QVERIFY(!ObjectPictures::whereIs(ObjectPictures::Place { ra, dec, radius }, stack));
        }
    }

    void showsTheSkyUpright_data()
    {
        QTest::addColumn<QByteArray>("cards");
        QTest::addColumn<bool>("topFirst");
        using namespace SyntheticFits;
        const auto solved = [](double a, double b, double c, double d) {
            return numberCard("CRVAL1", "270.0") + numberCard("CRVAL2", "10.0") + numberCard("CRPIX1", "240.5") + numberCard("CRPIX2", "180.5")
                 + numberCard("CD1_1", QString::number(a)) + numberCard("CD1_2", QString::number(b))
                 + numberCard("CD2_1", QString::number(c)) + numberCard("CD2_2", QString::number(d));
        };
        const auto scaled = [](double across, double up) {
            return numberCard("CRVAL1", "270.0") + numberCard("CRVAL2", "10.0") + numberCard("CRPIX1", "240.5") + numberCard("CRPIX2", "180.5")
                 + numberCard("CDELT1", QString::number(across)) + numberCard("CDELT2", QString::number(up));
        };
        const QByteArray seestar = textCard("CREATOR", "ZWO Seestar S30") + textCard("INSTRUME", "Seestar S30") + textCard("PROGRAM", "7.32");
        const QByteArray top = textCard("ROWORDER", "TOP-DOWN"), bottom = textCard("ROWORDER", "BOTTOM-UP");
        const QByteArray ours = textCard("CREATOR", "Meridian");
        QTest::newRow("nothing known") << QByteArray() << false;
        QTest::newRow("says top") << top << true;
        QTest::newRow("says bottom") << bottom << false;
        QTest::newRow("says bottom against position and telescope") << bottom + solved(-0.001, 0, 0, -0.001) + seestar << false;
        QTest::newRow("says top against position") << top + solved(-0.001, 0, 0, 0.001) << true;
        QTest::newRow("Seestar photo") << seestar << true;
        QTest::newRow("Seestar stack") << seestar + solved(-0.001, 0, 0, -0.001) << true;
        QTest::newRow("Seestar mosaic, turned") << seestar + solved(-0.00103, 0.00042, -0.00042, -0.00103) << true;
        QTest::newRow("quarter turn") << solved(0, -0.001, 0.001, 0) << true;
        QTest::newRow("quarter turn, bottom first") << solved(0, 0.001, 0.001, 0) << false;
        QTest::newRow("position against telescope") << seestar + solved(-0.001, 0, 0, 0.001) << false;
        QTest::newRow("Siril") << textCard("PROGRAM", "Siril 1.4.2") + textCard("INSTRUME", "Seestar S30") + scaled(-0.001, 0.001) << false;
        QTest::newRow("Siril, no position") << textCard("PROGRAM", "Siril 1.4.2") + textCard("INSTRUME", "Seestar S30") << false;
        QTest::newRow("scaled, top first") << scaled(-0.001, -0.001) << true;
        QTest::newRow("empty position") << solved(0, 0, 0, 0) << false;
        QTest::newRow("empty position, Seestar") << solved(0, 0, 0, 0) + seestar << true;
        QTest::newRow("Meridian stack") << ours + textCard("INSTRUME", "Seestar S30") << true;
        QTest::newRow("older Meridian mosaic") << ours << true;
        QTest::newRow("Meridian stack, other camera") << ours + textCard("INSTRUME", "Another") << false;
        QTest::newRow("other camera") << textCard("INSTRUME", "Another") << false;
    }

    void showsTheSkyUpright()
    {
        QFETCH(QByteArray, cards);
        QFETCH(bool, topFirst);
        const auto rightCorner = [&](const QImage &image, const char *what) {
            const QImage seen = image.convertToFormat(QImage::Format_RGB32);
            if (seen.isNull()) { QFAIL(what); return; }
            const int w = seen.width(), h = seen.height();
            const auto corner = [&](bool right, bool low) { return average(seen, QRect((right ? w - 34 : 10), (low ? h - 34 : 10), 24, 24)); };
            const double wanted = corner(false, !topFirst);
            for (const auto &[right, low] : { std::pair(false, topFirst), std::pair(true, false), std::pair(true, true) })
                QVERIFY2(wanted > corner(right, low) + 50, what);
        };
        WebStore store;
        for (const int kind : { 0, 1, 2 }) {
            const QString path = m_dir.filePath("corner.fit");
            QRandomGenerator random(5);
            QVERIFY(writePhoto(path, W, H, kind == 2 ? 3 : 1, cards + (kind == 1 ? SyntheticFits::card("BAYERPAT= 'GRBG    '") : QByteArray()), [&](int x, int y, int) {
                return 1000.0 + random.generateDouble() * 60 + (x < 40 && y < 40 ? 6000 : 0);
            }));
            for (const char *query : { "", "auto=1", "a=0.1&p=99", "auto=1&d=2&b=0.05", "f=1", "f=1&t=1", "t=1" }) {
                const QByteArray what = QByteArray(query) + ", kind " + QByteArray::number(kind);
                rightCorner(PictureMaker::make(path, Look::from(query)), what);
                rightCorner(PictureMaker::make(path, Look::from(query), true), what + ", deep");
                if (QTest::currentTestFailed()) return;
            }
            const QAtomicInt running(PictureMaker::Running);
            const QString small = m_dir.filePath("corner-small.jpg");
            QFile::remove(small);
            QVERIFY(!ObjectPictures::smallPicture(path, Look::from("f=1&t=1"), small, &running, std::nullopt).source.isEmpty());
            rightCorner(QImage(small), "small picture");
            for (const char *ending : { "png", "jpg", "tif" }) {
                const QString target = m_dir.filePath(QString("corner-saved.%1").arg(ending));
                PictureService service;
                QSignalSpy finished(&service, &PictureService::finished);
                service.save(path, "auto=1", target);
                QVERIFY2(finished.wait(20000) && finished[0][0].toBool(), qPrintable(QString(ending) + ": " + (finished.isEmpty() ? QString() : finished[0][1].toString())));
                if (QImageReader::supportedImageFormats().contains(QByteArray(ending))) rightCorner(QImage(target), ending);
                else {
                    const QByteArray bytes = contents(target);
                    QVERIFY2(!bytes.isEmpty(), ending);
                    qInfo("%s cannot be read back here", ending);
                }
                if (QTest::currentTestFailed()) return;
            }
        }
    }

    void olderSmallPicturesAreMadeAgain()
    {
        const QString home = m_dir.filePath("kept"), path = home + "/M 81/Stacked/Stacked_90_M 81_10.0s_IRCUT_20250101-010203.fit";
        QVERIFY(night(path, ColourStack));
        WebStore store;
        const QFileInfo info(path);
        const auto hash = [](const QString &what) { return QString::fromLatin1(QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha1).toHex().left(20)); };
        const QString id = path + '|' + QString::number(info.lastModified().toSecsSinceEpoch()) + '|' + QString::number(info.size());
        const QString old = WebStore::picturesFolder() + "/object-" + hash("M 81") + '-' + hash(id) + ".jpg";
        QVERIFY(QDir().mkpath(WebStore::picturesFolder()));
        QImage stale(200, 150, QImage::Format_RGB32);
        stale.fill(Qt::red);
        stale.setText("Focus", "0.5 0.5");
        QVERIFY(stale.save(old));
        QVERIFY(ObjectPictures::kept(old));
        ObjectPictures stacks(&m_catalog);
        stacks.setFolders({ home });
        PhotoGalleryModel gallery;
        gallery.load({ photo(path, "M 81", "2025-01-01T01:02:03") }, { target("M 81") });
        LibraryPictures pictures(&stacks);
        pictures.setGallery(&gallery);
        pictures.want("M 81");
        QVERIFY(QTest::qWaitFor([&] { return !pictures.reading() && pictures.pictures().contains("M 81"); }, 15000));
        const QString now = QUrl(pictures.pictures().value("M 81").toMap().value("source").toString()).toLocalFile();
        QVERIFY(!now.isEmpty() && now != old && !QFile::exists(old));
    }

    void centresSmallPictures()
    {
        const auto m8 = m_catalog.entries().isEmpty() ? std::nullopt : ObjectPictures(&m_catalog).placeOf("m 8");
        QVERIFY(m8 && std::abs(m8->ra - 270.92) < 0.05 && std::abs(m8->dec + 24.38) < 0.05 && m8->radius > 0.1);
        QVERIFY(!ObjectPictures(&m_catalog).placeOf("Nothing 12"));
        using namespace SyntheticFits;
        const QByteArray cards = numberCard("CRVAL1", "270.0") + numberCard("CRVAL2", "0.0") + numberCard("CRPIX1", "240.5") + numberCard("CRPIX2", "180.5")
                               + numberCard("CD1_1", "-0.001") + numberCard("CD2_2", "-0.001");
        const QString path = m_dir.filePath("edges.fit"), kept = m_dir.filePath("edges.jpg");
        QVERIFY(writePhoto(path, W, H, 3, cards, [](int x, int y, int) {
            if (x < 120 || y >= 280) return 0.0;
            const bool object = std::hypot(x - 390.0, y - 60.0) < 12, brighter = std::hypot(x - 300.0, y - 160.0) < 25;
            return 1000.0 + (x * 7919 + y * 104729) % 97 / 4.0 + (object ? 900 : brighter ? 4000 : 0);
        }));
        Look look;
        look.finish = look.trim = true;
        const QAtomicInt running(PictureMaker::Running);
        const ObjectPictures::Place place { 269.85, 0.12, 0.05 };
        WebStore store;
        const auto made = ObjectPictures::smallPicture(path, look, kept, &running, place);
        const QImage image(kept);
        QVERIFY(!image.isNull() && image.width() < 380);
        const auto lightAt = [&](const QPointF &at) {
            return average(image.convertToFormat(QImage::Format_RGB32), QRect(int(at.x() * image.width()) - 3, int(at.y() * image.height()) - 3, 7, 7));
        };
        QVERIFY2(lightAt(made.focus) > 120 && std::abs(made.focus.x() - 0.75) < 0.04, qPrintable(QString("%1 %2").arg(made.focus.x()).arg(made.focus.y())));
        const auto again = ObjectPictures::kept(kept);
        QVERIFY(again && again->source == made.source && (again->focus - made.focus).manhattanLength() < 0.001);
        const auto plain = ObjectPictures::smallPicture(path, look, m_dir.filePath("middle.jpg"), &running, std::nullopt);
        QCOMPARE(plain.focus, QPointF(0.5, 0.5));
        QVERIFY(QImage(100, 100, QImage::Format_RGB32).save(m_dir.filePath("bare.jpg")));
        QVERIFY(!ObjectPictures::kept(m_dir.filePath("bare.jpg")));
    }

    void changedPhotoIsReadAgain()
    {
        const QString path = m_dir.filePath("again.fit");
        const QDateTime moment = QDateTime::currentDateTime().addDays(-1);
        const auto draw = [&](double light, int planes) {
            if (!writePhoto(path, 120, 90, planes, {}, [&](int, int, int) { return light; })) return -1.0;
            QFile file(path);
            if (!file.open(QIODevice::ReadWrite) || !file.setFileTime(moment, QFileDevice::FileModificationTime)) return -1.0;
            file.close();
            const QImage image = PictureMaker::make(path, Look::from("auto=1"), true);
            return image.isNull() ? -1.0 : average(image.convertToFormat(QImage::Format_RGB32), image.rect());
        };
        const double first = draw(500.0, 1), second = draw(0.0, 3);
        QVERIFY2(first >= 0 && first < 90, qPrintable(QString::number(first)));
        QVERIFY2(second >= 0 && second < 90, qPrintable(QString("the photo from before is still shown, light %1").arg(second)));
    }

    void survivesNonsense_data()
    {
        QTest::addColumn<int>("kind");
        for (int kind = 0; kind < 7; ++kind) QTest::addRow("%d", kind) << kind;
    }

    void survivesNonsense()
    {
        QFETCH(int, kind);
        const QString path = m_dir.filePath("odd.fit");
        const int planes = kind % 2 ? 1 : 3;
        QVERIFY(writePhoto(path, kind == 6 ? 3 : 120, kind == 6 ? 2 : 90, planes, {}, [&](int x, int y, int) {
            const double grain = (x * 7919 + y * 104729) % 97 / 97.0;
            switch (kind) {
            case 0: case 1: return 500.0;
            case 2: return 0.0;
            case 3: return std::numeric_limits<double>::quiet_NaN();
            case 4: return 500.0 + 0.001 * grain;
            case 5: return -20.0 + 6.0 * grain;
            default: return x + 1.0;
            }
        }));
        for (const bool deep : { false, true }) {
            const QImage image = PictureMaker::make(path, Look::from("auto=1"), deep);
            QVERIFY(!image.isNull());
            if (kind < 6) {
                const double sky = average(image.convertToFormat(QImage::Format_RGB32), QRect(10, 10, 100, 70));
                QVERIFY2(sky < 90, qPrintable(QString("sky at %1").arg(sky)));
            }
        }
    }

    void oddNumbersAreSafe_data()
    {
        QTest::addColumn<int>("bits");
        QTest::addColumn<double>("light");
        QTest::addColumn<double>("other");
        const double huge = std::numeric_limits<float>::max(), endless = std::numeric_limits<double>::infinity(), none = std::numeric_limits<double>::quiet_NaN();
        QTest::newRow("8 zeros") << 8 << 0.0 << 0.0;
        QTest::newRow("8 full") << 8 << 255.0 << 255.0;
        QTest::newRow("16 zeros") << 16 << 0.0 << 0.0;
        QTest::newRow("16 lowest") << 16 << -32768.0 << -32768.0;
        QTest::newRow("16 both ends") << 16 << -32768.0 << 32767.0;
        QTest::newRow("huge") << -32 << huge << huge;
        QTest::newRow("huge both ways") << -32 << -huge << huge;
        QTest::newRow("endless") << -32 << endless << -endless;
        QTest::newRow("endless and none") << -32 << endless << none;
        QTest::newRow("large and even") << -32 << 1e8 << 1e8;
        QTest::newRow("tiny") << -32 << 1e-38 << 2e-38;
    }

    void oddNumbersAreSafe()
    {
        QFETCH(int, bits);
        QFETCH(double, light);
        QFETCH(double, other);
        for (const int planes : { 1, 3 }) {
            const QString path = m_dir.filePath(QStringLiteral("numbers-%1.fit").arg(planes));
            QVERIFY(writePhoto(path, 120, 90, planes, {}, [&](int x, int y, int) { return (x + y) % 2 ? other : light; }, bits));
            for (const char *look : { "auto=1", "a=0.1&p=99", "auto=1&f=1" })
                for (const bool deep : { false, true }) {
                    const QByteArray what = QStringLiteral("%1 planes, %2, deep %3").arg(planes).arg(QLatin1String(look)).arg(deep).toUtf8();
                    const QImage image = PictureMaker::make(path, Look::from(QLatin1String(look)), deep);
                    QCOMPARE(image.size(), QSize(120, 90));
                    if (light != other) continue;
                    const double sky = average(image.convertToFormat(QImage::Format_RGB32), image.rect());
                    QVERIFY2(sky < 90, what + ": light " + QByteArray::number(sky));
                }
        }
    }

    void damagedHeadersAreRefused_data()
    {
        QTest::addColumn<QString>("wide");
        QTest::addColumn<QString>("planes");
        QTest::newRow("less than none") << "120" << "-1";
        QTest::newRow("no planes") << "120" << "0";
        QTest::newRow("far too wide") << "1e300" << "3";
        QTest::newRow("too much to count") << "2147483647" << "2147483647";
        QTest::newRow("not a number") << "nan" << "3";
    }

    void damagedHeadersAreRefused()
    {
        QFETCH(QString, wide);
        QFETCH(QString, planes);
        using namespace SyntheticFits;
        QByteArray head = numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", "3") + numberCard("NAXIS1", wide)
                        + numberCard("NAXIS2", "90") + numberCard("NAXIS3", planes) + card("END");
        padToBlock(head, ' ');
        const QString path = m_dir.filePath("damaged.fit");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(head + QByteArray(2880, 0)) > 0);
        file.close();
        QVERIFY(!FitsPixelReader::read(path).valid);
        QVERIFY(!FitsPixelReader::readColor(path, true, true).valid);
        QVERIFY(PictureMaker::make(path, Look::from("auto=1")).isNull());
        QVERIFY(PictureMaker::make(path, Look::from("auto=1"), true).isNull());
    }

    void brightDiscsKeepTheirDetail()
    {
        const QString path = m_dir.filePath("moon.fit");
        QVERIFY(writePhoto(path, W, H, 1, {}, [](int x, int y, int) {
            const double away = std::hypot(x - 240.0, y - 180.0);
            const double grain = (x * 7919 + y * 104729) % 97 / 97.0;
            return away < 130 ? 20000.0 + 12000.0 * std::sin(x * 0.05) * std::sin(y * 0.05) + 60 * grain : 300.0 + 20 * grain;
        }));
        const QImage image = PictureMaker::make(path, Look::from("auto=1"));
        int low = 255, high = 0;
        for (int y = 120; y < 240; ++y)
            for (int x = 180; x < 300; ++x) { const int g = qGray(image.pixel(x, y)); low = std::min(low, g); high = std::max(high, g); }
        QVERIFY2(high - low > 60, qPrintable(QString("the disc is flat, %1 to %2").arg(low).arg(high)));
        QVERIFY2(average(image, QRect(170, 110, 140, 140)) < 215, "the disc is washed out");
    }

    void fixedLookIsAsBefore()
    {
        const QString path = m_dir.filePath("fixed.fit");
        QVERIFY(writePhoto(path, 200, 100, 1, {}, [](int x, int y, int) { return 1.0 + y * 200 + x; }));
        const QImage image = FitsImageProvider::plain(path, Look());
        const auto at = [](double place) { return 1.0 + std::floor(19999 * place); };
        const double noise = (at(0.5) + 1 - at(0.25)) / 0.6745;
        const double low = std::max(at(0.005), at(0.5) + 1 - 2.8 * noise), high = at(0.995);
        int most = 0;
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 200; ++x) {
                const double v = std::clamp((1.0 + y * 200 + x - low) / (high - low), 0.0, 1.0);
                most = std::max(most, std::abs(int(std::asinh(v / 0.1) / std::asinh(10.0) * 255.0 + 0.5) - qGray(image.pixel(x, 99 - y))));
            }
        QVERIFY2(most <= 1, qPrintable(QString("differs by %1").arg(most)));
        QVERIFY(!Look::from("").automatic && !Look::from("a=0.1&p=99").automatic && Look::from("auto=1&d=2").automatic);
    }

    void comparingPagesNeverUseIt()
    {
        for (const char *page : { "CullingView", "BlinkPage", "CometDialog" }) {
            const QByteArray text = contents(QStringLiteral(MERIDIAN_QML_DIR "/%1.qml").arg(page));
            QVERIFY2(!text.contains("mipmap"), page);
            QVERIFY(text.contains("image://fitsprovider/"));
            QVERIFY2(!text.contains("auto=1") && !text.contains("autoStretch"), page);
        }
        const QByteArray viewer = contents(QStringLiteral(MERIDIAN_QML_DIR "/FitsImageViewer.qml"));
        QVERIFY(viewer.contains("stretchA:      viewer.stretchA") && viewer.contains("stretchP:      viewer.stretchP"));
    }

    void savedIsWhatIsShown()
    {
        for (const Kind kind : { RawColour, Mono, ColourStack }) {
            const QString path = m_dir.filePath("saved.fit"), target = m_dir.filePath("saved.png");
            QVERIFY(night(path, kind, 11));
            for (const char *query : { "auto=1", "auto=1&d=2&b=0.05&c=1.2&s=1.3", "a=0.1&p=99", "a=0.05&p=99.9" }) {
                const QImage shown = PictureMaker::make(path, Look::from(query)).convertToFormat(QImage::Format_RGB32);
                const QImage deep = PictureMaker::make(path, Look::from(query), true).convertToFormat(QImage::Format_RGB32);
                const int off = worst(shown, deep);
                QVERIFY2(off <= 3, qPrintable(QString("TIFF, %1, kind %2: %3").arg(query).arg(kind).arg(off)));
                PictureService service;
                QSignalSpy finished(&service, &PictureService::finished);
                service.save(path, query, target);
                QVERIFY(finished.wait(20000) && finished[0][0].toBool());
                QCOMPARE(worst(shown, QImage(target).convertToFormat(QImage::Format_RGB32)), 0);
            }
        }
    }

    void remembersTheSwitch()
    {
        {
            AppSettings settings;
            QVERIFY(settings.autoStretch());
            QSignalSpy changed(&settings, &AppSettings::autoStretchChanged);
            settings.setAutoStretch(false);
            settings.setAutoStretch(false);
            QCOMPARE(changed.size(), 1);
        }
        AppSettings again;
        QVERIFY(!again.autoStretch());
        again.setAutoStretch(true);
        QVERIFY(AppSettings().autoStretch());
    }

    void picksTheObjectPicture()
    {
        const QString home = m_dir.filePath("library");
        const QString stack = home + "/M 51/Stacked/Stacked_90_M 51_10.0s_IRCUT_20250101-010203.fit";
        const QString weaker = home + "/M 51/Stacked/Stacked_20_M 51_10.0s_IRCUT_20250201-010203.fit";
        QStringList photos;
        for (int i = 0; i < 3; ++i) {
            photos << home + QString("/M 51/lights/Light_M 51_10.0s_IRCUT_2025010%1-010203.fit").arg(i + 1);
            QVERIFY(night(photos.last(), RawColour, quint32(20 + i)));
        }
        QVERIFY(night(stack, ColourStack) && night(weaker, ColourStack));

        WebStore store;
        ObjectPictures stacks(&m_catalog);
        stacks.setFolders({ home });
        PhotoGalleryModel gallery;
        const auto reload = [&](const QStringList &paths) {
            QVariantList files;
            for (const QString &path : paths) files << photo(path, "M 51", "2025-01-0" + path.section("_2025010", 1).left(1) + "T01:02:03");
            gallery.load(files, { target("M 51") });
        };
        const auto shown = [](const LibraryPictures &pictures) { return pictures.pictures().value("M 51").toMap().value("path").toString(); };
        const auto kind = [](const LibraryPictures &pictures) { return pictures.pictures().value("M 51").toMap().value("kind").toString(); };
        const auto shows = [&](LibraryPictures &pictures, const QString &path, const QString &what) {
            return QTest::qWaitFor([&] { return !pictures.reading() && !stacks.reading() && shown(pictures) == path && kind(pictures) == what; }, 15000);
        };
        reload(photos);
        {
            LibraryPictures pictures(&stacks);
            pictures.setGallery(&gallery);
            QVERIFY(pictures.pictures().isEmpty());
            pictures.want("M 51");
            QVERIFY(shows(pictures, stack, "stack"));
            const QUrl made(pictures.pictures().value("M 51").toMap().value("source").toString());
            QVERIFY(made.isLocalFile() && !QImage(made.toLocalFile()).isNull());

            QCOMPARE(pictures.objectOf(stack), QString("M 51"));
            pictures.choose("M 51", photos[0]);
            QVERIFY(shows(pictures, photos[0], "chosen"));
            pictures.choose("M 51", weaker);
            QVERIFY(shows(pictures, weaker, "chosen"));
            QCOMPARE(QDir(WebStore::picturesFolder()).entryList({ "object-*.jpg" }).size(), 1);
            pictures.choose("M 51", photos[0]);
            QVERIFY(shows(pictures, photos[0], "chosen"));
        }
        LibraryPictures pictures(&stacks);
        pictures.setGallery(&gallery);
        QCOMPARE(pictures.choices().value("M 51").toString(), photos[0]);
        pictures.want("M 51");
        QVERIFY(shows(pictures, photos[0], "chosen"));

        mark(photos[0]);
        pictures.refresh();
        QVERIFY(shows(pictures, stack, "stack"));
        QCOMPARE(pictures.choices().size(), 1);
        QVERIFY(QFile::remove(photos[0] + ".mrj"));
        pictures.refresh();
        QVERIFY(shows(pictures, photos[0], "chosen"));

        const QString moved = home + "/M 51/night 1/" + QFileInfo(photos[0]).fileName();
        QVERIFY(QDir().mkpath(QFileInfo(moved).path()) && QFile::rename(photos[0], moved));
        reload({ moved, photos[1], photos[2] });
        QVERIFY(shows(pictures, moved, "chosen"));
        QCOMPARE(pictures.choices().value("M 51").toString(), moved);

        pictures.choose("M 51", weaker);
        QVERIFY(shows(pictures, weaker, "chosen"));
        const QString movedStack = home + "/M 51/older/Stacked/" + QFileInfo(weaker).fileName();
        QVERIFY(QDir().mkpath(QFileInfo(movedStack).path()) && QFile::rename(weaker, movedStack));
        stacks.lookAgain();
        QVERIFY(shows(pictures, movedStack, "chosen"));

        QVERIFY(QFile::remove(movedStack));
        stacks.lookAgain();
        QVERIFY(shows(pictures, stack, "stack"));
        pictures.automatic("M 51");
        QVERIFY(pictures.choices().isEmpty());

        mark(stack);
        stacks.lookAgain();
        QVERIFY(shows(pictures, photos[2], "photo"));
        mark(photos[2]);
        pictures.refresh();
        QVERIFY(shows(pictures, photos[1], "photo"));
        QVERIFY(QFile::remove(photos[1]) && QFile::remove(moved));
        reload({ photos[2] });
        QVERIFY(QTest::qWaitFor([&] { return !pictures.reading() && pictures.pictures().isEmpty(); }, 10000));
    }

    void brokenStackGivesWay()
    {
        const QString home = m_dir.filePath("broken");
        const QString light = home + "/lights/Light_M 13_10.0s_IRCUT_20250101-010203.fit";
        QVERIFY(night(light, RawColour));
        QVERIFY(QDir().mkpath(home + "/Stacked"));
        QFile bad(home + "/Stacked/Stacked_90_M 13_10.0s_IRCUT_20250101-010203.fit");
        QVERIFY(bad.open(QIODevice::WriteOnly) && bad.write("not a picture") > 0);
        bad.close();
        ObjectPictures stacks(&m_catalog);
        stacks.setFolders({ home });
        PhotoGalleryModel gallery;
        gallery.load({ photo(light, "M 13", "2025-01-01T01:02:03") }, { target("M 13") });
        LibraryPictures pictures(&stacks);
        pictures.setGallery(&gallery);
        pictures.want("M 13");
        QTRY_COMPARE_WITH_TIMEOUT(pictures.pictures().value("M 13").toMap().value("kind").toString(), QString("photo"), 10000);
        QVERIFY(pictures.pictures().value("M 13").toMap().value("source").toString().startsWith("data:"));
    }

    void stopsAndOnlyWorksForWhatIsVisible()
    {
        const QString home = m_dir.filePath("many");
        QVariantList files, targets;
        for (int i = 0; i < 40; ++i) {
            const QString name = QString("Field %1").arg(i), path = home + QString("/%1/lights/Light_%1_10.0s_LP_20250101-010203.fit").arg(name);
            if (i == 0) QVERIFY(night(path, RawColour));
            else QVERIFY(QDir().mkpath(QFileInfo(path).path()) && QFile::copy(files[0].toMap()["Path"].toString(), path));
            files << photo(path, name, "2025-01-01T01:02:03");
            targets << target(name);
        }
        WebStore store;
        ObjectPictures stacks(&m_catalog);
        stacks.setFolders({ home });
        PhotoGalleryModel gallery;
        gallery.load(files, targets);
        LibraryPictures pictures(&stacks);
        pictures.setGallery(&gallery);
        pictures.want("Field 0");
        QTRY_COMPARE_WITH_TIMEOUT(pictures.pictures().size(), 1, 10000);
        QTRY_VERIFY(!pictures.reading());
        for (int i = 1; i < 40; ++i) pictures.want(QString("Field %1").arg(i));
        for (int i = 3; i < 40; ++i) pictures.leave(QString("Field %1").arg(i));
        QTRY_VERIFY_WITH_TIMEOUT(!pictures.reading(), 10000);
        QVERIFY2(pictures.pictures().size() <= 3 && pictures.pictures().contains("Field 1") && pictures.pictures().contains("Field 2"),
                 qPrintable(QString::number(pictures.pictures().size())));
        for (int i = 3; i < 40; ++i) pictures.want(QString("Field %1").arg(i));
        QElapsedTimer since;
        since.start();
        pictures.stop();
        QTRY_VERIFY_WITH_TIMEOUT(!pictures.reading(), 5000);
        QVERIFY2(since.elapsed() < 1500, qPrintable(QString("stopping took %1 ms").arg(since.elapsed())));
        QVERIFY(pictures.pictures().size() < 12);
        pictures.refresh();
        QTRY_COMPARE_WITH_TIMEOUT(pictures.pictures().size(), 40, 30000);
        QTRY_VERIFY(!pictures.reading());
        for (int i = 0; i < 40; ++i) pictures.leave(QString("Field %1").arg(i));
        for (int i = 0; i < 40; ++i) pictures.want(QString("Field %1").arg(i));
        QVERIFY(!pictures.reading());
        QCOMPARE(pictures.pictures().size(), 40);
        for (int i = 0; i < 40; ++i) pictures.leave(QString("Field %1").arg(i));
        pictures.refresh();
        pictures.want("Field 5");
        QVERIFY(pictures.reading());
        QTRY_VERIFY(!pictures.reading());
    }
};

QTEST_MAIN(TestAutoLook)
#include "tst_autolook.moc"
