#include "webstore.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QNetworkReply>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

std::atomic<bool> WebStore::s_keeps = false;

namespace {
constexpr qint64 kMost = 300LL * 1024 * 1024;
constexpr qint64 kOldest = 400LL * 24 * 3600;
constexpr qint64 kPause = 600;
constexpr qint64 kLongestPause = 24LL * 3600;

QHash<QString, QDateTime> &pauses()
{
    static QHash<QString, QDateTime> all;
    return all;
}

QByteArray sumOf(const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex(); }

bool write(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

QFileInfoList filesIn(const QString &folder)
{
    return QDir(folder).entryInfoList(QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDir::Time | QDir::Reversed);
}
}

WebStore::WebStore(QObject *parent)
    : QObject(parent)
    , m_enabled(QSettings().value(QStringLiteral("web/keep"), true).toBool())
{
    s_keeps = m_enabled;
    if (m_enabled) trim();
    else clear();
    measure();
}

WebStore::~WebStore()
{
    s_keeps = false;
}

QString WebStore::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/web");
}

QString WebStore::picturesFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/objects");
}

QString WebStore::fileFor(const QString &key)
{
    return folder() + '/' + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString WebStore::markFor(const QString &key) { return fileFor(key) + QStringLiteral(".mark"); }

void WebStore::setEnabled(bool on)
{
    if (m_enabled == on) return;
    m_enabled = on;
    s_keeps = on;
    QSettings().setValue(QStringLiteral("web/keep"), on);
    emit enabledChanged();
    if (!on) clear();
}

void WebStore::measure()
{
    double total = 0;
    for (const QString &where : { folder(), picturesFolder() })
        for (const QFileInfo &file : filesIn(where)) total += double(file.size());
    if (total == m_bytes) return;
    m_bytes = total;
    emit bytesChanged();
}

void WebStore::clear()
{
    for (const QString &where : { folder(), picturesFolder() })
        for (const QFileInfo &file : filesIn(where)) QFile::remove(file.absoluteFilePath());
    emit cleared();
    measure();
}

void WebStore::trim()
{
    qint64 total = 0;
    QFileInfoList all = filesIn(folder()) + filesIn(picturesFolder());
    std::sort(all.begin(), all.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });
    const QDateTime oldest = QDateTime::currentDateTimeUtc().addSecs(-kOldest);
    for (const QFileInfo &file : std::as_const(all)) {
        total += file.size();
        if (file.fileName() != QLatin1String("list.json") && (total > kMost || file.lastModified() < oldest)) QFile::remove(file.absoluteFilePath());
    }
}

std::optional<QByteArray> WebStore::find(const QString &key, qint64 seconds)
{
    if (!keeps()) return std::nullopt;
    const QFileInfo file(fileFor(key));
    if (!file.exists()) return std::nullopt;
    const qint64 age = file.lastModified().secsTo(QDateTime::currentDateTime());
    if (age < 0 || age > seconds) return std::nullopt;
    return findAny(key);
}

std::optional<QByteArray> WebStore::findAny(const QString &key)
{
    if (!keeps()) return std::nullopt;
    QFile file(fileFor(key));
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    return file.readAll();
}

void WebStore::keep(const QString &key, const QByteArray &data, const QNetworkReply *reply)
{
    if (!keeps() || data.isEmpty()) return;
    QDir().mkpath(folder());
    if (!write(fileFor(key), data)) return;
    const QByteArray tag = reply ? reply->rawHeader("ETag") : QByteArray(), changed = reply ? reply->rawHeader("Last-Modified") : QByteArray();
    if (tag.isEmpty() && changed.isEmpty()) QFile::remove(markFor(key));
    else write(markFor(key), sumOf(data) + '\n' + tag + '\n' + changed);
}

void WebStore::touch(const QString &key)
{
    if (!keeps()) return;
    for (const QString &path : { fileFor(key), markFor(key) }) {
        QFile file(path);
        if (file.exists() && file.open(QIODevice::ReadWrite)) file.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
    }
}

void WebStore::askForNewer(QNetworkRequest &request, const QString &key)
{
    const auto data = findAny(key);
    QFile mark(markFor(key));
    if (!data || !mark.open(QIODevice::ReadOnly)) return;
    const QList<QByteArray> parts = mark.readAll().split('\n');
    if (parts.size() != 3 || parts.at(0) != sumOf(*data)) return;
    if (!parts.at(1).isEmpty()) request.setRawHeader("If-None-Match", parts.at(1));
    if (!parts.at(2).isEmpty()) request.setRawHeader("If-Modified-Since", parts.at(2));
}

bool WebStore::unchanged(const QNetworkReply *reply)
{
    return reply->error() == QNetworkReply::NoError && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 304;
}

bool WebStore::mayAsk(const QUrl &url)
{
    const auto until = pauses().constFind(url.host());
    if (until == pauses().cend()) return true;
    const qint64 left = QDateTime::currentDateTimeUtc().secsTo(*until);
    return left <= 0 || left > kLongestPause;
}

void WebStore::listen(const QNetworkReply *reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 429 && status != 503) return;
    const QByteArray after = reply->rawHeader("Retry-After").trimmed();
    bool number = false;
    qint64 seconds = after.toLongLong(&number);
    if (!number) {
        const QDateTime until = QDateTime::fromString(QString::fromLatin1(after), Qt::RFC2822Date);
        seconds = until.isValid() ? QDateTime::currentDateTimeUtc().secsTo(until) : kPause;
    }
    pauses()[reply->url().host()] = QDateTime::currentDateTimeUtc().addSecs(std::clamp<qint64>(seconds, 60, kLongestPause));
}
