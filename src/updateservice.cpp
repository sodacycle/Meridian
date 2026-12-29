#include "updateservice.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QNetworkReply>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUuid>
#include <filesystem>
#include <system_error>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
constexpr qint64 kLargestList = 8LL * 1024 * 1024;
constexpr qint64 kSpareRoom   = 20LL * 1024 * 1024;
constexpr int    kTrialMs     = 60000;
constexpr int    kOldLockMs   = 24 * 60 * 60 * 1000;

const QString kProject = QStringLiteral("https://github.com/sodacycle/Meridian/releases");
const QString kInstaller = QStringLiteral("Meridian-%1-Windows-Setup.exe");

std::filesystem::path pathOf(const QString &path)
{
    return std::filesystem::path(path.toStdU16String());
}

bool isAppImage(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const QByteArray head = file.read(11);
    return head.startsWith("\x7f" "ELF") && head.mid(8) == QByteArray("AI\x02", 3);
}

QNetworkRequest requestFor(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Meridian/%1 (https://github.com/sodacycle/Meridian)").arg(QCoreApplication::applicationVersion()));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(20000);
    return request;
}
}

UpdateService::Setup UpdateService::ownSetup()
{
    Setup setup;
    setup.current   = QCoreApplication::applicationVersion();
    setup.releases  = QUrl(QStringLiteral("https://api.github.com/repos/sodacycle/Meridian/releases?per_page=30"));
    setup.downloads = kProject + QStringLiteral("/download/");
    setup.page      = kProject;
    setup.busyFolder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/working");

#ifdef Q_OS_WIN
    setup.ending = QStringLiteral("-Windows-Setup.exe");
    const QSettings installed(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{B5B0F0C2-6D0B-4E0C-9B63-6E2F3B0C7A11}_is1"), QSettings::NativeFormat);
    setup.program = installedProgram(installed.value(QStringLiteral("InstallLocation")).toString(), QCoreApplication::applicationFilePath());
    if (setup.program.isEmpty()) return setup;
    setup.fileName = kInstaller;
    setup.installerFolder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/updates");
    return setup;
#endif

    const QString bundle  = qEnvironmentVariable("MERIDIAN_BUNDLE");
    const QString mounted = qEnvironmentVariable("APPDIR");
    const QString program = QFileInfo(qEnvironmentVariable("APPIMAGE")).canonicalFilePath();
    if (bundle.isEmpty() || program.isEmpty() || QFileInfo(bundle).canonicalFilePath() != QFileInfo(mounted).canonicalFilePath()) return setup;
    QFile mark(bundle + QStringLiteral("/usr/share/meridian/release-file"));
    if (!mark.open(QIODevice::ReadOnly) || !isAppImage(program)) return setup;
    setup.fileName = QString::fromUtf8(mark.read(200)).trimmed();
    setup.program  = program;
    return setup;
}

QString UpdateService::installedProgram(const QString &place, const QString &running)
{
    if (place.isEmpty() || running.isEmpty()) return {};
    const QString program = QFileInfo(QDir(QDir::fromNativeSeparators(place)).filePath(QStringLiteral("bin/Meridian.exe"))).canonicalFilePath();
    return !program.isEmpty() && program == QFileInfo(running).canonicalFilePath() ? program : QString();
}

UpdateService::UpdateService(QObject *parent)
    : UpdateService(ownSetup(), parent)
{}

UpdateService::UpdateService(const Setup &setup, QObject *parent)
    : QObject(parent)
    , m_setup(setup)
    , m_written(QFileInfo(setup.program).lastModified())
    , m_size(QFileInfo(setup.program).size())
    , m_mode(QSettings().value(QStringLiteral("updates/mode")).toString())
    , m_hash(QCryptographicHash::Sha256)
{
    if (m_mode != QLatin1String("big") && m_mode != QLatin1String("off")) m_mode = QStringLiteral("all");
    m_patience.setSingleShot(true);
    connect(&m_patience, &QTimer::timeout, this, [this] { triedOut(false); });
    m_quiet.setSingleShot(true);
    connect(&m_quiet, &QTimer::timeout, this, &UpdateService::install);
    m_watch.setInterval(1000);
    connect(&m_watch, &QTimer::timeout, this, [this] { changeHold(m_hold, othersWork()); });
}

UpdateService::~UpdateService()
{
    stop();
}

QVersionNumber UpdateService::versionOf(const QString &tag)
{
    static const QRegularExpression plain(QStringLiteral("^v?([0-9]{1,6}\\.[0-9]{1,6}(?:\\.[0-9]{1,6})?)$"));
    const auto match = plain.match(tag);
    if (!match.hasMatch()) return {};
    const QVersionNumber version = QVersionNumber::fromString(match.captured(1));
    return QVersionNumber(version.majorVersion(), version.minorVersion(), version.microVersion());
}

QVersionNumber UpdateService::saidVersion(const QByteArray &output)
{
    const QList<QByteArray> lines = output.split('\n');
    for (const QByteArray &line : lines)
        if (line.startsWith("Meridian ")) return versionOf(QString::fromUtf8(line.mid(9)).trimmed());
    return {};
}

bool UpdateService::isBig(const QVersionNumber &from, const QVersionNumber &to)
{
    return QVersionNumber(to.majorVersion(), to.minorVersion()) > QVersionNumber(from.majorVersion(), from.minorVersion());
}

bool UpdateService::isWanted(const QString &name, const QString &wanted, const QVersionNumber &version)
{
    if (wanted.isEmpty()) return false;
    const qsizetype at = wanted.indexOf(QLatin1String("%1"));
    if (at < 0) return name == wanted;
    const QString head = wanted.left(at), tail = wanted.mid(at + 2);
    return name.size() > head.size() + tail.size() && name.startsWith(head) && name.endsWith(tail)
        && versionOf(name.mid(head.size(), name.size() - head.size() - tail.size())) == version;
}

UpdateService::Release UpdateService::newest(const QByteArray &list, const Setup &setup)
{
    Release best;
    const QJsonArray releases = QJsonDocument::fromJson(list).array();
    for (const QJsonValue &value : releases) {
        const QJsonObject item = value.toObject();
        if (item.value(QLatin1String("draft")).toBool() || item.value(QLatin1String("prerelease")).toBool()) continue;
        Release found;
        found.tag     = item.value(QLatin1String("tag_name")).toString();
        found.version = versionOf(found.tag);
        if (found.version.isNull() || found.version <= best.version) continue;

        bool hasProgram = false;
        const QJsonArray files = item.value(QLatin1String("assets")).toArray();
        for (const QJsonValue &entry : files) {
            const QJsonObject file = entry.toObject();
            const QString name = file.value(QLatin1String("name")).toString();
            if (!name.endsWith(setup.ending)) continue;
            hasProgram = true;
            if (!isWanted(name, setup.fileName, found.version)) continue;
            const QString address = file.value(QLatin1String("browser_download_url")).toString();
            const QString digest  = file.value(QLatin1String("digest")).toString().toLower();
            static const QRegularExpression sum(QStringLiteral("^sha256:([0-9a-f]{64})$"));
            const auto match = sum.match(digest);
            const qint64 bytes = file.value(QLatin1String("size")).toInteger();
            if (!match.hasMatch() || bytes <= 0 || !address.startsWith(setup.downloads)) continue;
            found.file   = QUrl(address);
            found.sha256 = match.captured(1);
            found.bytes  = bytes;
        }
        if (hasProgram) best = found;
    }
    return best;
}

void UpdateService::setMode(const QString &mode)
{
    if (m_mode == mode || (mode != QLatin1String("all") && mode != QLatin1String("big") && mode != QLatin1String("off"))) return;
    m_mode = mode;
    QSettings().setValue(QStringLiteral("updates/mode"), mode);
    emit modeChanged();
}

bool UpdateService::busy() const
{
    return m_state == QLatin1String("downloading") || m_state == QLatin1String("testing") || m_state == QLatin1String("waiting");
}

void UpdateService::setHold(bool hold)
{
    if (m_hold == hold) return;
    m_working.reset();
    if (hold && !m_setup.busyFolder.isEmpty() && QDir().mkpath(m_setup.busyFolder)) {
        m_working = std::make_unique<QLockFile>(m_setup.busyFolder + QLatin1Char('/') + QUuid::createUuid().toString(QUuid::Id128));
        m_working->setStaleLockTime(kOldLockMs);
        m_working->tryLock(0);
    }
    changeHold(hold, m_othersWork);
    emit holdChanged();
}

bool UpdateService::othersWork() const
{
    if (m_setup.busyFolder.isEmpty()) return false;
    const QFileInfoList files = QDir(m_setup.busyFolder).entryInfoList(QDir::Files);
    for (const QFileInfo &file : files) {
        const QString path = file.absoluteFilePath();
        if (m_working && m_working->fileName() == path) continue;
        QLockFile other(path);
        other.setStaleLockTime(kOldLockMs);
        if (!other.tryLock(0) && other.error() == QLockFile::LockFailedError) return true;
    }
    return false;
}

void UpdateService::changeHold(bool hold, bool othersWork)
{
    const bool before = held();
    m_hold = hold;
    m_othersWork = othersWork;
    if (held() == before) return;
    m_quiet.stop();
    if (!held() && m_state == QLatin1String("waiting")) m_quiet.start(m_setup.quietMs);
    else if (held() && busy() && m_state != QLatin1String("waiting")) pause();
}

void UpdateService::pause()
{
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    endTrial();
    setState(QStringLiteral("waiting"));
}

bool UpdateService::installs() const
{
    return !m_setup.program.isEmpty() && m_release.file.isValid() && QFileInfo(QFileInfo(m_setup.program).absolutePath()).isWritable();
}

void UpdateService::setState(const QString &state, const QString &error)
{
    m_state = state;
    m_error = error;
    if (busy() && !m_watch.isActive()) m_watch.start();
    else if (!busy()) m_watch.stop();
    emit stateChanged();
}

QString UpdateService::offlineText() const
{
    return tr("GitHub could not be reached. Check your internet connection and try again.");
}

void UpdateService::lookAtLaunch()
{
    QSettings settings;
    const QVersionNumber tried = versionOf(settings.value(QStringLiteral("updates/trying")).toString());
    settings.remove(QStringLiteral("updates/trying"));
    if (byInstaller() && tried > versionOf(m_setup.current)) {
        setState(QStringLiteral("failed"), tr("The new version was not installed. You still have Meridian %1.").arg(m_setup.current));
        return;
    }
    if (m_mode != QLatin1String("off")) ask(false);
}

void UpdateService::look()
{
    ask(true);
}

void UpdateService::ask(bool byHand)
{
    if (busy() || m_state == QLatin1String("ready")) return;
    if (m_reply) {
        if (!byHand) return;
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
    if (byHand) setState(QStringLiteral("looking"));
    QNetworkRequest request = requestFor(m_setup.releases);
    request.setRawHeader("Accept", "application/vnd.github+json");
    QNetworkReply *reply = m_network.get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received) { if (received > kLargestList) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, byHand] { answer(reply, byHand); });
}

void UpdateService::answer(QNetworkReply *reply, bool byHand)
{
    reply->deleteLater();
    m_reply = nullptr;
    const QByteArray list = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
    if (!QJsonDocument::fromJson(list).isArray()) {
        if (byHand) setState(QStringLiteral("failed"), offlineText());
        return;
    }

    const QVersionNumber mine = versionOf(m_setup.current);
    const Release found = newest(list, m_setup);
    const bool newer = !mine.isNull() && found.version > mine;
    if (!byHand) {
        const QVersionNumber skipped = versionOf(QSettings().value(QStringLiteral("updates/skipped")).toString());
        if (!newer || m_mode == QLatin1String("off") || found.version <= skipped
                || (m_mode == QLatin1String("big") && !isBig(mine, found.version))) return;
    }
    m_release = newer ? found : Release();
    setState(newer ? QStringLiteral("available") : QStringLiteral("none"));
    if (newer) emit offered();
}

void UpdateService::skip()
{
    if (m_release.version.isNull()) return;
    QSettings().setValue(QStringLiteral("updates/skipped"), m_release.version.toString());
    if (byInstaller()) QFile::remove(target());
    setState({});
}

void UpdateService::install()
{
    const bool waited = m_state == QLatin1String("waiting");
    if ((busy() && !waited) || m_state == QLatin1String("ready") || !installs()) return;
    m_quiet.stop();
    m_othersWork = othersWork();
    if (held()) {
        if (!waited) setState(QStringLiteral("waiting"));
        return;
    }
    if (waited && m_lock) {
        if (m_received == m_release.bytes) check();
        else fetch();
        return;
    }
    const QString target = this->target();
    if (byInstaller()) QDir().mkpath(m_setup.installerFolder);
    m_received = 0;
    emit receivedChanged();

    m_lock = std::make_unique<QLockFile>(target + QStringLiteral(".lock"));
    m_lock->setStaleLockTime(kOldLockMs);
    if (!m_lock->tryLock(0)) {
        const bool taken = m_lock->error() == QLockFile::LockFailedError;
        m_lock.reset();
        fail(taken ? tr("Another Meridian window is already getting this update.")
                   : tr("Meridian could not be replaced. Check that its folder is not write-protected."));
        return;
    }
    if (replacedMeanwhile()) {
        dropDownload();
        setState(QStringLiteral("replaced"));
        return;
    }
    if (byInstaller() && alreadyHere()) {
        m_received = m_release.bytes;
        m_lock.reset();
        setState(QStringLiteral("ready"));
        return;
    }
    QFile::remove(target);
    const qint64 needed = m_release.bytes * (byInstaller() ? 6 : 1) + kSpareRoom;
    const qint64 room = QStorageInfo(QFileInfo(target).absolutePath()).bytesAvailable();
    if (room >= 0 && room < needed) {
        fail(tr("There is not enough free space for the update. It needs %1 MB.").arg(needed / 1000000 + 1));
        return;
    }
    m_file.setFileName(target);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        fail(tr("Meridian could not be replaced. Check that its folder is not write-protected."));
        return;
    }
    m_hash.reset();
    fetch();
}

void UpdateService::fetch()
{
    m_from = m_received;
    QNetworkRequest request = requestFor(m_release.file);
    if (m_from > 0) request.setRawHeader("Range", "bytes=" + QByteArray::number(m_from) + '-');
    QNetworkReply *reply = m_network.get(request);
    m_reply = reply;
    setState(QStringLiteral("downloading"));
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] { take(reply); });
    connect(reply, &QNetworkReply::finished, this, [this, reply] { downloaded(reply); });
}

void UpdateService::take(QNetworkReply *reply)
{
    if (reply != m_reply || !m_file.isOpen()) return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 206) {
        if (m_from == 0 || !reply->rawHeader("Content-Range").startsWith("bytes " + QByteArray::number(m_from) + '-')) return;
    } else if (status != 200) {
        return;
    } else if (m_from > 0) {
        m_from = 0;
        m_received = 0;
        m_hash.reset();
        if (!m_file.seek(0) || !m_file.resize(0)) {
            fail(tr("The update could not be saved. The drive may be full."));
            return;
        }
    }
    const QByteArray part = reply->readAll();
    m_hash.addData(part);
    m_received += part.size();
    emit receivedChanged();
    if (m_received > m_release.bytes) fail(tr("The download was damaged, so nothing was changed. Try again later."));
    else if (m_file.write(part) != part.size()) fail(tr("The update could not be saved. The drive may be full."));
}

void UpdateService::downloaded(QNetworkReply *reply)
{
    if (reply != m_reply) return;
    take(reply);
    if (reply != m_reply) return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool arrived = reply->error() == QNetworkReply::NoError && (status == 200 || status == 206);
    m_reply = nullptr;
    reply->deleteLater();
    if (!arrived) {
        fail(offlineText());
        return;
    }
    check();
}

void UpdateService::check()
{
    if (!m_file.isOpen()) {
        tryOut();
        return;
    }
    if (m_received != m_release.bytes || QString::fromLatin1(m_hash.result().toHex()) != m_release.sha256) {
        fail(tr("The download was damaged, so nothing was changed. Try again later."));
        return;
    }
    bool saved = m_file.flush();
#ifdef Q_OS_UNIX
    saved = saved && ::fsync(m_file.handle()) == 0;
#endif
    m_file.close();
    saved = saved && QFile::setPermissions(m_file.fileName(), QFile::permissions(m_setup.program) | QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (!saved) {
        fail(tr("The update could not be saved. The drive may be full."));
        return;
    }
    if (byInstaller()) {
        m_lock.reset();
        setState(QStringLiteral("ready"));
        return;
    }
    tryOut();
}

QString UpdateService::target() const
{
    if (byInstaller()) return m_setup.installerFolder + QLatin1Char('/') + kInstaller.arg(version());
    return m_setup.program + QStringLiteral(".download");
}

bool UpdateService::alreadyHere() const
{
    QFile file(target());
    if (file.size() != m_release.bytes || !file.open(QIODevice::ReadOnly)) return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&file) && QString::fromLatin1(hash.result().toHex()) == m_release.sha256;
}

void UpdateService::tryOut()
{
    setState(QStringLiteral("testing"));
    m_trial = std::make_unique<QProcess>();
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : { "APPIMAGE", "APPDIR", "ARGV0", "OWD" }) environment.remove(QString::fromLatin1(name));
    m_trial->setProcessEnvironment(environment);
    m_trial->setStandardErrorFile(QProcess::nullDevice());
    connect(m_trial.get(), &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) triedOut(false);
    });
    connect(m_trial.get(), &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        triedOut(status == QProcess::NormalExit && code == 0
                 && saidVersion(m_trial->readAllStandardOutput()) == m_release.version);
    });
    m_patience.start(kTrialMs);
    m_trial->start(m_file.fileName(), { QStringLiteral("--check") });
}

void UpdateService::triedOut(bool starts)
{
    if (m_state != QLatin1String("testing")) return;
    m_patience.stop();
    if (m_trial) {
        m_trial->disconnect(this);
        if (m_trial->state() != QProcess::NotRunning) m_trial->kill();
        m_trial.release()->deleteLater();
    }
    if (starts) putInPlace();
    else fail(tr("The new version does not start on this computer, so nothing was changed."));
}

bool UpdateService::replacedMeanwhile() const
{
    const QFileInfo now(m_setup.program);
    return now.exists() && (now.lastModified() != m_written || now.size() != m_size);
}

void UpdateService::putInPlace()
{
    if (replacedMeanwhile()) {
        dropDownload();
        setState(QStringLiteral("replaced"));
        return;
    }
    if (othersWork()) {
        changeHold(m_hold, true);
        return;
    }
    const QString previous = m_setup.program + QStringLiteral(".previous");
    std::error_code problem;
    bool full = false;
    std::filesystem::remove(pathOf(previous), problem);
    problem.clear();
    std::filesystem::create_hard_link(pathOf(m_setup.program), pathOf(previous), problem);
    if (problem) {
        problem.clear();
        std::filesystem::copy_file(pathOf(m_setup.program), pathOf(previous), problem);
        full = problem == std::errc::no_space_on_device;
    }
    if (!problem) std::filesystem::rename(pathOf(m_file.fileName()), pathOf(m_setup.program), problem);
    if (problem) {
        std::filesystem::remove(pathOf(previous), problem);
        fail(full ? tr("The update could not be saved. The drive may be full.")
                  : tr("Meridian could not be replaced. Check that its folder is not write-protected."));
        return;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("updates/previous"), previous);
    settings.setValue(QStringLiteral("updates/installed"), version());
    m_lock.reset();
    setState(QStringLiteral("ready"));
}

void UpdateService::endTrial()
{
    m_patience.stop();
    if (!m_trial) return;
    m_trial->disconnect(this);
    if (m_trial->state() != QProcess::NotRunning) {
        m_trial->kill();
        m_trial->waitForFinished(1000);
    }
    m_trial.reset();
}

void UpdateService::dropDownload()
{
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    m_quiet.stop();
    endTrial();
    if (m_file.isOpen()) m_file.close();
    if (m_lock) {
        QFile::remove(target());
        m_lock.reset();
    }
}

void UpdateService::fail(const QString &error)
{
    dropDownload();
    setState(QStringLiteral("failed"), error);
}

void UpdateService::stop()
{
    const bool working = busy();
    if (!working && m_state != QLatin1String("looking")) return;
    dropDownload();
    setState(working ? QStringLiteral("available") : QString());
}

void UpdateService::restart()
{
    if (m_state != QLatin1String("ready") || m_hold) return;
    if (byInstaller()) {
        runInstaller();
        return;
    }
    if (m_relauncher) m_relauncher->program = m_setup.program;
    QSettings settings;
    settings.setValue(QStringLiteral("updates/resume"), true);
    settings.sync();
    QCoreApplication::quit();
}

void UpdateService::runInstaller()
{
    if (othersWork()) {
        fail(tr("Another Meridian window is still working. Let it finish, then try again."));
        return;
    }
    if (!alreadyHere()) {
        QFile::remove(target());
        fail(tr("The download was damaged, so nothing was changed. Try again later."));
        return;
    }
    QStringList arguments { QStringLiteral("/SILENT"), QStringLiteral("/SUPPRESSMSGBOXES"), QStringLiteral("/NORESTART"), QStringLiteral("/NOCANCEL"), QStringLiteral("/CURRENTUSER"),
                            QStringLiteral("/reopen=") + QDir::toNativeSeparators(m_setup.program) };
#ifdef Q_OS_WIN
    const QString sign = QStringLiteral("Meridian-") + QUuid::createUuid().toString(QUuid::Id128);
    const HANDLE open = CreateMutexW(nullptr, FALSE, reinterpret_cast<LPCWSTR>(sign.utf16()));
    if (!open) {
        fail(tr("This computer did not let the new version be installed. Get it from the download page instead."));
        return;
    }
    arguments << QStringLiteral("/waitfor=") + sign;
#endif
    QSettings settings;
    settings.setValue(QStringLiteral("updates/trying"), version());
    settings.setValue(QStringLiteral("updates/resume"), true);
    settings.sync();
    if (QProcess::startDetached(target(), arguments, m_setup.installerFolder)) {
        QCoreApplication::quit();
        return;
    }
#ifdef Q_OS_WIN
    CloseHandle(open);
#endif
    settings.remove(QStringLiteral("updates/trying"));
    settings.remove(QStringLiteral("updates/resume"));
    fail(tr("This computer did not let the new version be installed. Get it from the download page instead."));
}

UpdateService::Relauncher::~Relauncher()
{
    if (program.isEmpty()) return;
    QProcess next;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : { "APPIMAGE", "APPDIR", "ARGV0", "OWD" }) environment.remove(QString::fromLatin1(name));
    next.setProcessEnvironment(environment);
    next.setProgram(program);
    next.startDetached();
}

bool UpdateService::takeResume()
{
    QSettings settings;
    const bool wanted = settings.value(QStringLiteral("updates/resume")).toBool();
    settings.remove(QStringLiteral("updates/resume"));
    return wanted;
}

void UpdateService::settle()
{
    if (byInstaller()) {
        const QFileInfoList files = QDir(m_setup.installerFolder).entryInfoList({ kInstaller.arg(QLatin1Char('*')) }, QDir::Files);
        for (const QFileInfo &file : files) {
            const QVersionNumber held = versionOf(file.fileName().section(QLatin1Char('-'), 1, 1));
            if (!held.isNull() && held <= versionOf(m_setup.current)) QFile::remove(file.absoluteFilePath());
        }
        return;
    }
    if (const QString left = m_setup.program + QStringLiteral(".download"); !m_setup.program.isEmpty() && !m_lock && QFileInfo(left).isFile()) {
        QLockFile lock(left + QStringLiteral(".lock"));
        lock.setStaleLockTime(kOldLockMs);
        if (lock.tryLock(0)) QFile::remove(left);
    }
    QSettings settings;
    const QString previous = settings.value(QStringLiteral("updates/previous")).toString();
    if (previous.isEmpty() || m_setup.program.isEmpty() || previous != m_setup.program + QStringLiteral(".previous")) return;
    if (m_state == QLatin1String("ready") || versionOf(settings.value(QStringLiteral("updates/installed")).toString()) != versionOf(m_setup.current)) return;
    QFile::remove(previous);
    settings.remove(QStringLiteral("updates/previous"));
    settings.remove(QStringLiteral("updates/installed"));
}

void UpdateService::openPage() const
{
    QDesktopServices::openUrl(QUrl(m_release.tag.isEmpty() ? m_setup.page : m_setup.page + QStringLiteral("/tag/") + m_release.tag));
}
