#include "fitsparser.h"
#include "fitspixelreader.h"
#include "fitswriter.h"
#include "skyplacement.h"
#include "syntheticfits.h"

#include <QCryptographicHash>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>
#include <limits>
#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#endif

using namespace SyntheticFits;
using FitsWriter::Kind;
using FitsWriter::Outcome;
using FitsWriter::Picture;
using FitsWriter::saveBeside;

namespace {

struct Made {
    int width = 31, height = 17, planes = 1, bitpix = 16;
    QByteArray cards;
};

QByteArray start(const Made &m)
{
    QByteArray h = numberCard("SIMPLE", "T") + numberCard("BITPIX", QString::number(m.bitpix)) + numberCard("NAXIS", m.planes > 1 ? "3" : "2")
                 + numberCard("NAXIS1", QString::number(m.width)) + numberCard("NAXIS2", QString::number(m.height));
    if (m.planes > 1) h += numberCard("NAXIS3", QString::number(m.planes));
    return h;
}

bool put(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

bool make(const QString &path, const Made &m)
{
    QByteArray h = start(m);
    if (m.bitpix == 16) h += numberCard("BZERO", "32768") + numberCard("BSCALE", "1");
    h += m.cards + card("END");
    padToBlock(h, ' ');
    QByteArray data;
    for (int i = 0; i < m.width * m.height * m.planes; ++i) {
        char bytes[4];
        if (m.bitpix == 16) qToBigEndian<qint16>(qint16(i * 7 % 60000 - 32768), bytes);
        else qToBigEndian<float>(float(i) * 0.5f, bytes);
        data.append(bytes, m.bitpix == 16 ? 2 : 4);
    }
    padToBlock(data, '\0');
    return put(path, h + data);
}

QByteArray all(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray sum(const QString &path)
{
    return QCryptographicHash::hash(all(path), QCryptographicHash::Sha256);
}

QList<QByteArray> cardsOf(const QString &path)
{
    QList<QByteArray> cards;
    const QByteArray bytes = all(path);
    for (qsizetype at = 0; at + 80 <= bytes.size(); at += 80) {
        cards << bytes.mid(at, 80);
        if (cards.last().startsWith("END     ")) return cards;
    }
    return {};
}

struct Pixels {
    std::vector<std::vector<float>> planes;
    int width, height;

    Pixels(int w, int h, int count) : width(w), height(h)
    {
        for (int c = 0; c < count; ++c) {
            planes.emplace_back(size_t(w) * h);
            for (size_t i = 0; i < planes.back().size(); ++i) planes.back()[i] = float(c * 1000) + float(i) * 0.37f - 5.0f;
        }
    }

    operator Picture() const
    {
        Picture picture { width, height, {} };
        for (const auto &plane : planes) picture.planes.push_back(&plane);
        return picture;
    }
};

QStringList filesIn(const QString &folder)
{
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
}

}

class TestFitsWriter : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void pixelsComeBack_data();
    void pixelsComeBack();
    void mosaicStaysAMosaic();
    void mosaicBecomesColour();
    void aColourPhotoKeepsItsPattern();
    void everyLineIsKept();
    void linesAboutTheDataGo();
    void longHistoryIsSplit();
    void noHistoryAddsNoLine();
    void theFileIsWhole_data();
    void theFileIsWhole();
    void missingPixelsStayMissing();
    void namesAreNeverTakenTwice();
    void aFileThatAppearsMeanwhileIsKept();
    void theGlowHasItsOwnName();
    void anotherFolder();
    void namesInEveryLanguage_data();
    void namesInEveryLanguage();
    void theSizeMustMatch_data();
    void theSizeMustMatch();
    void damagedOriginals_data();
    void damagedOriginals();
    void notOnTheTelescope();
    void withoutPermission();
    void aFullDiskLeavesNothing();
    void stoppingLeavesNothing_data();
    void stoppingLeavesNothing();

private:
    QString at(const QString &name) const { return m_dir->filePath(name); }

    std::unique_ptr<QTemporaryDir> m_dir;
};

void TestFitsWriter::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_dir->isValid());
}

void TestFitsWriter::pixelsComeBack_data()
{
    QTest::addColumn<int>("planes");
    QTest::addColumn<int>("bitpix");
    QTest::addColumn<QString>("order");
    for (const int planes : { 1, 3 })
        for (const int bitpix : { 16, -32 })
            for (const char *order : { "", "TOP-DOWN", "BOTTOM-UP" })
                QTest::addRow("%d planes, %d bits, %s", planes, bitpix, *order ? order : "no order") << planes << bitpix << QString(order);
}

void TestFitsWriter::pixelsComeBack()
{
    QFETCH(int, planes);
    QFETCH(int, bitpix);
    QFETCH(QString, order);
    const QString original = at("M 42.fit");
    Made m;
    m.planes = planes;
    m.bitpix = bitpix;
    m.cards = textCard("CREATOR", "ZWO Seestar S30");
    if (!order.isEmpty()) m.cards += textCard("ROWORDER", order);
    QVERIFY(make(original, m));
    QVERIFY(QFile::setPermissions(original, QFileDevice::ReadOwner));
    const QByteArray before = sum(original);
    const QDateTime changed = QFileInfo(original).lastModified();

    const Pixels pixels(m.width, m.height, planes);
    const auto saved = saveBeside(original, pixels, "Meridian: light pollution removed");
    QCOMPARE(saved.outcome, Outcome::Saved);
    QCOMPARE(saved.path, at("M 42_no-glow.fit"));

    const auto back = FitsPixelReader::readColor(saved.path, true, true);
    QVERIFY(back.valid);
    QCOMPARE(back.width, m.width);
    QCOMPARE(back.height, m.height);
    QCOMPARE(back.channels, planes);
    if (planes == 3) {
        QVERIFY(back.r == pixels.planes[0]);
        QVERIFY(back.g == pixels.planes[1]);
        QVERIFY(back.b == pixels.planes[2]);
    } else {
        QVERIFY(back.luma == pixels.planes[0]);
    }
    const auto header = FitsParser::parseHeader(saved.path);
    QCOMPARE(header.value("BITPIX").toInt(), -32);
    QCOMPARE(SkyPlacement::topRowFirst(header), SkyPlacement::topRowFirst(FitsParser::parseHeader(original)));
    QCOMPARE(SkyPlacement::topRowFirst(header), order != "BOTTOM-UP");
    QCOMPARE(sum(original), before);
    QCOMPARE(QFileInfo(original).lastModified(), changed);
    QCOMPARE(filesIn(m_dir->path()).size(), 2);
}

void TestFitsWriter::mosaicStaysAMosaic()
{
    Made m;
    m.width = 32;
    m.height = 18;
    m.cards = textCard("BAYERPAT", "GRBG") + numberCard("XBAYROFF", "0") + numberCard("YBAYROFF", "0");
    QVERIFY(make(at("a.fit"), m));
    const Pixels pixels(m.width, m.height, 1);
    const auto saved = saveBeside(at("a.fit"), pixels, "x");
    QCOMPARE(saved.outcome, Outcome::Saved);
    const auto back = FitsPixelReader::readColor(saved.path, true, true);
    QCOMPARE(back.bayerPattern, QString("GRBG"));
    QCOMPARE(back.channels, 3);
    QCOMPARE(back.g[0], pixels.planes[0][0]);
    QCOMPARE(back.r[1], pixels.planes[0][1]);
    QVERIFY(cardsOf(saved.path).contains(numberCard("YBAYROFF", "0")));
}

void TestFitsWriter::mosaicBecomesColour()
{
    Made m;
    m.width = 32;
    m.height = 18;
    m.cards = textCard("BAYERPAT", "GRBG") + numberCard("XBAYROFF", "0") + numberCard("YBAYROFF", "0") + textCard("ROWORDER", "TOP-DOWN");
    QVERIFY(make(at("a.fit"), m));
    const Pixels pixels(m.width, m.height, 3);
    const auto saved = saveBeside(at("a.fit"), pixels, "x");
    QCOMPARE(saved.outcome, Outcome::Saved);
    const auto cards = cardsOf(saved.path);
    QCOMPARE(cards.size(), 9);
    QVERIFY(cards[1].startsWith("BITPIX  =                  -32 "));
    QVERIFY(cards[2].startsWith("NAXIS   =                    3 "));
    QCOMPARE(cards[3], numberCard("NAXIS1", "32"));
    QCOMPARE(cards[4], numberCard("NAXIS2", "18"));
    QVERIFY(cards[5].startsWith("NAXIS3  =                    3 "));
    QCOMPARE(cards[6], textCard("ROWORDER", "TOP-DOWN"));
    const auto back = FitsPixelReader::readColor(saved.path, true, true);
    QVERIFY(back.valid && back.bayerPattern.isEmpty());
    QVERIFY(back.r == pixels.planes[0] && back.g == pixels.planes[1] && back.b == pixels.planes[2]);
}

void TestFitsWriter::aColourPhotoKeepsItsPattern()
{
    Made m;
    m.planes = 3;
    m.cards = textCard("BAYERPAT", "GRBG");
    QVERIFY(make(at("a.fit"), m));
    const Pixels pixels(m.width, m.height, 3);
    const auto saved = saveBeside(at("a.fit"), pixels, "x");
    QCOMPARE(saved.outcome, Outcome::Saved);
    QVERIFY(cardsOf(saved.path).contains(textCard("BAYERPAT", "GRBG")));
    const auto back = FitsPixelReader::readColor(saved.path, true, true);
    QVERIFY(back.r == pixels.planes[0] && back.b == pixels.planes[2]);
}

void TestFitsWriter::everyLineIsKept()
{
    Made m;
    QByteArray odd = card("OBJECT  = 'Caf");
    odd[14] = char(0xe9);
    odd[15] = '\'';
    odd[70] = '\t';
    m.cards = numberCard("EXTEND", "T")
            + card("LONGSTR = 'A long text that goes on in the next line, with it''s own quote / &'")
            + card("CONTINUE  'and on &'") + card("CONTINUE  'and ends' / here")
            + card("HIERARCH ZWO CAMERA GAIN = 80 / dB") + card("COMMENT = this only looks like a value")
            + card("COMMENT one") + card("COMMENT one") + card("HISTORY BZERO = 5") + card("") + odd
            + card("FILTER  = 'LP'") + card("FILTER  = 'IRCUT'") + card("EXPTIME = 10.") + card("RA      =            83.82210001 / [deg]")
            + card("MY-ODD_K=1") + card("LASTONE = 'x'") + card("") + card("");
    for (int i = 0; i < 60; ++i) m.cards += numberCard(QString("KEY%1").arg(i), QString::number(i));
    QVERIFY(make(at("a.fit"), m));
    const Pixels pixels(m.width, m.height, 1);
    const auto saved = saveBeside(at("a.fit"), pixels, "What was done");
    QCOMPARE(saved.outcome, Outcome::Saved);

    auto wanted = cardsOf(at("a.fit"));
    wanted[1] = card(QString("BITPIX  = %1").arg(-32, 20));
    wanted.remove(5, 2);
    wanted.insert(wanted.size() - 1, card("HISTORY What was done"));
    const auto found = cardsOf(saved.path);
    QCOMPARE(found.size(), wanted.size());
    for (int i = 0; i < found.size(); ++i) QCOMPARE(found[i], wanted[i]);
}

void TestFitsWriter::linesAboutTheDataGo()
{
    Made m;
    m.cards = numberCard("BLANK", "-32768") + numberCard("DATAMIN", "0") + numberCard("DATAMAX", "65535") + textCard("CHECKSUM", "abcdefghijklmnop")
            + card("DATASUM = '123&'") + card("CONTINUE  '456'") + card("AFTER   = 'kept&'") + card("CONTINUE  'too'");
    QVERIFY(make(at("a.fit"), m));
    const Pixels pixels(m.width, m.height, 1);
    const auto saved = saveBeside(at("a.fit"), pixels, "x");
    QCOMPARE(saved.outcome, Outcome::Saved);
    const auto cards = cardsOf(saved.path);
    QCOMPARE(cards.size(), 9);
    QCOMPARE(cards[5], card("AFTER   = 'kept&'"));
    QCOMPARE(cards[6], card("CONTINUE  'too'"));
}

void TestFitsWriter::longHistoryIsSplit()
{
    QVERIFY(make(at("a.fit"), {}));
    const Pixels pixels(31, 17, 1);
    const QString text = QString("Removed the sky glow, 12 points, \u03b1 = 0.5, Caf\u00e9\nsecond line ").append(QString("word ").repeated(30)) + QString(100, 'z') + " end";
    const auto saved = saveBeside(at("a.fit"), pixels, text);
    QCOMPARE(saved.outcome, Outcome::Saved);
    QString joined;
    int lines = 0;
    for (const QByteArray &line : cardsOf(saved.path)) {
        if (!line.startsWith("HISTORY ")) continue;
        QVERIFY(std::all_of(line.begin(), line.end(), [](char c) { return c >= 32 && c < 127; }));
        joined += QString::fromLatin1(line.mid(8)).trimmed() + ' ';
        ++lines;
    }
    QVERIFY(lines > 3);
    QVERIFY(joined.startsWith("Removed the sky glow, 12 points, alpha = 0.5, Cafe second line word"));
    QCOMPARE(joined.count("word"), 30);
    QCOMPARE(joined.count('z'), 100);
    QVERIFY(joined.endsWith(" end "));
}

void TestFitsWriter::noHistoryAddsNoLine()
{
    QVERIFY(make(at("a.fit"), {}));
    const auto saved = saveBeside(at("a.fit"), Pixels(31, 17, 1), "  ");
    QCOMPARE(saved.outcome, Outcome::Saved);
    QCOMPARE(cardsOf(saved.path).size(), 6);
}

void TestFitsWriter::theFileIsWhole_data()
{
    QTest::addColumn<int>("cards");
    for (const int cards : { 0, 27, 28, 29, 30, 64, 65, 500 }) QTest::addRow("%d", cards) << cards;
}

void TestFitsWriter::theFileIsWhole()
{
    QFETCH(int, cards);
    Made m;
    for (int i = 0; i < cards; ++i) m.cards += numberCard(QString("K%1").arg(i), "1");
    QVERIFY(make(at("a.fit"), m));
    const Pixels pixels(m.width, m.height, 1);
    const auto saved = saveBeside(at("a.fit"), pixels, "x");
    QCOMPARE(saved.outcome, Outcome::Saved);
    const QByteArray bytes = all(saved.path);
    const qsizetype header = (cardsOf(saved.path).size() * 80 + 2879) / 2880 * 2880;
    const qsizetype data = m.width * m.height * 4;
    QCOMPARE(bytes.size(), header + (data + 2879) / 2880 * 2880);
    QVERIFY(bytes.mid(cardsOf(saved.path).size() * 80, header - cardsOf(saved.path).size() * 80).trimmed().isEmpty());
    QCOMPARE(bytes.mid(header + data).count('\0'), bytes.size() - header - data);
    QVERIFY(FitsPixelReader::readColor(saved.path, true, true).luma == pixels.planes[0]);
}

void TestFitsWriter::missingPixelsStayMissing()
{
    QVERIFY(make(at("a.fit"), {}));
    Pixels pixels(31, 17, 1);
    pixels.planes[0][40] = std::numeric_limits<float>::quiet_NaN();
    const auto saved = saveBeside(at("a.fit"), pixels, "x");
    QCOMPARE(saved.outcome, Outcome::Saved);
    const auto back = FitsPixelReader::readColor(saved.path, true, true);
    QVERIFY(std::isnan(back.luma[40]));
    QCOMPARE(back.luma[41], pixels.planes[0][41]);
}

void TestFitsWriter::namesAreNeverTakenTwice()
{
    QVERIFY(make(at("a.b.fits"), {}));
    QVERIFY(QDir(m_dir->path()).mkdir("a.b_no-glow_2.fit"));
    const Pixels pixels(31, 17, 1);
    QCOMPARE(saveBeside(at("a.b.fits"), pixels, "x").path, at("a.b_no-glow.fit"));
    const QByteArray first = sum(at("a.b_no-glow.fit"));
    QCOMPARE(saveBeside(at("a.b.fits"), pixels, "other").path, at("a.b_no-glow_1.fit"));
    QCOMPARE(saveBeside(at("a.b.fits"), pixels, "x").path, at("a.b_no-glow_3.fit"));
    QCOMPARE(sum(at("a.b_no-glow.fit")), first);
}

void TestFitsWriter::aFileThatAppearsMeanwhileIsKept()
{
    QVERIFY(make(at("a.fit"), {}));
    const auto saved = saveBeside(at("a.fit"), Pixels(31, 17, 1), "x", Kind::NoGlow, {}, {}, [&] {
        put(at("a_no-glow.fit"), "someone else's");
        return false;
    });
    QCOMPARE(saved.outcome, Outcome::Saved);
    QCOMPARE(saved.path, at("a_no-glow_1.fit"));
    QCOMPARE(all(at("a_no-glow.fit")), QByteArray("someone else's"));
    QVERIFY(FitsPixelReader::read(saved.path).valid);
}

void TestFitsWriter::theGlowHasItsOwnName()
{
    QVERIFY(make(at("a.fit"), {}));
    const Pixels pixels(31, 17, 1);
    QCOMPARE(saveBeside(at("a.fit"), pixels, "x", Kind::Glow).path, at("a_glow.fit"));
    QCOMPARE(saveBeside(at("a.fit"), pixels, "x", Kind::Glow).path, at("a_glow_1.fit"));
    QCOMPARE(saveBeside(at("a.fit"), pixels, "x").path, at("a_no-glow.fit"));
}

void TestFitsWriter::anotherFolder()
{
    QVERIFY(make(at("a.fit"), {}));
    QVERIFY(QDir(m_dir->path()).mkdir("else"));
    const Pixels pixels(31, 17, 1);
    QCOMPARE(saveBeside(at("a.fit"), pixels, "x", Kind::NoGlow, {}, at("else")).path, at("else/a_no-glow.fit"));
    QCOMPARE(filesIn(m_dir->path()), QStringList({ "a.fit", "else" }));
    QCOMPARE(saveBeside(at("a.fit"), pixels, "x", Kind::NoGlow, {}, at("missing")).outcome, Outcome::CannotWrite);
    QVERIFY(!QFileInfo::exists(at("missing")));
}

void TestFitsWriter::namesInEveryLanguage_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("umlauts") << QString::fromUtf8("Größe Übung äöü");
    QTest::newRow("japanese") << QString::fromUtf8("星雲 オリオン");
    QTest::newRow("arabic") << QString::fromUtf8("سديم");
    QTest::newRow("percent") << QString("M 42 %1 100% #a");
}

void TestFitsWriter::namesInEveryLanguage()
{
    QFETCH(QString, name);
    QVERIFY(QDir(m_dir->path()).mkdir(name));
    const QString original = at(name + '/' + name + ".fit");
    QVERIFY(make(original, {}));
    const auto saved = saveBeside(original, Pixels(31, 17, 1), name);
    QCOMPARE(saved.outcome, Outcome::Saved);
    QCOMPARE(saved.path, at(name + '/' + name + "_no-glow.fit"));
    QVERIFY(FitsPixelReader::read(saved.path).valid);
}

void TestFitsWriter::theSizeMustMatch_data()
{
    QTest::addColumn<int>("originalPlanes");
    QTest::addColumn<bool>("mosaic");
    QTest::addColumn<int>("width");
    QTest::addColumn<int>("height");
    QTest::addColumn<int>("planes");
    QTest::newRow("narrower") << 1 << false << 30 << 17 << 1;
    QTest::newRow("turned") << 1 << false << 17 << 31 << 1;
    QTest::newRow("half") << 1 << true << 15 << 8 << 3;
    QTest::newRow("no pixels") << 1 << false << 31 << 17 << 0;
    QTest::newRow("two planes") << 1 << false << 31 << 17 << 2;
    QTest::newRow("four planes") << 4 << false << 31 << 17 << 3;
    QTest::newRow("colour from one colour") << 1 << false << 31 << 17 << 3;
    QTest::newRow("one colour from colour") << 3 << false << 31 << 17 << 1;
}

void TestFitsWriter::theSizeMustMatch()
{
    QFETCH(int, originalPlanes);
    QFETCH(bool, mosaic);
    QFETCH(int, width);
    QFETCH(int, height);
    QFETCH(int, planes);
    Made m;
    m.planes = originalPlanes;
    if (mosaic) m.cards = textCard("BAYERPAT", "RGGB");
    QVERIFY(make(at("a.fit"), m));
    QCOMPARE(saveBeside(at("a.fit"), Pixels(width, height, planes), "x").outcome, Outcome::WrongSize);
    Pixels tooFew(m.width, m.height, originalPlanes == 3 ? 3 : 1);
    tooFew.planes.back().pop_back();
    QCOMPARE(saveBeside(at("a.fit"), tooFew, "x").outcome, Outcome::WrongSize);
    Picture none { m.width, m.height, { nullptr } };
    QCOMPARE(saveBeside(at("a.fit"), none, "x").outcome, Outcome::WrongSize);
    QCOMPARE(filesIn(m_dir->path()), QStringList("a.fit"));
}

void TestFitsWriter::damagedOriginals_data()
{
    QTest::addColumn<QByteArray>("bytes");
    const QByteArray good = start({});
    QByteArray whole = good + card("END");
    padToBlock(whole, ' ');
    QTest::newRow("empty") << QByteArray();
    QTest::newRow("not a FITS") << QByteArray("\xff\xd8\xff\xe0").repeated(2000);
    QTest::newRow("cut in the first line") << good.left(50);
    QTest::newRow("cut after some lines") << good.left(400);
    QTest::newRow("no end") << good + card("COMMENT x").repeated(200);
    QTest::newRow("no size") << QByteArray(whole).replace("NAXIS1  =", "NAXISX  =");
    QTest::newRow("size of zero") << QByteArray(whole).replace(numberCard("NAXIS2", "17"), numberCard("NAXIS2", "0"));
    QTest::newRow("negative size") << QByteArray(whole).replace(numberCard("NAXIS2", "17"), numberCard("NAXIS2", "-17"));
    QTest::newRow("no picture") << QByteArray(whole).replace(numberCard("NAXIS", "2"), numberCard("NAXIS", "0"));
    QTest::newRow("a film") << QByteArray(whole).replace(numberCard("NAXIS", "2"), numberCard("NAXIS", "4"));
}

void TestFitsWriter::damagedOriginals()
{
    QFETCH(QByteArray, bytes);
    QVERIFY(put(at("a.fit"), bytes));
    QCOMPARE(saveBeside(at("a.fit"), Pixels(31, 17, 1), "x").outcome, Outcome::UnreadableOriginal);
    QCOMPARE(all(at("a.fit")), bytes);
    QCOMPARE(filesIn(m_dir->path()), QStringList("a.fit"));
    QCOMPARE(saveBeside(at("missing.fit"), Pixels(31, 17, 1), "x").outcome, Outcome::UnreadableOriginal);
}

void TestFitsWriter::notOnTheTelescope()
{
    QVERIFY(QDir(m_dir->path()).mkpath("Seestar/MyWorks/M 42"));
    QVERIFY(QDir(m_dir->path()).mkpath("Seestar 2"));
    const QString telescope = at("Seestar"), original = at("Seestar/MyWorks/M 42/a.fit");
    QVERIFY(make(original, {}));
    const Pixels pixels(31, 17, 1);
    QCOMPARE(saveBeside(original, pixels, "x", Kind::NoGlow, telescope).outcome, Outcome::OnTelescope);
    QCOMPARE(saveBeside(original, pixels, "x", Kind::NoGlow, telescope, telescope + "/MyWorks").outcome, Outcome::OnTelescope);
    QCOMPARE(saveBeside(original, pixels, "x", Kind::NoGlow, telescope, at("Seestar 2/../Seestar")).outcome, Outcome::OnTelescope);
#ifndef Q_OS_WIN
    QVERIFY(QFile::link(telescope, at("link")));
    QCOMPARE(saveBeside(original, pixels, "x", Kind::NoGlow, telescope, at("link/MyWorks")).outcome, Outcome::OnTelescope);
#endif
    QCOMPARE(filesIn(at("Seestar/MyWorks/M 42")), QStringList("a.fit"));
    QCOMPARE(filesIn(at("Seestar/MyWorks")), QStringList("M 42"));
    QCOMPARE(saveBeside(original, pixels, "x", Kind::NoGlow, telescope, at("Seestar 2")).path, at("Seestar 2/a_no-glow.fit"));
}

void TestFitsWriter::withoutPermission()
{
#ifdef Q_OS_LINUX
    if (geteuid() == 0) QSKIP("Everything is allowed for the administrator.");
    QVERIFY(QDir(m_dir->path()).mkdir("closed"));
    const QString folder = at("closed"), original = at("closed/a.fit");
    QVERIFY(make(original, {}));
    QVERIFY(QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    const auto open = qScopeGuard([&] { QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); });
    QCOMPARE(saveBeside(original, Pixels(31, 17, 1), "x").outcome, Outcome::CannotWrite);
    QCOMPARE(filesIn(folder), QStringList("a.fit"));
#else
    QSKIP("Needs a folder without write permission.");
#endif
}

void TestFitsWriter::aFullDiskLeavesNothing()
{
#ifdef Q_OS_LINUX
    Made m;
    m.width = m.height = 400;
    QVERIFY(make(at("a.fit"), m));
    const QByteArray before = sum(at("a.fit"));
    const Pixels pixels(400, 400, 1);
    rlimit old {};
    QCOMPARE(getrlimit(RLIMIT_FSIZE, &old), 0);
    const auto handler = std::signal(SIGXFSZ, SIG_IGN);
    for (const rlim_t room : { 0, 1000, 100000, 642879 }) {
        rlimit small = old;
        small.rlim_cur = room;
        QCOMPARE(setrlimit(RLIMIT_FSIZE, &small), 0);
        const auto saved = saveBeside(at("a.fit"), pixels, "x");
        setrlimit(RLIMIT_FSIZE, &old);
        QCOMPARE(saved.outcome, Outcome::CannotWrite);
        QVERIFY(saved.path.isEmpty());
        QCOMPARE(filesIn(m_dir->path()), QStringList("a.fit"));
    }
    std::signal(SIGXFSZ, handler);
    QCOMPARE(sum(at("a.fit")), before);
    QCOMPARE(saveBeside(at("a.fit"), pixels, "x").outcome, Outcome::Saved);
#else
    QSKIP("Needs a file size limit.");
#endif
}

void TestFitsWriter::stoppingLeavesNothing_data()
{
    QTest::addColumn<int>("after");
    QTest::addColumn<qint64>("atLeast");
    QTest::newRow("at once") << 0 << qint64(0);
    QTest::newRow("halfway") << 3 << qint64(4 * 1024 * 1024);
    QTest::newRow("at the very end") << -1 << qint64(3 * 1200 * 1200 * 4);
}

void TestFitsWriter::stoppingLeavesNothing()
{
    QFETCH(int, after);
    QFETCH(qint64, atLeast);
    Made m;
    m.width = m.height = 1200;
    m.planes = 3;
    QVERIFY(make(at("a.fit"), m));
    const QByteArray before = sum(at("a.fit"));
    const Pixels pixels(1200, 1200, 3);
    qint64 written = 0;
    int calls = 0;
    const auto saved = saveBeside(at("a.fit"), pixels, "x", Kind::NoGlow, {}, {}, [&] {
        written = 0;
        for (const QString &name : filesIn(m_dir->path())) if (name != "a.fit") written = QFileInfo(at(name)).size();
        ++calls;
        return after < 0 ? written >= atLeast : calls > after;
    });
    QCOMPARE(saved.outcome, Outcome::Stopped);
    QVERIFY(saved.path.isEmpty());
    QVERIFY(written >= atLeast);
    QCOMPARE(filesIn(m_dir->path()), QStringList("a.fit"));
    QCOMPARE(sum(at("a.fit")), before);
}

QTEST_GUILESS_MAIN(TestFitsWriter)
#include "tst_fitswriter.moc"
