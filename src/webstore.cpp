#include "webstore.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

std::atomic<bool> WebStore::s_keeps = false;

namespace {
constexpr qint64 kMost = 300LL * 1024 * 1024;
constexpr qint64 kOldest = 400LL * 24 * 3600;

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

void WebStore::keep(const QString &key, const QByteArray &data)
{
    if (!keeps() || data.isEmpty()) return;
    QDir().mkpath(folder());
    QSaveFile file(fileFor(key));
    if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size()) file.commit();
}
