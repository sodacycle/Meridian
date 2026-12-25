#include "sirilservice.h"
#include "pathrules.h"
#include "stackingservice.h"
#include "workers.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QtConcurrentRun>
#include <algorithm>
#include <functional>
#include <filesystem>
#include <system_error>
#include <utility>
#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#endif

namespace {

bool bring(const QString &from, const QString &to)
{
#ifndef Q_OS_WIN
    if (QFile::link(from, to)) return true;
#endif
    std::error_code failure;
    std::filesystem::create_hard_link(PathRules::nativePath(from), PathRules::nativePath(to), failure);
    return !failure || QFile::copy(from, to);
}

bool sameDrive(const QString &file, const QString &folder)
{
    return QStorageInfo(QFileInfo(file).absolutePath()).device() == QStorageInfo(folder).device();
}

bool copyFile(const QString &from, const QString &to, bool near, const QAtomicInt &stop)
{
    constexpr qint64 kPart = 1024 * 1024;
    if (near && QFileInfo(from).size() <= 32 * kPart) return QFile::copy(from, to);
    QFile source(from), target(to);
    if (!source.open(QIODevice::ReadOnly) || !target.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
    qint64 left = source.size();
    while (left > 0) {
        if (stop.loadAcquire()) return false;
        const QByteArray part = source.read(std::min(left, kPart));
        if (part.isEmpty() || target.write(part) != part.size() || !target.flush()) return false;
        left -= part.size();
    }
    return target.error() == QFileDevice::NoError;
}

QList<qint64> familyOf(qint64 program)
{
    QList<qint64> family;
#ifdef Q_OS_LINUX
    if (program <= 0) return family;
    QMultiHash<qint64, qint64> children;
    const QStringList numbers = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &number : numbers) {
        bool ok = false;
        const qint64 id = number.toLongLong(&ok);
        QFile file(QStringLiteral("/proc/%1/stat").arg(number));
        if (!ok || !file.open(QIODevice::ReadOnly)) continue;
        const QByteArray line = file.readAll();
        const QList<QByteArray> fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
        if (fields.size() > 1) children.insert(fields.at(1).toLongLong(), id);
    }
    family << program;
    for (qsizetype i = 0; i < family.size(); ++i) family += children.values(family.at(i));
    family.removeFirst();
#else
    Q_UNUSED(program)
#endif
    return family;
}

void tell(qint64 program, const QList<qint64> &family, bool firmly)
{
#ifdef Q_OS_UNIX
    const int message = firmly ? SIGKILL : SIGTERM;
    if (program > 0) ::kill(-pid_t(program), message);
    for (const qint64 id : family) ::kill(pid_t(id), message);
#else
    Q_UNUSED(program)
    Q_UNUSED(family)
    Q_UNUSED(firmly)
#endif
}

bool bringAll(const QStringList &files, const QString &folder, bool ownCopies, const QAtomicInt &stop)
{
    if (!QDir().mkpath(folder)) return false;
    const bool near = ownCopies && !files.isEmpty() && sameDrive(files.first(), folder);
    int number = 0;
    for (const QString &file : files) {
        if (stop.loadAcquire()) return false;
        const QString name = QStringLiteral("%1.%2").arg(++number, 5, 10, QLatin1Char('0')).arg(QFileInfo(file).suffix().toLower());
        const QString from = QFileInfo(file).absoluteFilePath(), to = QDir(folder).filePath(name);
        if (!(ownCopies ? copyFile(from, to, near, stop) : bring(from, to))) return false;
    }
    return true;
}

QString startable(const QString &chosen)
{
    if (chosen.isEmpty()) return {};
#ifdef Q_OS_MACOS
    if (QFileInfo(chosen).isDir())
        for (const QString &name : { QStringLiteral("Siril"), QStringLiteral("siril") })
            if (const QString inner = chosen + QStringLiteral("/Contents/MacOS/") + name; QFileInfo(inner).isExecutable()) return inner;
#endif
    return QFileInfo(chosen).isFile() && QFileInfo(chosen).isExecutable() ? chosen : QString();
}

QString besides(const QString &program, const QStringList &names)
{
    const QFileInfo info(program);
    const QString ending = info.suffix().compare(QLatin1String("exe"), Qt::CaseInsensitive) == 0 ? QStringLiteral(".exe") : QString();
    for (const QString &name : names) {
        const QFileInfo other(info.dir().filePath(name + ending));
        if (other.isFile() && other.isExecutable()) return other.filePath();
    }
    return {};
}

bool isAppImage(const QString &program) { return program.endsWith(QLatin1String(".appimage"), Qt::CaseInsensitive); }
bool isTextOnly(const QString &program) { return QFileInfo(program).fileName().startsWith(QLatin1String("siril-cli"), Qt::CaseInsensitive); }

QStringList usualPlaces()
{
#if defined(Q_OS_WIN)
    return { qEnvironmentVariable("ProgramFiles") + QStringLiteral("/Siril/bin"), qEnvironmentVariable("ProgramFiles") + QStringLiteral("/SiriL/bin") };
#elif defined(Q_OS_MACOS)
    return { QStringLiteral("/Applications/Siril.app/Contents/MacOS"), QDir::homePath() + QStringLiteral("/Applications/Siril.app/Contents/MacOS") };
#else
    return {};
#endif
}

QString lookFor(const QString &name)
{
    const QString found = QStandardPaths::findExecutable(name);
    return found.isEmpty() && !usualPlaces().isEmpty() ? QStandardPaths::findExecutable(name, usualPlaces()) : found;
}

SirilService::Command flatpak(const QStringList &extra)
{
#if defined(Q_OS_LINUX)
    const QString program = QStandardPaths::findExecutable(QStringLiteral("flatpak"));
    if (!program.isEmpty())
        for (const QString &id : { QStringLiteral("org.siril.Siril"), QStringLiteral("org.free_astro.siril") })
            for (const QString &place : { QStringLiteral("/var/lib/flatpak/app/"), QDir::homePath() + QStringLiteral("/.local/share/flatpak/app/") })
                if (QFileInfo(place + id).isDir())
                    return { program, QStringList { QStringLiteral("run"), QStringLiteral("--filesystem=host") } + extra + QStringList { id } };
#else
    Q_UNUSED(extra)
#endif
    return {};
}

QProcessEnvironment ownEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (environment.contains("APPIMAGE")) {
        for (const QString &name : { QStringLiteral("LD_LIBRARY_PATH"), QStringLiteral("QT_PLUGIN_PATH"), QStringLiteral("APPIMAGE"), QStringLiteral("APPDIR"), QStringLiteral("ARGV0") })
            environment.remove(name);
    }
    return environment;
}

}

SirilService::SirilService(QObject *parent) : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_UNIX
    m_process.setChildProcessModifier([] { ::setpgid(0, 0); });
#endif
    m_patience.setSingleShot(true);
    m_patience.setInterval(300);
    connect(&m_patience, &QTimer::timeout, this, [this] {
        if (m_process.state() == QProcess::NotRunning) return;
        tell(m_process.processId(), std::exchange(m_family, {}) + familyOf(m_process.processId()), true);
        m_process.kill();
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &SirilService::readOutput);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(tr("Siril could not be started."));
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_patience.stop();
        if (!m_running || m_ending) return;
        readOutput();
        if (m_cancelled) {
            tell(std::exchange(m_group, 0), std::exchange(m_family, {}), true);
            end(tr("Stopped."));
            return;
        }
        QString made;
        for (const QString &name : { QStringLiteral("result.fit"), QStringLiteral("result.fits"), QStringLiteral("result.fts") })
            if (QFileInfo::exists(m_work->filePath(name))) { made = m_work->filePath(name); break; }
        const bool clean = status == QProcess::NormalExit && code == 0;
        if (made.isEmpty() || !(clean || m_scriptDone)) {
            if (m_noStarMaps)
                end(tr("Siril could not reach its star maps. Connect to the internet and try again, or install its star catalogue from within Siril."));
            else if (!m_scriptFailed && (status == QProcess::CrashExit || code >= 126))
                end(tr("Siril closed unexpectedly. Open Siril once by itself while you are online, so it can finish setting itself up, then try again."));
            else end(m_said.isEmpty() ? tr("Siril stopped before the picture was finished.")
                                 : tr("Siril stopped before the picture was finished. It said: %1").arg(m_said));
            return;
        }
        const QFileInfo wanted(m_wanted);
        QDir().mkpath(wanted.absolutePath());
        QString target = m_wanted;
        for (int copy = 2; QFileInfo::exists(target); ++copy)
            target = wanted.dir().filePath(QStringLiteral("%1_%2.fit").arg(wanted.completeBaseName()).arg(copy));
        if (!QFile::rename(made, target)) {
            QFile::remove(target);
            end(tr("The picture could not be saved. Check that the drive is connected and has enough free space."));
            return;
        }
        end({}, target);
    });
    connect(&m_process, &QProcess::started, this, [this] { m_group = m_process.processId(); });
    connect(&m_ready, &QFutureWatcher<QString>::finished, this, &SirilService::run);
    connect(&m_copied, &QFutureWatcher<QString>::finished, this, [this] {
        if (m_stopOpening.loadAcquire()) {
            clean(nullptr, m_openFolder, [this] { endOpening(tr("Stopped.")); });
            return;
        }
        const bool many = QFileInfo::exists(QDir(m_openFolder).filePath("photo_.seq"));
        endOpening(m_copied.result(), QDir(m_openFolder).filePath(many ? "photo_.seq" : "photo_00001.fit"));
    });
    look();
}

SirilService::~SirilService()
{
    m_ready.disconnect(this);
    m_copied.disconnect(this);
    m_stop.storeRelease(1);
    m_stopOpening.storeRelease(1);
    m_ready.waitForFinished();
    m_copied.waitForFinished();
    m_process.disconnect(this);
    m_patience.stop();
    if (m_process.state() != QProcess::NotRunning) {
        const QList<qint64> family = familyOf(m_process.processId());
        tell(m_process.processId(), family, true);
        m_process.kill();
        m_process.waitForFinished(3000);
    }
    for (QFutureWatcherBase *watcher : findChildren<QFutureWatcherBase *>()) {
        watcher->disconnect(this);
        watcher->waitForFinished();
    }
    m_work.reset();
    if (m_opening) QDir(m_openFolder).removeRecursively();
    leaveNoFolders();
}

SirilService::Command SirilService::findProgram(const QString &chosen)
{
    if (const QString program = startable(chosen); !program.isEmpty()) {
        if (isAppImage(program)) return { program, { QStringLiteral("siril-cli") } };
        const QString textOnly = isTextOnly(program) ? program : besides(program, { QStringLiteral("siril-cli") });
        return { textOnly.isEmpty() ? program : textOnly, {} };
    }
    for (const QString &name : { QStringLiteral("siril-cli"), QStringLiteral("siril") })
        if (const QString found = lookFor(name); !found.isEmpty()) return { found, {} };
    return flatpak({ QStringLiteral("--command=siril-cli") });
}

SirilService::Command SirilService::findWindow(const QString &chosen)
{
    if (const QString program = startable(chosen); !program.isEmpty()) {
        if (!isTextOnly(program)) return { program, {} };
        if (const QString window = besides(program, { QStringLiteral("siril"), QStringLiteral("Siril") }); !window.isEmpty()) return { window, {} };
    }
    if (const QString found = lookFor(QStringLiteral("siril")); !found.isEmpty()) return { found, {} };
    return flatpak({});
}

void SirilService::look()
{
    const Command found = findProgram(QSettings().value("siril/program").toString());
    if (found.program == m_command.program && found.before == m_command.before) return;
    m_command = found;
    emit programChanged();
}

bool SirilService::setProgram(const QString &path)
{
    if (startable(path).isEmpty()) return false;
    QSettings().setValue("siril/program", path);
    look();
    return true;
}

void SirilService::chooseProgram()
{
    const QString path = QFileDialog::getOpenFileName(nullptr, tr("Where is Siril?"));
    if (path.isEmpty()) return;
    m_openError.clear();
    if (!setProgram(path)) {
        m_lastError = m_openError = tr("That file is not a program.");
        emit resultChanged();
    }
    emit openingChanged();
}

QString SirilService::script(bool colour, bool darks, bool flats, bool bias, bool mosaic, bool overlaps, const QStringList &ready)
{
    QStringList lines { mosaic ? "requires 1.4.0" : "requires 1.2.0", "setext fit" };
    const auto master = [&lines](const QString &folder, const QString &name, const QStringList &work) {
        lines << "cd " + folder << "convert " + name + " -out=../process" << "cd ../process" << work << "cd ..";
    };
    if (bias && !ready.contains("bias"))
        master("biases", "bias", { "stack bias rej 3 3 -nonorm -out=../masters/bias_stacked" });
    if (flats && ready.contains("flat")) {
        if (bias) lines << "cd masters" << "calibrate_single flat_stacked -bias=bias_stacked" << "cd ..";
    } else if (flats)
        master("flats", "flat", bias ? QStringList { "calibrate flat -bias=../masters/bias_stacked",
                                                     "stack pp_flat rej 3 3 -norm=mul -out=../masters/flat_stacked" }
                                     : QStringList { "stack flat rej 3 3 -norm=mul -out=../masters/flat_stacked" });
    if (darks && !ready.contains("dark"))
        master("darks", "dark", { "stack dark rej 3 3 -nonorm -out=../masters/dark_stacked" });

    const bool calibrate = darks || flats || bias;
    lines << "cd lights"
          << QString("convert light%1 -out=../process").arg(colour && !calibrate ? " -debayer" : "")
          << "cd ../process";
    if (calibrate) {
        QString line = "calibrate light";
        if (darks) line += " -dark=../masters/dark_stacked -cc=dark";
        else if (bias) line += " -bias=../masters/bias_stacked";
        if (flats) line += bias && ready.contains("flat") ? " -flat=../masters/pp_flat_stacked" : " -flat=../masters/flat_stacked";
        if (colour) line += QString(" -cfa%1 -debayer").arg(flats ? " -equalize_cfa" : "");
        lines << line;
    }
    const QString lights = calibrate ? "pp_light" : "light";
    if (mosaic)
        lines << "seqplatesolve " + lights
              << "seqapplyreg " + lights + " -framing=max"
              << QString("stack r_%1 rej 3 3 -norm=addscale%2 -output_norm%3 -maximize -feather=100 -out=../result")
                     .arg(lights, overlaps ? " -overlap_norm" : "", colour ? " -rgb_equal" : "")
              << "cd .." << "close";
    else
        lines << "register " + lights
          << QString("stack r_%1 rej 3 3 -norm=addscale -output_norm%2 -out=../result").arg(lights, colour ? " -rgb_equal" : "")
          << "cd .." << "close";
    return lines.join('\n') + '\n';
}

void SirilService::start(const QStringList &lights, const QStringList &darks, const QStringList &flats,
                         const QStringList &bias, const QString &objectName, bool colour, bool mosaic)
{
    if (m_running) return;
    m_stop.storeRelease(0);
    m_resultPath.clear();
    m_lastError.clear();
    m_said.clear();
    m_scriptDone = m_scriptFailed = m_noStarMaps = false;
    m_buffer.clear();
    m_progress = 0;
    m_step = m_steps = 0;
    m_cancelled = false;
    m_framesUsed = int(lights.size());
    m_running = true;
    emit runningChanged();
    emit resultChanged();

    look();
    if (!available()) { end(tr("Siril was not found on this computer.")); return; }
    if (lights.size() < 3) { end(tr("Siril needs at least three photos.")); return; }

    QDir home = PathRules::resultHome(lights.first(), m_telescope, objectName);
    if (PathRules::inside(lights.first(), m_telescope)) QDir().mkpath(home.path());
    const bool sorted = home.dirName().compare(QLatin1String("lights"), Qt::CaseInsensitive) == 0 && home.cdUp();

    QString name = StackingService::resultName(objectName);
    if (name.isEmpty()) name = QStringLiteral("stack");
    m_wanted = home.filePath(QStringLiteral("%1/Stacked_%2_%3f%4_siril.fit")
                                 .arg(sorted ? QStringLiteral("Stacked") : QStringLiteral("stacked"), name).arg(lights.size())
                                 .arg(mosaic ? QStringLiteral("_mosaic") : QString()));

    m_work = std::make_unique<QTemporaryDir>(processFolder(home) + QStringLiteral("/meridian-XXXXXX"));

    const bool useDarks = !darks.isEmpty(), useFlats = !flats.isEmpty(), useBias = !bias.isEmpty();
    QStringList ready;
    if (darks.size() == 1) ready << "dark";
    if (flats.size() == 1) ready << "flat";
    if (bias.size() == 1) ready << "bias";
    const QString text = script(colour, useDarks, useFlats, useBias, mosaic, lights.size() <= 300, ready);
    for (const QString &line : text.split('\n'))
        if (line.startsWith("convert") || line.startsWith("stack") || line.startsWith("calibrate") || line.startsWith("register") || line.startsWith("seq"))
            ++m_steps;
    emit progressChanged();
    const bool ownCopies = mosaic && !colour && !useDarks && !useFlats && !useBias;
    const bool valid = m_work->isValid();
    m_ready.setFuture(QtConcurrent::run(&Workers::jobs(), [=, folder = m_work->path(), place = home.absolutePath(), &stop = m_stop]() -> QString {
        qint64 needed = 0;
        for (const QString &light : lights) {
            if (stop.loadAcquire()) return tr("Stopped.");
            const QFileInfo info(light);
            if (!info.exists()) return tr("%1 could not be found.").arg(info.fileName());
            needed += info.size() * ((colour ? 12 : 5) + (mosaic ? (colour ? 6 : 4) : 0));
        }
        const qint64 room = QStorageInfo(place).bytesAvailable();
        if (room >= 0 && needed > room)
            return tr("Siril needs about %1 GB of free space while it works, and there is %2 GB.").arg(needed / 1e9, 0, 'f', 1).arg(room / 1e9, 0, 'f', 1);
        const QString trouble = tr("The photos could not be made ready for Siril. Check that the drive can be written to.");
        const QDir work(folder);
        if (!valid || !work.mkpath("process") || !work.mkpath("masters")) return trouble;
        QFile file(work.filePath("meridian.ssf"));
        const auto bringSet = [&](const QStringList &files, const QString &several, const QString &single) {
            if (files.size() == 1) return bring(QFileInfo(files.first()).absoluteFilePath(), work.filePath(QStringLiteral("masters/%1_stacked.fit").arg(single)));
            return files.isEmpty() || bringAll(files, work.filePath(several), false, stop);
        };
        return bringAll(lights, work.filePath("lights"), ownCopies, stop)
            && bringSet(darks, "darks", "dark") && bringSet(flats, "flats", "flat") && bringSet(bias, "biases", "bias")
            && file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) > 0 ? QString() : trouble;
    }));
}

void SirilService::run()
{
    if (!m_running) return;
    if (m_stop.loadAcquire()) { end(tr("Stopped.")); return; }
    if (const QString trouble = m_ready.result(); !trouble.isEmpty()) { end(trouble); return; }
    QProcessEnvironment environment = ownEnvironment();
    environment.insert("LC_ALL", "C.UTF-8");
    m_process.setProcessEnvironment(environment);
    m_process.setWorkingDirectory(m_work->path());
    m_process.start(m_command.program, QStringList(m_command.before) << "-d" << m_work->path() << "-s" << m_work->filePath("meridian.ssf"));
}

QByteArray SirilService::sequenceFile(const QString &name, int photos)
{
    QByteArray text = QStringLiteral("S '%1' 1 %2 %2 5 -1 4 0 0\nL -1\n").arg(name).arg(photos).toUtf8();
    for (int i = 1; i <= photos; ++i) text += "I " + QByteArray::number(i) + " 1\n";
    return text;
}

void SirilService::openFiles(const QStringList &photos, const QString &objectName)
{
    if (m_opening || photos.isEmpty()) return;
    m_openError.clear();
    m_openFolder.clear();
    if (findWindow(QSettings().value("siril/program").toString()).program.isEmpty()) {
        chooseProgram();
        if (findWindow(QSettings().value("siril/program").toString()).program.isEmpty()) {
            if (m_openError.isEmpty()) m_openError = tr("Siril was not found on this computer.");
            emit openingChanged();
            emit opened(false);
            return;
        }
    }
    const auto missing = [](const QString &photo) { return tr("%1 could not be found.").arg(QFileInfo(photo).fileName()); };
    if (photos.size() == 1 && !QFileInfo::exists(photos.first())) {
        m_openError = missing(photos.first());
        emit openingChanged();
        emit opened(false);
        return;
    }
    m_opening = true;
    m_openDone = 0;
    m_openTotal = int(photos.size());
    m_stopOpening.storeRelease(0);
    emit openingChanged();
    if (photos.size() == 1 && !PathRules::inside(photos.first(), m_telescope)) {
        endOpening({}, QFileInfo(photos.first()).absoluteFilePath());
        return;
    }

    QDir home = PathRules::resultHome(photos.first(), m_telescope, objectName);
    if (home.dirName().compare(QLatin1String("lights"), Qt::CaseInsensitive) == 0) home.cdUp();
    QString name = StackingService::resultName(objectName);
    if (name.isEmpty()) name = QStringLiteral("photos");
    const QDir process(processFolder(home));
    QString folder = process.filePath(QStringLiteral("Siril_%1").arg(name));
    for (int copy = 2; QFileInfo::exists(folder); ++copy)
        folder = process.filePath(QStringLiteral("Siril_%1_%2").arg(name).arg(copy));
    m_openFolder = folder;
    m_copied.setFuture(QtConcurrent::run(&Workers::jobs(), [this, photos, folder, missing]() -> QString {
        const auto give = [&](const QString &error) { QDir(folder).removeRecursively(); return error; };
        qint64 needed = 0;
        for (const QString &photo : photos) {
            if (m_stopOpening.loadAcquire()) return tr("Stopped.");
            const QFileInfo info(photo);
            if (!info.exists()) return missing(photo);
            needed += info.size();
        }
        if (!QDir().mkpath(folder)) return tr("The photos could not be made ready for Siril. Check that the drive can be written to.");
        const qint64 room = QStorageInfo(folder).bytesAvailable();
        if (room >= 0 && needed > room)
            return give(tr("Siril needs about %1 GB of free space while it works, and there is %2 GB.").arg(needed / 1e9, 0, 'f', 1).arg(room / 1e9, 0, 'f', 1));
        const bool near = sameDrive(photos.first(), folder);
        int number = 0;
        for (const QString &photo : photos) {
            if (m_stopOpening.loadAcquire()) return tr("Stopped.");
            ++number;
            const QString copy = QDir(folder).filePath(QStringLiteral("photo_%1.fit").arg(number, 5, 10, QLatin1Char('0')));
            if (!copyFile(photo, copy, near, m_stopOpening))
                return m_stopOpening.loadAcquire() ? tr("Stopped.") : give(tr("The photos could not be made ready for Siril. Check that the drive can be written to."));
            QFile::setPermissions(copy, QFile::permissions(copy) | QFileDevice::WriteOwner | QFileDevice::ReadOwner);
            QMetaObject::invokeMethod(this, [this, number] { m_openDone = number; emit openingChanged(); }, Qt::QueuedConnection);
        }
        if (photos.size() == 1) return {};
        QFile list(QDir(folder).filePath("photo_.seq"));
        const QByteArray text = sequenceFile("photo_", int(photos.size()));
        return list.open(QIODevice::WriteOnly) && list.write(text) == text.size() ? QString()
             : give(tr("The photos could not be made ready for Siril. Check that the drive can be written to."));
    }));
}

void SirilService::endOpening(const QString &error, const QString &file)
{
    QString trouble = error;
    if (trouble.isEmpty() && !launch(file)) trouble = tr("Siril could not be started.");
    m_opening = false;
    m_openError = trouble;
    if (!error.isEmpty()) m_openFolder.clear();
    leaveNoFolders();
    emit openingChanged();
    emit opened(trouble.isEmpty());
}

bool SirilService::launch(const QString &file)
{
    const Command window = findWindow(QSettings().value("siril/program").toString());
    QProcess process;
    process.setProgram(window.program);
    process.setArguments(QStringList(window.before) << QDir::toNativeSeparators(file));
    process.setWorkingDirectory(QFileInfo(file).absolutePath());
    process.setProcessEnvironment(ownEnvironment());
    return process.startDetached();
}

void SirilService::stopOpening()
{
    m_stopOpening.storeRelease(1);
}

void SirilService::readOutput()
{
    m_buffer += m_process.readAllStandardOutput();
    m_buffer.replace('\r', '\n');
    static const QRegularExpression percent(QStringLiteral("progress:\\s*(-?[0-9.]+)\\s*%"));
    static const QRegularExpression command(QStringLiteral("Running command:\\s*'?(convert|stack|calibrate_single|calibrate|register|seqplatesolve|seqapplyreg)\\b"));
    int cut;
    bool moved = false;
    while ((cut = int(m_buffer.indexOf('\n'))) >= 0) {
        const QString line = QString::fromUtf8(m_buffer.left(cut)).trimmed();
        m_buffer.remove(0, cut + 1);
        if (const auto match = percent.match(line); match.hasMatch()) {
            m_progress = qBound(0.0, match.captured(1).toDouble() / 100.0, 1.0);
            moved = true;
            continue;
        }
        if (command.match(line).hasMatch()) {
            m_step = qMin(m_step + 1, m_steps);
            m_progress = 0;
            moved = true;
        } else if (line.startsWith(QLatin1String("log:")) && line.size() > 6) {
            if (line.contains(QLatin1String("Script execution finished"))) m_scriptDone = true;
            if (line.contains(QLatin1String("Script execution failed"))) m_scriptFailed = true;
            if (line.contains(QLatin1String("unable to retrieve the remote catalogue"))) m_noStarMaps = true;
            static const QStringList chatter { "Script execution", "Exiting", "Setting CWD", "Total execution time", "python" };
            if (std::any_of(chatter.begin(), chatter.end(), [&](const QString &part) { return line.contains(part); })) continue;
            m_said = line.mid(4).trimmed();
        }
    }
    if (moved) emit progressChanged();
}

void SirilService::cancel()
{
    if (!m_running) return;
    m_stop.storeRelease(1);
    if (m_cancelled || m_process.state() == QProcess::NotRunning) return;
    m_cancelled = true;
    m_group = m_process.processId();
    m_family = familyOf(m_group);
#ifdef Q_OS_UNIX
    tell(m_group, m_family, false);
    m_patience.start();
#else
    m_process.kill();
#endif
}

void SirilService::end(const QString &error, const QString &path)
{
    if (!m_running || m_ending) return;
    m_ending = true;
    clean(std::exchange(m_work, nullptr), {}, [this, error, path] {
        m_ending = false;
        m_running = false;
        m_lastError = error;
        m_resultPath = path;
        emit runningChanged();
        emit resultChanged();
        emit finished(error.isEmpty(), path, error);
    });
}

void SirilService::clean(std::unique_ptr<QTemporaryDir> work, const QString &folder, const std::function<void()> &then)
{
    if (!work && (folder.isEmpty() || !QFileInfo::exists(folder))) {
        leaveNoFolders();
        then();
        return;
    }
    const auto once = std::make_shared<std::function<void()>>(then);
    const auto tellOnce = [once] { if (const auto call = std::exchange(*once, nullptr)) call(); };
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher, tellOnce] {
        watcher->deleteLater();
        leaveNoFolders();
        tellOnce();
        --m_cleaning;
        emit cleaningChanged();
    });
    ++m_cleaning;
    emit cleaningChanged();
    QTimer::singleShot(400, this, tellOnce);
    watcher->setFuture(QtConcurrent::run(&Workers::jobs(), [work = std::shared_ptr<QTemporaryDir>(std::move(work)), folder]() mutable {
        work.reset();
        if (!folder.isEmpty()) QDir(folder).removeRecursively();
    }));
}

QString SirilService::processFolder(const QDir &home)
{
    const QString folder = home.absoluteFilePath(QStringLiteral("process"));
    if (!QFileInfo::exists(folder)) m_madeFolders << folder;
    QDir().mkpath(folder);
    return folder;
}

void SirilService::leaveNoFolders()
{
    m_madeFolders.removeIf([](const QString &folder) { return QDir().rmdir(folder) || !QFileInfo::exists(folder); });
}
