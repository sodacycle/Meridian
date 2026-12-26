#include "pictureservice.h"
#include "workers.h"
#include "fitsimageprovider.h"
#include "fitspixelreader.h"
#include "pathrules.h"
#include "picturemaker.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImageWriter>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrentRun>
#include <algorithm>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace {

class StoppableFile : public QSaveFile
{
public:
    StoppableFile(const QString &path, QAtomicInt &state) : QSaveFile(path), m_state(state) {}

    bool finish()
    {
        if (!flush()) return false;
#ifdef Q_OS_UNIX
        ::fsync(handle());
#endif
        return m_state.testAndSetOrdered(PictureMaker::Running, PictureMaker::Finishing) && commit();
    }

protected:
    qint64 writeData(const char *data, qint64 size) override
    {
        return m_state.loadRelaxed() == PictureMaker::Stopped ? -1 : QSaveFile::writeData(data, size);
    }

private:
    QAtomicInt &m_state;
};

}

PictureService::PictureService(QObject *parent) : QObject(parent) {}

PictureService::~PictureService()
{
    for (const Job &job : std::as_const(m_jobs)) job.state->testAndSetOrdered(PictureMaker::Running, PictureMaker::Stopped);
    for (Job &job : m_jobs) job.work.waitForFinished();
}

void PictureService::end(const QString &error)
{
    m_lastError = error;
    m_savedPath = error.isEmpty() ? m_target : QString();
    emit changed();
    emit finished(error.isEmpty(), m_savedPath, error);
}

void PictureService::chooseAndSave(const QString &photo, const QString &look)
{
    if (saving() || photo.isEmpty()) return;
    const QStringList kinds { tr("JPEG picture, small and good for sharing (*.jpg)"),
                              tr("PNG picture, no loss (*.png)"),
                              tr("TIFF picture, 16 bits, for photo editors (*.tif)") };
    static const QStringList endings { "jpg", "png", "tif" };
    QString folder = QSettings().value("pictures/folder").toString();
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (folder.isEmpty()) folder = QDir::homePath();
    QString chosen = kinds.first();
    QString path = QFileDialog::getSaveFileName(nullptr, tr("Save the picture"),
                                                QDir(folder).filePath(QFileInfo(photo).completeBaseName() + QStringLiteral(".jpg")),
                                                kinds.join(QStringLiteral(";;")), &chosen);
    if (path.isEmpty()) return;
    const int kind = std::max(0, int(kinds.indexOf(chosen)));
    const QString ending = QFileInfo(path).suffix().toLower();
    const bool known = QStringList { "jpg", "jpeg", "png", "tif", "tiff" }.contains(ending);
    if (!known || (kind > 0 && ending == QLatin1String("jpg"))) {
        const QString stem = known ? path.chopped(ending.size() + 1) : path;
        path = stem + QLatin1Char('.') + endings.at(kind);
        for (int copy = 2; QFileInfo::exists(path); ++copy)
            path = QStringLiteral("%1 %2.%3").arg(stem).arg(copy).arg(endings.at(kind));
    }
    QSettings().setValue("pictures/folder", QFileInfo(path).absolutePath());
    save(photo, look, path);
}

void PictureService::save(const QString &photo, const QString &look, const QString &target)
{
    if (saving()) return;
    m_target = target;
    m_savedPath.clear();
    m_lastError.clear();
    m_stopped = false;
    const QString ending = QFileInfo(target).suffix().toLower();
    if (QFileInfo(photo).absoluteFilePath() == QFileInfo(target).absoluteFilePath()
        || !QStringList { "jpg", "jpeg", "png", "tif", "tiff" }.contains(ending)) {
        end(tr("Pictures can be saved as JPEG, PNG or TIFF."));
        return;
    }
    if (PathRules::inside(target, m_telescope)) {
        end(tr("Pictures cannot be saved on the telescope. Choose a folder on this computer."));
        return;
    }
    m_jobs.removeIf([](const Job &job) { return job.work.isFinished(); });
    m_state = std::make_shared<QAtomicInt>(PictureMaker::Running);
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, state = m_state] {
        watcher->deleteLater();
        if (m_state != state) return;
        m_state.reset();
        end(watcher->result());
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [photo, target, ending, state = m_state, look = PictureMaker::Look::from(look)]() -> QString {
        const bool tiff = ending.startsWith(QLatin1String("tif"));
        const QImage picture = PictureMaker::make(photo, look, tiff, state.get());
        if (state->loadRelaxed() == PictureMaker::Stopped) return {};
        if (picture.isNull())
            return FitsPixelReader::tooBig(photo) ? tr("This photo is too large to open with the memory that is free. Close other programs and try again.")
                                                  : tr("The photo could not be read.");
        const QString trouble = tr("The picture could not be saved. Check that the drive is connected and has enough free space.");
        StoppableFile file(target, *state);
        if (!file.open(QIODevice::WriteOnly)) return trouble;
        if (tiff) return PictureMaker::writeTiff(file, picture, state.get()) && file.finish() ? QString() : trouble;
        QImageWriter writer(&file, ending == QLatin1String("png") ? "png" : "jpg");
        if (ending != QLatin1String("png")) writer.setQuality(95);
        return writer.write(picture) && file.finish() ? QString() : trouble;
    });
    m_jobs << Job { m_state, job };
    watcher->setFuture(job);
    emit changed();
}

void PictureService::cancel()
{
    if (!m_state || !m_state->testAndSetOrdered(PictureMaker::Running, PictureMaker::Stopped)) return;
    m_state.reset();
    m_stopped = true;
    end(tr("Stopped. No picture was saved."));
}

void PictureService::showSaved()
{
    if (!m_savedPath.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_savedPath).absolutePath()));
}

void PictureService::clear()
{
    if (saving()) return;
    m_savedPath.clear();
    m_lastError.clear();
    m_stopped = false;
    emit changed();
}

void PictureService::forget()
{
    PictureMaker::forget();
}

double PictureService::suitedStretch(const QString &photo) const
{
    return FitsImageProvider::suitedStretch(photo);
}
