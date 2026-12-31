#include "objectpictures.h"
#include "catalogservice.h"
#include "fitsparser.h"
#include "fitspixelreader.h"
#include "fitsscanner.h"
#include "pathrules.h"
#include "picturemaker.h"
#include "skyplacement.h"
#include "webstore.h"
#include "workers.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QScopeGuard>
#include <QDirIterator>
#include <QFutureWatcher>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTextDocument>
#include <QUrlQuery>
#include <QtConcurrent>

namespace {

constexpr int    kWidth       = 720;
constexpr int    kWanted      = 60;
constexpr int    kPerRequest  = 50;
constexpr qint64 kFreshFor    = 30LL * 24 * 3600;
constexpr qint64 kAskAgain    = 7LL * 24 * 3600;
constexpr qint64 kBiggest     = 8 * 1024 * 1024;

const QString kMine = QStringLiteral("mine");
const QString kWeb  = QStringLiteral("web");
const QString kNone = QStringLiteral("none");
const QString kFocus = QStringLiteral("Focus");

QString key(const QString &name)
{
    static const QRegularExpression gaps(QStringLiteral("[\\s_/]+"));
    QString plain = name.toUpper();
    plain.remove(gaps);
    return plain;
}

QString safePage(const QString &page) { return page.startsWith(QLatin1String("https://")) ? page : QString(); }

qint64 now() { return QDateTime::currentSecsSinceEpoch(); }

QString nameFor(const QString &what)
{
    return QString::fromLatin1(QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha1).toHex().left(24));
}

bool better(const ObjectPictures::Stack &a, const ObjectPictures::Stack &b)
{
    if (a.seconds != b.seconds) return a.seconds > b.seconds;
    return a.mtime > b.mtime;
}

QByteArray asJpeg(QImage image, const QPointF &focus = { 0.5, 0.5 })
{
    if (image.hasAlphaChannel()) image = image.convertToFormat(QImage::Format_RGB32);
    image.setText(kFocus, QString::number(focus.x(), 'f', 4) + ' ' + QString::number(focus.y(), 'f', 4));
    QByteArray bytes;
    QBuffer out(&bytes);
    return out.open(QIODevice::WriteOnly) && image.save(&out, "JPG", 88) ? bytes : QByteArray();
}

bool write(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
}

QString inline64(const QByteArray &bytes)
{
    return QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64());
}

bool isFits(const QString &path)
{
    return path.endsWith(QLatin1String(".fit"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".fits"), Qt::CaseInsensitive);
}

}

ObjectPictures::ObjectPictures(CatalogService *catalog, QObject *parent, QNetworkAccessManager *network)
    : QObject(parent)
    , m_catalog(catalog)
    , m_network(network ? network : new QNetworkAccessManager(this))
    , m_home(WebStore::picturesFolder())
    , m_choice(QSettings().value(QStringLiteral("tonight/pictures"), kMine).toString())
    , m_stop(std::make_shared<QAtomicInt>(0))
{
    if (m_choice != kWeb && m_choice != kNone) m_choice = kMine;
    load();
}

ObjectPictures::~ObjectPictures()
{
    m_stop->storeRelaxed(1);
    for (QFuture<void> &job : m_jobs) job.waitForFinished();
}

void ObjectPictures::setChoice(const QString &choice)
{
    if (choice == m_choice || (choice != kMine && choice != kWeb && choice != kNone)) return;
    m_choice = choice;
    QSettings().setValue(QStringLiteral("tonight/pictures"), choice);
    m_pictures.clear();
    for (const QString &name : std::as_const(m_wanted)) show(name);
    emit choiceChanged();
    emit picturesChanged();
    gather();
}

void ObjectPictures::setFolders(const QStringList &folders)
{
    m_folders = folders;
}

bool ObjectPictures::busy() const
{
    return m_indexing || !m_rendering.isEmpty() || !m_asking.isEmpty();
}

void ObjectPictures::want(const QStringList &names)
{
    for (const QString &name : names) {
        if (name.isEmpty()) continue;
        m_wanted.removeAll(name);
        m_wanted.append(name);
    }
    while (m_wanted.size() > kWanted) m_pictures.remove(m_wanted.takeFirst());
    for (const QString &name : names) show(name);
    emit picturesChanged();
    gather();
}

void ObjectPictures::stop()
{
    m_stop->storeRelaxed(1);
    m_stop = std::make_shared<QAtomicInt>(0);
    const auto replies = m_network->findChildren<QNetworkReply *>();
    for (QNetworkReply *reply : replies) reply->abort();
}

void ObjectPictures::lookAgain()
{
    if (m_indexing) {
        m_again = true;
        return;
    }
    m_indexed = false;
    if (!m_wanted.isEmpty()) gather();
    emit stacksOutdated();
}

void ObjectPictures::readStacks()
{
    if (!m_indexed) index();
}

std::optional<ObjectPictures::Stack> ObjectPictures::bestStack(const QString &name) const
{
    const Stack *best = nullptr;
    for (const QString &one : keysOf(name)) {
        const auto found = m_stacks.constFind(one);
        if (found != m_stacks.cend() && !m_unusable.contains(found->path) && (!best || better(*found, *best))) best = &*found;
    }
    return best ? std::optional<Stack>(*best) : std::nullopt;
}

bool ObjectPictures::sameObject(const QString &name, const QString &other) const
{
    return keysOf(name).contains(key(other));
}

void ObjectPictures::forget()
{
    m_web.clear();
    m_mine.clear();
    m_mineFrom.clear();
    m_pictures.clear();
    m_wanted.clear();
    emit picturesChanged();
}

QStringList ObjectPictures::keysOf(const QString &name) const
{
    QStringList keys { key(name) };
    if (m_catalog)
        for (const QString &other : m_catalog->otherNames(name)) keys << key(other);
    return keys;
}

void ObjectPictures::show(const QString &name)
{
    m_pictures.remove(name);
    if (m_choice == kNone) return;
    if (m_choice == kMine) {
        if (const Small mine = m_mine.value(name); !mine.source.isEmpty()) {
            QVariantMap shown = mine.map();
            shown.insert({ { "mine", true }, { "credit", QString() }, { "page", QString() } });
            m_pictures[name] = shown;
            return;
        }
    }
    const auto web = m_web.constFind(name);
    if (web != m_web.cend() && !web->credit.isEmpty())
        m_pictures[name] = QVariantMap { { "source", web->file.isEmpty() ? web->data : QUrl::fromLocalFile(m_home + '/' + web->file).toString() }, { "mine", false },
                                         { "credit", web->credit }, { "page", web->page } };
}

void ObjectPictures::gather()
{
    if (m_choice == kNone || m_wanted.isEmpty()) return;
    if (m_choice == kMine && !m_indexed) {
        index();
        return;
    }
    QStringList missing;
    for (const QString &name : std::as_const(m_wanted)) {
        if (m_choice == kMine) {
            if (const auto best = bestStack(name)) {
                render(name, *best);
                continue;
            }
            m_mineFrom.remove(name);
            if (m_mine.remove(name)) {
                show(name);
                emit picturesChanged();
            }
        }
        const auto known = m_web.constFind(name);
        const qint64 keep = known != m_web.cend() && known->credit.isEmpty() ? kAskAgain : kFreshFor;
        const qint64 age = known == m_web.cend() ? keep : now() - known->asked;
        if ((age < 0 || age >= keep) && !m_asking.contains(name)) missing << name;
    }
    for (qsizetype at = 0; at < missing.size(); at += kPerRequest) askWeb(missing.mid(at, kPerRequest));
}

std::optional<ObjectPictures::Stack> ObjectPictures::stackAt(const QString &path)
{
    static const QRegularExpression seestar(QStringLiteral("^(?:DSO_)?Stacked_(\\d+)_(.+?)_(\\d+(?:\\.\\d+)?)s_"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression siril(QStringLiteral("^(.+?)_(\\d+)x(\\d+(?:\\.\\d+)?)sec"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression halves(QStringLiteral("starless|star_?mask|_thn\\.|^Video_"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression mosaic(QStringLiteral("^mosaic[ _]+|[ _]+mosaic$"), QRegularExpression::CaseInsensitiveOption);

    const QString name = path.section('/', -1);
    if (name.contains(halves)) return std::nullopt;

    Stack stack;
    stack.path = path;
    if (const auto match = seestar.match(name); match.hasMatch()) {
        stack.object = match.captured(2);
        stack.seconds = match.captured(1).toDouble() * match.captured(3).toDouble();
    } else if (const auto made = siril.match(name); made.hasMatch()) {
        stack.object = made.captured(1);
        stack.seconds = made.captured(2).toDouble() * made.captured(3).toDouble();
    } else if (isFits(name)) {
        const auto header = FitsParser::parseHeader(path);
        const double count = FitsScanner::anyField(header, { "STACKCNT", "NFRAMES" }, "1").toDouble();
        if (count < 2 && !name.startsWith(QLatin1String("Stacked_"), Qt::CaseInsensitive)) return std::nullopt;
        stack.object = FitsScanner::anyField(header, { "OBJECT" }, "");
        stack.seconds = FitsScanner::anyField(header, { "TOTALEXP", "LIVETIME" }, "0").toDouble();
        if (stack.seconds <= 0) stack.seconds = count * FitsScanner::anyField(header, { "EXPTIME", "EXPOSURE" }, "0").toDouble();
    }
    stack.object.replace('_', ' ');
    stack.object = stack.object.simplified().remove(mosaic).trimmed();
    if (stack.object.isEmpty() || stack.object.compare(QLatin1String("Unknown"), Qt::CaseInsensitive) == 0) return std::nullopt;
    return stack;
}

void ObjectPictures::weigh(Stack &stack)
{
    if (stack.mtime != 0) return;
    const QFileInfo info(stack.path);
    stack.mtime = info.lastModified().toSecsSinceEpoch();
    stack.size = info.size();
}

QHash<QString, ObjectPictures::Stack> ObjectPictures::findStacks(const QStringList &folders, const QAtomicInt &stopped, QHash<QString, QStringList> *places)
{
    static const QSet<QString> closed { "process", "masters", "rejected", "darks", "flats", "bias", "biases", "cache" };
    static const QRegularExpression wanted(QStringLiteral("\\.(fits?|jpe?g|png)$"), QRegularExpression::CaseInsensitiveOption);
    QHash<QString, Stack> best;
    QStringList open = folders;
    while (!open.isEmpty() && !stopped.loadRelaxed()) {
        const QString folder = open.takeLast();
        const bool stacks = QFileInfo(folder).fileName().compare(QLatin1String("stacked"), Qt::CaseInsensitive) == 0;
        QDirIterator it(folder, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        while (it.hasNext() && !stopped.loadRelaxed()) {
            const QString path = it.next();
            const QString name = it.fileName();
            const bool named = name.startsWith(QLatin1String("Stacked_"), Qt::CaseInsensitive) || name.startsWith(QLatin1String("DSO_Stacked_"), Qt::CaseInsensitive);
            if (name.startsWith(QLatin1String("Light_"))) continue;
            if (it.fileInfo().isDir()) {
                if (!closed.contains(name.toLower()) && !PathRules::holdsCopies(path)) open << path;
                continue;
            }
            if ((!named && !stacks) || !name.contains(wanted)) continue;
            auto stack = stackAt(path);
            if (!stack) continue;
            if (places) (*places)[name] << path;
            if (QFileInfo::exists(path + QStringLiteral(".mrj"))) continue;
            auto &entry = best[key(stack->object)];
            if (!entry.path.isEmpty() && entry.seconds == stack->seconds) {
                weigh(entry);
                weigh(*stack);
            }
            if (entry.path.isEmpty() || better(*stack, entry)) entry = *stack;
        }
    }
    for (Stack &stack : best)
        if (!stopped.loadRelaxed()) weigh(stack);
    return best;
}

void ObjectPictures::index()
{
    if (m_indexing) return;
    m_indexing = true;
    emit readingChanged();
    m_again = false;
    const auto stop = m_stop;
    auto *watcher = new QFutureWatcher<Index>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, stop] {
        watcher->deleteLater();
        m_indexing = false;
        const auto told = qScopeGuard([this] { emit readingChanged(); });
        if (stop->loadRelaxed()) return;
        const Index found = watcher->result();
        m_stacks = found.best;
        m_places = found.places;
        m_unusable.clear();
        m_indexed = !m_again;
        gather();
        if (m_indexed) emit stacksRead();
        else emit stacksOutdated();
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [folders = m_folders, stop] {
        Index found;
        found.best = findStacks(folders, *stop, &found.places);
        return found;
    });
    m_jobs.removeIf([](const QFuture<void> &one) { return one.isFinished(); });
    m_jobs << QFuture<void>(job);
    watcher->setFuture(job);
}

void ObjectPictures::render(const QString &name, const Stack &stack)
{
    const QString file = m_home + QStringLiteral("/mine-") + nameFor(QStringLiteral("evened|") + stack.path + '|' + QString::number(stack.mtime) + '|' + QString::number(stack.size)) + QStringLiteral(".jpg");
    if (m_mineFrom.value(name) == file || m_rendering.contains(name)) return;
    m_rendering.insert(name);
    emit readingChanged();
    const auto stop = m_stop;
    auto *watcher = new QFutureWatcher<Small>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, stop, name, file, path = stack.path] {
        watcher->deleteLater();
        m_rendering.remove(name);
        const auto told = qScopeGuard([this] { emit readingChanged(); });
        if (const Small small = watcher->result(); !small.source.isEmpty()) {
            m_mine[name] = small;
            m_mineFrom[name] = file;
            show(name);
            emit picturesChanged();
        } else if (!stop->loadRelaxed()) {
            m_unusable.insert(path);
            gather();
        }
    });
    const auto job = QtConcurrent::run(&Workers::pictures(), [stop, file, path = stack.path, place = placeOf(name)] {
        PictureMaker::Look look;
        look.finish = true;
        look.trim = true;
        look.evenly = 1;
        return smallPicture(path, look, file, stop.get(), place);
    });
    m_jobs.removeIf([](const QFuture<void> &one) { return one.isFinished(); });
    m_jobs << QFuture<void>(job);
    watcher->setFuture(job);
}

std::optional<ObjectPictures::Place> ObjectPictures::placeOf(const QString &name) const
{
    if (m_catalog && m_positions.isEmpty())
        for (const CatalogEntry &entry : m_catalog->entries()) {
            const Place place { entry.raHours * 15.0, entry.decDeg, entry.sizeArcmin / 120.0 };
            for (const QString &one : m_catalog->otherNames(entry.name) + QStringList { entry.name })
                if (const QString known = key(one); !m_positions.contains(known)) m_positions.insert(known, place);
        }
    const auto found = m_positions.constFind(key(name));
    return found == m_positions.cend() ? std::nullopt : std::optional<Place>(*found);
}

std::optional<QPointF> ObjectPictures::whereIs(const std::optional<Place> &place, const QString &path)
{
    if (!place || !isFits(path)) return std::nullopt;
    const auto header = FitsParser::parseHeader(path);
    const auto text = [&](const char *field) { return FitsScanner::anyField(header, { QLatin1String(field) }, ""); };
    const int width = FitsPixelReader::whole(text("NAXIS1").toDouble()), height = FitsPixelReader::whole(text("NAXIS2").toDouble());
    if (width < 2 || height < 2) return std::nullopt;
    SkyPlacement::Pointing sky = SkyPlacement::read(header, width, height);
    if (!sky.ok) return std::nullopt;
    if (!sky.rotationKnown) {
        static const QRegularExpression mosaicStack(QStringLiteral("^(?!Light_).*mosaic"), QRegularExpression::CaseInsensitiveOption);
        const QDateTime taken = QDateTime::fromString(text("DATE-OBS").left(19), Qt::ISODate);
        if (text("EQMODE").toDouble() != 1.0 || !text("INSTRUME").contains(QLatin1String("Seestar"), Qt::CaseInsensitive)
                || !taken.isValid() || QFileInfo(path).fileName().contains(mosaicStack))
            return std::nullopt;
        SkyPlacement::toJ2000(sky.ra, sky.dec, taken.date().year() + taken.date().dayOfYear() / 365.25);
        sky.cd[1][1] = SkyPlacement::topRowFirst(header) ? sky.cd[0][0] : -sky.cd[0][0];
    }
    double x, y;
    if (!SkyPlacement::find(sky, place->ra, place->dec, x, y)) return std::nullopt;
    const double scale = std::sqrt(std::abs(sky.cd[0][0] * sky.cd[1][1] - sky.cd[0][1] * sky.cd[1][0]));
    const double outX = std::max({ 0.0, -x, x - width }), outY = std::max({ 0.0, -y, y - height });
    if (std::hypot(outX, outY) * scale > place->radius) return std::nullopt;
    return QPointF((x + 0.5) / width, SkyPlacement::topRowFirst(header) ? (y + 0.5) / height : 1.0 - (y + 0.5) / height);
}

std::optional<ObjectPictures::Small> ObjectPictures::kept(const QString &file)
{
    if (!QFile::exists(file)) return std::nullopt;
    const QStringList parts = QImageReader(file).text(kFocus).split(' ');
    if (parts.size() != 2) return std::nullopt;
    return Small { QUrl::fromLocalFile(file).toString(), { parts[0].toDouble(), parts[1].toDouble() } };
}

ObjectPictures::Small ObjectPictures::smallPicture(const QString &path, const PictureMaker::Look &look, const QString &file, const QAtomicInt *stop, const std::optional<Place> &place)
{
    if (const auto before = kept(file)) return *before;
    if (stop->loadRelaxed()) return {};
    QImage image;
    QRectF shown(0, 0, 1, 1);
    if (isFits(path)) {
        image = PictureMaker::make(path, look, false, stop, &shown);
    } else {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        if (const QSize whole = reader.size(); whole.width() > kWidth) reader.setScaledSize(whole.scaled(kWidth, whole.height(), Qt::KeepAspectRatio));
        image = reader.read();
    }
    if (image.isNull() || stop->loadRelaxed()) return {};
    if (image.width() > kWidth) image = image.scaledToWidth(kWidth, Qt::SmoothTransformation);
    QPointF focus(0.5, 0.5);
    if (const auto at = whereIs(place, path))
        focus = { std::clamp((at->x() - shown.x()) / shown.width(), 0.0, 1.0), std::clamp((at->y() - shown.y()) / shown.height(), 0.0, 1.0) };
    const QByteArray bytes = asJpeg(image, focus);
    if (bytes.isEmpty()) return {};
    return { WebStore::keeps() && write(file, bytes) ? QUrl::fromLocalFile(file).toString() : inline64(bytes), focus };
}

QNetworkReply *ObjectPictures::get(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Meridian/%1 (https://github.com/sodacycle/Meridian)").arg(QCoreApplication::applicationVersion()));
    request.setTransferTimeout(20000);
    return m_network->get(request);
}

QString ObjectPictures::plain(const QString &html)
{
    QTextDocument text;
    text.setHtml(html);
    return text.toPlainText().simplified();
}

QString ObjectPictures::credit(const QVariantMap &about)
{
    const auto value = [&](const char *field) { return plain(about.value(field).toMap().value("value").toString()); };
    QString who = value("Attribution");
    if (who.isEmpty()) who = value("Artist");
    const QString licence = value("LicenseShortName");
    if (who.isEmpty() || licence.isEmpty()) return {};
    return who.contains(licence, Qt::CaseInsensitive) ? who : who + QStringLiteral(", ") + licence;
}

QString ObjectPictures::titleFor(const QStringList &names)
{
    static const QRegularExpression parts(QStringLiteral("^(NGC|IC|M)\\s*(\\d.*)$"), QRegularExpression::CaseInsensitiveOption);
    for (const QString &name : names) {
        const auto match = parts.match(name.trimmed());
        if (!match.hasMatch()) continue;
        const QString list = match.captured(1).toUpper();
        return (list == QLatin1String("M") ? QStringLiteral("Messier") : list) + ' ' + match.captured(2);
    }
    const QString name = names.value(names.size() - 1);
    return name == QLatin1String("Mercury") ? QStringLiteral("Mercury (planet)") : name;
}

void ObjectPictures::askWeb(const QStringList &names)
{
    QUrl url(QStringLiteral("https://en.wikipedia.org/w/api.php"));
    if (!WebStore::mayAsk(url)) return;
    QHash<QString, QString> titles;
    for (const QString &name : names) {
        titles[name] = titleFor((m_catalog ? m_catalog->otherNames(name) : QStringList()) + QStringList { name });
        m_asking.insert(name);
    }

    QUrlQuery query;
    query.setQueryItems({ { "action", "query" }, { "format", "json" }, { "formatversion", "2" }, { "redirects", "1" },
                          { "prop", "pageimages" }, { "piprop", "name" }, { "pilicense", "free" }, { "pilimit", "50" },
                          { "titles", QStringList(titles.values()).join('|') } });
    url.setQuery(query);
    QNetworkReply *reply = get(url);
    connect(reply, &QNetworkReply::finished, this, [this, reply, names, titles] {
        reply->deleteLater();
        WebStore::listen(reply);
        for (const QString &name : names) m_asking.remove(name);
        const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object().value("query").toObject();
        if (reply->error() != QNetworkReply::NoError || answer.isEmpty()) return;

        QHash<QString, QString> becomes, images;
        for (const char *step : { "normalized", "redirects" })
            for (const QJsonValue &one : answer.value(QLatin1String(step)).toArray())
                becomes[one["from"].toString()] = one["to"].toString();
        for (const QJsonValue &page : answer.value("pages").toArray())
            images[page["title"].toString()] = page["pageimage"].toString();

        QHash<QString, QStringList> byFile;
        QStringList without;
        for (const QString &name : names) {
            QString title = titles.value(name);
            for (int hops = 0; hops < 4 && becomes.contains(title); ++hops) title = becomes.value(title);
            QString image = images.value(title);
            image.replace('_', ' ');
            if (image.isEmpty() || image.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) without << name;
            else byFile[QStringLiteral("File:") + image] << name;
        }
        if (!without.isEmpty()) remember(without, {});
        if (!byFile.isEmpty()) askCredits(byFile);
    });
}

void ObjectPictures::askCredits(const QHash<QString, QStringList> &byFile)
{
    QUrl url(QStringLiteral("https://en.wikipedia.org/w/api.php"));
    if (!WebStore::mayAsk(url)) return;
    QStringList names;
    for (const QStringList &some : byFile) names << some;
    for (const QString &name : std::as_const(names)) m_asking.insert(name);

    QUrlQuery query;
    query.setQueryItems({ { "action", "query" }, { "format", "json" }, { "formatversion", "2" }, { "prop", "imageinfo" },
                          { "iiprop", "url|sha1|extmetadata" }, { "iiurlwidth", "500" },
                          { "iiextmetadatafilter", "Artist|Attribution|LicenseShortName" },
                          { "titles", QString::fromLatin1(QUrl::toPercentEncoding(QStringList(byFile.keys()).join('|'))) } });
    url.setQuery(query);
    QNetworkReply *reply = get(url);
    connect(reply, &QNetworkReply::finished, this, [this, reply, names, byFile] {
        reply->deleteLater();
        WebStore::listen(reply);
        for (const QString &name : names) m_asking.remove(name);
        const QJsonArray pages = QJsonDocument::fromJson(reply->readAll()).object().value("query").toObject().value("pages").toArray();
        if (reply->error() != QNetworkReply::NoError) return;
        for (const QJsonValue &page : pages) {
            const QStringList some = byFile.value(page["title"].toString());
            if (some.isEmpty()) continue;
            const QJsonValue info = page["imageinfo"].toArray().at(0);
            const QString who = credit(info["extmetadata"].toObject().toVariantMap());
            const QUrl small(info["thumburl"].toString());
            if (who.isEmpty() || small.scheme() != QLatin1String("https") || !small.host().endsWith(QLatin1String(".wikimedia.org"))) {
                remember(some, {});
                continue;
            }
            const QString source = safePage(info["descriptionurl"].toString());
            const QString version = info["sha1"].toString();
            QStringList newer;
            for (const QString &name : some) {
                Found kept = m_web.value(name);
                QFile file(m_home + '/' + kept.file);
                if (version.isEmpty() || kept.version != version || kept.file.isEmpty() || !file.open(QIODevice::ReadWrite)) {
                    newer << name;
                    continue;
                }
                file.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
                kept.credit = who;
                kept.page = source;
                remember({ name }, kept);
            }
            if (!newer.isEmpty()) download(small.toString(QUrl::FullyEncoded), newer, who, source, version);
        }
    });
}

void ObjectPictures::download(const QString &url, const QStringList &names, const QString &credit, const QString &page, const QString &version)
{
    if (!WebStore::mayAsk(QUrl(url))) return;
    for (const QString &name : names) m_asking.insert(name);
    QNetworkReply *reply = get(QUrl(url, QUrl::StrictMode));
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 done, qint64) { if (done > kBiggest) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, names, credit, page, url, version] {
        reply->deleteLater();
        WebStore::listen(reply);
        for (const QString &name : names) m_asking.remove(name);
        if (reply->error() != QNetworkReply::NoError) return;
        const QByteArray bytes = asJpeg(QImage::fromData(reply->readAll()));
        if (bytes.isEmpty()) return;
        Found found { QStringLiteral("web-") + nameFor(url) + QStringLiteral(".jpg"), {}, credit, page, 0, version };
        if (!WebStore::keeps() || !write(m_home + '/' + found.file, bytes)) {
            found.file.clear();
            found.data = inline64(bytes);
        }
        remember(names, found);
    });
}

void ObjectPictures::remember(const QStringList &names, const Found &found)
{
    for (const QString &name : names) {
        Found &one = m_web[name];
        if (found.credit.isEmpty() && !one.credit.isEmpty()) {
            one.asked = now();
            continue;
        }
        one = found;
        one.asked = now();
        show(name);
    }
    save();
    emit picturesChanged();
}

void ObjectPictures::load()
{
    QFile file(m_home + QStringLiteral("/list.json"));
    if (!WebStore::keeps() || !file.open(QIODevice::ReadOnly)) return;
    const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = all.begin(); it != all.end(); ++it) {
        const QJsonObject kept = it.value().toObject();
        Found one { QFileInfo(kept["file"].toString()).fileName(), {}, kept["credit"].toString(), safePage(kept["page"].toString()),
                    qint64(std::clamp(kept["asked"].toDouble(), 0.0, 1e11)), kept["version"].toString() };
        if (!one.file.isEmpty() && (one.credit.isEmpty() || !QFile::exists(m_home + '/' + one.file))) continue;
        m_web[it.key()] = one;
    }
}

void ObjectPictures::save() const
{
    if (!WebStore::keeps()) return;
    QJsonObject all;
    for (auto it = m_web.cbegin(); it != m_web.cend(); ++it)
        if (it->data.isEmpty()) all[it.key()] = QJsonObject { { "file", it->file }, { "credit", it->credit }, { "page", it->page }, { "asked", double(it->asked) }, { "version", it->version } };
    write(m_home + QStringLiteral("/list.json"), QJsonDocument(all).toJson(QJsonDocument::Compact));
}
