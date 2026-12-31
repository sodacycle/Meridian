#include "fitswriter.h"
#include "fitspixelreader.h"
#include "pathrules.h"
#include "seestarservice.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <QStorageInfo>
#include <QUuid>
#include <QtEndian>
#include <algorithm>
#include <filesystem>
#include <optional>
#ifdef Q_OS_WIN
#include <io.h>
#else
#include <unistd.h>
#endif

namespace FitsWriter {

namespace {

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

bool writeFloats(QFileDevice &file, const std::vector<float> &pixels, const Check &check)
{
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
    return true;
}

bool fillBlock(QFileDevice &file, size_t values)
{
    const QByteArray zeros(qsizetype((2880 - values * sizeof(float) % 2880) % 2880), '\0');
    return file.write(zeros) == zeros.size();
}

struct Header {
    QList<QByteArray> cards;
    int width = 0, height = 0, planes = 0;
    bool mosaic = false;
};

struct Halted {};

QByteArray keyOf(const QByteArray &card)
{
    return card.at(8) == '=' ? card.left(8).trimmed() : QByteArray();
}

std::optional<Header> headerOf(const QString &path)
{
    constexpr int kMostBlocks = 5000;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    Header header;
    QHash<QByteArray, int> numbers;
    bool ended = false;
    for (int n = 0; n < kMostBlocks && !ended; ++n) {
        const QByteArray block = file.read(2880);
        if (block.isEmpty() || (n == 0 && !block.startsWith("SIMPLE  ="))) return std::nullopt;
        for (qsizetype at = 0; at + 80 <= block.size(); at += 80) {
            const QByteArray card = block.mid(at, 80);
            if (card.startsWith("END     ")) { ended = true; break; }
            header.cards << card;
            const QByteArray key = keyOf(card);
            if (key.startsWith("NAXIS")) numbers[key] = FitsPixelReader::whole(card.mid(10).split('/').first().trimmed().toDouble());
            else if (key == "BAYERPAT") header.mosaic = true;
        }
    }
    const int axes = numbers.value("NAXIS");
    if (!ended || axes < 2 || axes > 999) return std::nullopt;
    for (int n = 4; n <= axes; ++n)
        if (numbers.value("NAXIS" + QByteArray::number(n)) != 1) return std::nullopt;
    header.width = numbers.value("NAXIS1");
    header.height = numbers.value("NAXIS2");
    header.planes = axes >= 3 ? numbers.value("NAXIS3") : 1;
    if (header.width <= 0 || header.height <= 0 || header.planes <= 0) return std::nullopt;
    return header;
}

QByteArray historyCards(const QString &text)
{
    constexpr qsizetype kRoom = 72;
    QByteArray cards;
    QString line;
    const auto finish = [&] {
        if (!line.isEmpty()) cards += fitsCard("HISTORY " + line);
        line.clear();
    };
    for (QString word : plainLetters(text).split(' ', Qt::SkipEmptyParts)) {
        if (line.size() + 1 + word.size() > kRoom) finish();
        for (; word.size() > kRoom; word = word.mid(kRoom)) cards += fitsCard("HISTORY " + word.left(kRoom));
        line += (line.isEmpty() ? QString() : QStringLiteral(" ")) + word;
    }
    finish();
    return cards;
}

QByteArray newHeader(const Header &header, int planes, const QString &history)
{
    static const QSet<QByteArray> aboutTheData { "BSCALE", "BZERO", "BLANK", "DATAMIN", "DATAMAX", "CHECKSUM", "DATASUM" };
    static const QSet<QByteArray> aboutTheMosaic { "BAYERPAT", "XBAYROFF", "YBAYROFF" };
    const bool nowColour = planes != header.planes;
    QByteArray text;
    bool left = false;
    for (const QByteArray &card : header.cards) {
        const QByteArray key = keyOf(card);
        if (left && card.startsWith("CONTINUE")) continue;
        const bool axis = nowColour && key.startsWith("NAXIS") && key != "NAXIS1" && key != "NAXIS2";
        left = aboutTheData.contains(key) || (nowColour && aboutTheMosaic.contains(key)) || (axis && key != "NAXIS");
        if (left) continue;
        if (key == "BITPIX") text += fitsKeyword("BITPIX", "-32");
        else if (axis) text += fitsKeyword("NAXIS", "3");
        else text += card;
        if (nowColour && key == "NAXIS2") text += fitsKeyword("NAXIS3", "3");
    }
    text += historyCards(history) + fitsCard("END");
    return text + QByteArray((2880 - text.size() % 2880) % 2880, ' ');
}

bool onTelescope(const QString &folder, const QString &telescope)
{
    if (PathRules::inside(folder, telescope)) return true;
    const QStorageInfo drive(folder);
    return drive.isValid() && SeestarService::isTelescope(drive.name(), QString::fromUtf8(drive.device()));
}

QString takeName(const QDir &folder, const QString &stem)
{
    for (int n = 0; ; ++n) {
        const QString path = folder.absoluteFilePath(stem + (n ? QStringLiteral("_%1").arg(n) : QString()) + QStringLiteral(".fit"));
        QFile place(path);
        if (place.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return path;
        const QFileInfo taken(path);
        if (!taken.exists() && !taken.isSymLink()) return {};
    }
}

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

    if (!writeFloats(file, pixels, check) || !fillBlock(file, pixels.size()))
        return false;

    check();
    return file.commit();
}

Result saveBeside(const QString &original, const Picture &picture, const QString &history, Kind kind,
                  const QString &telescope, const QString &folder, const std::function<bool()> &stopped)
{
    const QFileInfo source(original);
    const QDir home(folder.isEmpty() ? source.absolutePath() : folder);
    if (onTelescope(home.absolutePath(), telescope)) return { Outcome::OnTelescope, {} };

    const auto header = headerOf(original);
    if (!header) return { Outcome::UnreadableOriginal, {} };
    const int planes = int(picture.planes.size());
    const size_t each = size_t(header->width) * size_t(header->height);
    if (picture.width != header->width || picture.height != header->height || (planes != 1 && planes != 3)
        || (planes != header->planes && !(header->mosaic && header->planes == 1))
        || !std::all_of(picture.planes.begin(), picture.planes.end(), [&](const auto *plane) { return plane && plane->size() == each; }))
        return { Outcome::WrongSize, {} };

    if (!home.exists()) return { Outcome::CannotWrite, {} };
    const QString partial = home.absoluteFilePath(QStringLiteral(".meridian-%1.part").arg(QUuid::createUuid().toString(QUuid::Id128)));
    QFile file(partial);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return { Outcome::CannotWrite, {} };
    const auto tidy = qScopeGuard([&] {
        file.close();
        PathRules::patiently([&] { return !QFileInfo::exists(partial) || QFile::remove(partial); });
    });

    const Check check = [&] { if (stopped && stopped()) throw Halted(); };
    try {
        check();
        const QByteArray text = newHeader(*header, planes, history);
        if (file.write(text) != text.size()) return { Outcome::CannotWrite, {} };
        for (const auto *plane : picture.planes)
            if (!writeFloats(file, *plane, check)) return { Outcome::CannotWrite, {} };
        if (!fillBlock(file, each * size_t(planes)) || !file.flush()) return { Outcome::CannotWrite, {} };
        reachDisk(file);
        file.close();
        check();
    } catch (const Halted &) {
        return { Outcome::Stopped, {} };
    }
    if (file.error() != QFileDevice::NoError) return { Outcome::CannotWrite, {} };

    const QString path = takeName(home, source.completeBaseName() + (kind == Kind::Glow ? QStringLiteral("_glow") : QStringLiteral("_no-glow")));
    if (path.isEmpty()) return { Outcome::CannotWrite, {} };
    const bool moved = PathRules::patiently([&] {
        std::error_code failure;
        std::filesystem::rename(PathRules::nativePath(partial), PathRules::nativePath(path), failure);
        return !failure;
    });
    if (moved) return { Outcome::Saved, path };
    if (QFileInfo(path).size() == 0) QFile::remove(path);
    return { Outcome::CannotWrite, {} };
}

}
