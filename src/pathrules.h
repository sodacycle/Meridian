#pragma once
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QString>
#include <QThread>
#include <filesystem>

namespace PathRules {

#ifdef Q_OS_WIN
inline constexpr Qt::CaseSensitivity kCase = Qt::CaseInsensitive;
#else
inline constexpr Qt::CaseSensitivity kCase = Qt::CaseSensitive;
#endif

inline QString asPrefix(const QString &folder)
{
    return folder.endsWith(QLatin1Char('/')) ? folder : folder + QLatin1Char('/');
}

inline QString withoutEndSlash(const QString &folder)
{
    return folder.size() > 1 && folder.endsWith(QLatin1Char('/')) ? folder.chopped(1) : folder;
}

inline QString waitingCopiesFor(const QString &photosFolder)
{
    return QDir::cleanPath(photosFolder) + QStringLiteral(" Duplicates (not decided)");
}

inline QString keptCopiesFor(const QString &photosFolder)
{
    return QDir::cleanPath(photosFolder) + QStringLiteral(" Duplicates");
}

inline bool holdsCopies(const QString &folder)
{
    static const QRegularExpression ending(QStringLiteral(" Duplicates(?: \\(not decided\\))?$"));
    const auto match = ending.match(folder);
    return match.hasMatch() && QFileInfo(folder.left(match.capturedStart())).isDir();
}

inline bool isWithin(const QString &path, const QString &folder, Qt::CaseSensitivity cs = kCase)
{
    if (path.isEmpty() || folder.isEmpty()) return false;
    return path.compare(folder, cs) == 0 || path.startsWith(asPrefix(folder), cs);
}

inline QString extendedWindowsPath(const QString &path)
{
    QString native = path;
    native.replace(QLatin1Char('/'), QLatin1Char('\\'));
    if (native.startsWith(QLatin1String("\\\\?\\"))) return native;
    if (native.startsWith(QLatin1String("\\\\"))) return QStringLiteral("\\\\?\\UNC\\") + native.mid(2);
    if (native.size() > 2 && native.at(1) == QLatin1Char(':')) return QStringLiteral("\\\\?\\") + native;
    return native;
}

inline std::filesystem::path nativePath(const QString &path)
{
#ifdef Q_OS_WIN
    return std::filesystem::path(
        extendedWindowsPath(QDir::cleanPath(QFileInfo(path).absoluteFilePath())).toStdWString());
#else
    return QFileInfo(path).filesystemFilePath();
#endif
}

inline QString folderName(const QString &wanted)
{
    static const QRegularExpression unusable(QStringLiteral("[/\\\\:*?\"<>|\\x00-\\x1f]"));
    static const QRegularExpression reserved(
        QStringLiteral("^(con|prn|aux|nul|conin\\$|conout\\$|com[1-9\\x{b9}\\x{b2}\\x{b3}]|lpt[1-9\\x{b9}\\x{b2}\\x{b3}])\\s*(\\..*)?$"),
        QRegularExpression::CaseInsensitiveOption);
    QString name = wanted.simplified();
    name.replace(unusable, QStringLiteral("-"));
    const auto loose = [](QChar c) { return c == QLatin1Char('.') || c.isSpace(); };
    while (!name.isEmpty() && loose(name.front())) name.remove(0, 1);
    while (!name.isEmpty() && loose(name.back())) name.chop(1);
    if (reserved.match(name).hasMatch()) name.prepend(QLatin1Char('_'));
    return name;
}

template <typename Action>
bool patiently(Action action)
{
    if (action()) return true;
#ifdef Q_OS_WIN
    for (int attempt = 0; attempt < 4; ++attempt) {
        QThread::msleep(50);
        if (action()) return true;
    }
#endif
    return false;
}

inline bool inside(const QString &path, const QString &folder)
{
    if (path.isEmpty() || folder.isEmpty()) return false;
    const auto real = [](const QString &p) {
        const QString canonical = QFileInfo(p).canonicalFilePath();
        return canonical.isEmpty() ? QDir::cleanPath(QFileInfo(p).absoluteFilePath()) : canonical;
    };
    return isWithin(real(path), real(folder));
}

inline QDir resultHome(const QString &photo, const QString &telescope, const QString &object)
{
    QDir home = QFileInfo(photo).absoluteDir();
    if (!inside(home.absolutePath(), telescope)) return home;
    const QString name = folderName(object);
    return QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                + QStringLiteral("/Meridian/") + (name.isEmpty() ? QStringLiteral("stack") : name));
}

}
