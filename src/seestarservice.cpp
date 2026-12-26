#include "seestarservice.h"
#include "workers.h"
#include "pathrules.h"
#include "photointake.h"
#include <filesystem>
#include <system_error>
#include <QStorageInfo>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtConcurrentRun>

SeestarService::SeestarService(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder)
{
    connect(&m_timer, &QTimer::timeout, this, &SeestarService::poll);
    connect(&m_watcher, &QFutureWatcher<State>::finished, this, [this] { apply(m_watcher.result()); });
    m_timer.start(2000);

    poll();
}

bool SeestarService::isTelescope(const QString &volumeName, const QString &device)
{
    if (volumeName.trimmed().compare(QLatin1String("Seestar"), Qt::CaseInsensitive) == 0)
        return true;
    QString share = device;
    share.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!share.startsWith(QLatin1String("//"))) return false;
    const QString host = share.section(QLatin1Char('/'), 2, 2);
    return host.compare(QLatin1String("seestar"), Qt::CaseInsensitive) == 0
        || host.startsWith(QLatin1String("seestar."), Qt::CaseInsensitive)
        || share.section(QLatin1Char('/'), 3, 3).compare(QLatin1String("EMMC Images"), Qt::CaseInsensitive) == 0;
}

QString SeestarService::networkFolderIn(const QStringList &places)
{
    static const QRegularExpression server(QStringLiteral("^smb-share:.*server=seestar(\\.[^,]*)?(,|$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression host(QStringLiteral("^seestar(\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
    for (const QString &place : places) {
        const QDir dir(place);
        for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (server.match(name).hasMatch())
                return dir.filePath(name);
            if (!name.startsWith(QLatin1String("kio-fuse"))) continue;
            const QDir shares(dir.filePath(name + QStringLiteral("/smb")));
            for (const QString &machine : shares.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (!host.match(machine.section(QLatin1Char('@'), -1)).hasMatch()) continue;
                const QDir folders(shares.filePath(machine));
                for (const QString &folder : folders.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                    if (QFileInfo(folders.filePath(folder + QStringLiteral("/MyWorks"))).isDir())
                        return folders.filePath(folder);
            }
        }
    }
    return {};
}

SeestarService::State SeestarService::lookForTelescope(const QString &folder)
{
    State state;
    const auto found = [&state](const QString &path) {
        state.connected  = true;
        state.mountPath  = path;
        state.freeBytes  = qMax<qint64>(0, QStorageInfo(path).bytesAvailable());
        state.hasMyWorks = QFileInfo(path + QStringLiteral("/MyWorks")).isDir();
    };
    if (!folder.isEmpty()) {
        if (QFileInfo(folder).isDir()) found(folder);
        return state;
    }
    for (const QStorageInfo &vol : QStorageInfo::mountedVolumes()) {
        if (isTelescope(vol.name(), QString::fromUtf8(vol.device()))) {
            state.connected  = true;
            state.mountPath  = PathRules::withoutEndSlash(vol.rootPath());
            state.freeBytes  = qMax<qint64>(0, vol.bytesAvailable());
            state.hasMyWorks = QFileInfo(state.mountPath + QStringLiteral("/MyWorks")).isDir();
            break;
        }
    }
#ifdef Q_OS_LINUX
    if (!state.connected) {
        const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        const QString place = runtime.isEmpty() ? QString() : networkFolderIn({ runtime + QStringLiteral("/gvfs"), runtime });
        if (!place.isEmpty()) found(place);
    }
#endif
    return state;
}

void SeestarService::poll()
{
    if (!m_watcher.isRunning())
        m_watcher.setFuture(QtConcurrent::run(&Workers::jobs(), &SeestarService::lookForTelescope, m_folder));
}

void SeestarService::apply(const State &state)
{
    const bool otherRoom = state.freeBytes != m_state.freeBytes;
    const bool otherTelescope = state.connected != m_state.connected || state.mountPath != m_state.mountPath
                             || state.hasMyWorks != m_state.hasMyWorks;
    m_state = state;
    if (otherRoom) emit freeBytesChanged();
    if (otherTelescope) emit connectedChanged();
}

bool SeestarService::folderAway(const QString &folder)
{
    return !folder.isEmpty() && !QFileInfo(folder).isDir();
}

bool SeestarService::copyReplacing(const QString &source, const QString &target)
{
    return PhotoIntake::copyWhole(source, target);
}
