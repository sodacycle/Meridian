#include "librarypictures.h"
#include "fitsimageprovider.h"
#include "photogallerymodel.h"
#include "picturemaker.h"
#include "webstore.h"
#include "workers.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QtConcurrentRun>

namespace {

const QString kChoices = QStringLiteral("library/objectPictures");

QString shortHash(const QString &what)
{
    return QString::fromLatin1(QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha1).toHex().left(20));
}

bool usable(const QString &path)
{
    if (path.isEmpty() || !QFileInfo(path).isFile() || QFileInfo::exists(path + QStringLiteral(".mrj"))) return false;
    return QFileInfo(path).dir().dirName().compare(QLatin1String("rejected"), Qt::CaseInsensitive) != 0;
}

}

LibraryPictures::LibraryPictures(ObjectPictures *stacks, QObject *parent)
    : QObject(parent)
    , m_stacks(stacks)
    , m_choices(QJsonDocument::fromJson(QSettings().value(kChoices).toByteArray()).object().toVariantMap())
{
    connect(m_stacks, &ObjectPictures::stacksRead, this, qOverload<>(&LibraryPictures::refresh));
    connect(m_stacks, &ObjectPictures::stacksOutdated, this, [this] {
        m_checked.clear();
        if (!m_wanted.isEmpty()) m_stacks->readStacks();
    });
}

LibraryPictures::~LibraryPictures()
{
    stop();
    for (QFuture<Made> &job : m_jobs) job.waitForFinished();
}

QObject *LibraryPictures::gallery() const { return m_gallery; }

void LibraryPictures::setGallery(QObject *gallery)
{
    auto *model = qobject_cast<PhotoGalleryModel *>(gallery);
    if (model == m_gallery) return;
    if (m_gallery) disconnect(m_gallery, nullptr, this, nullptr);
    m_gallery = model;
    if (m_gallery) {
        connect(m_gallery, &PhotoGalleryModel::countChanged, this, qOverload<>(&LibraryPictures::refresh));
        connect(m_gallery, &QObject::destroyed, this, [this] { m_gallery = nullptr; });
    }
    emit galleryChanged();
}

void LibraryPictures::want(const QString &name)
{
    if (name.isEmpty()) return;
    ++m_wanted[name];
    if (!m_checked.contains(name)) refresh(name);
}

void LibraryPictures::leave(const QString &name)
{
    const auto it = m_wanted.find(name);
    if (it == m_wanted.end() || --*it > 0) return;
    m_wanted.erase(it);
    if (const State state = m_states.take(name)) state->storeRelaxed(PictureMaker::Stopped);
}

void LibraryPictures::choose(const QString &name, const QString &path)
{
    if (name.isEmpty() || path.isEmpty()) return;
    m_checked.remove(name);
    m_choices[name] = path;
    save();
    emit choicesChanged();
    refresh(name);
}

void LibraryPictures::automatic(const QString &name)
{
    if (m_choices.remove(name) == 0) return;
    m_checked.remove(name);
    save();
    emit choicesChanged();
    refresh(name);
}

QString LibraryPictures::objectOf(const QString &path) const
{
    if (!m_gallery || path.isEmpty()) return {};
    const auto stack = ObjectPictures::stackAt(path);
    if (!stack) return {};
    for (int row = 0; row < m_gallery->count(); ++row) {
        const QString name = m_gallery->nameAt(row);
        if (m_stacks->sameObject(name, stack->object)) return name;
    }
    return {};
}

void LibraryPictures::stop()
{
    for (const State &state : std::as_const(m_states)) state->storeRelaxed(PictureMaker::Stopped);
    m_states.clear();
}

void LibraryPictures::refresh()
{
    m_checked.clear();
    const QStringList names = m_wanted.keys();
    for (const QString &name : names) refresh(name);
}

void LibraryPictures::refresh(const QString &name)
{
    if (!m_wanted.contains(name) || !m_gallery) return;
    if (!m_stacks->stacksKnown()) {
        m_stacks->readStacks();
        return;
    }
    if (const State before = m_states.take(name)) before->storeRelaxed(PictureMaker::Stopped);
    m_checked.remove(name);
    const State state = std::make_shared<QAtomicInt>(PictureMaker::Running);
    m_states[name] = state;

    const QString chosen = m_choices.value(name).toString();
    const QStringList places = chosen.isEmpty() ? QStringList() : m_stacks->stacksNamed(QFileInfo(chosen).fileName());
    auto *watcher = new QFutureWatcher<Made>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, name, chosen, state] {
        watcher->deleteLater();
        const Made made = watcher->result();
        if (--m_running == 0) {
            PictureMaker::forget();
            emit readingChanged();
        }
        if (m_states.value(name) != state) return;
        m_states.remove(name);
        if (state->loadRelaxed() == PictureMaker::Stopped) return;
        if (!made.moved.isEmpty() && m_choices.value(name).toString() == chosen) {
            m_choices[name] = made.moved;
            save();
            emit choicesChanged();
        }
        m_made[name] = made;
        if (!made.small.source.isEmpty()) m_checked.insert(name);
        QVariantMap now;
        if (!made.small.source.isEmpty()) {
            now = made.small.map();
            now.insert({ { "path", made.path }, { "kind", made.kind } });
        }
        if (m_pictures.value(name).toMap() == now) return;
        if (now.isEmpty()) m_pictures.remove(name);
        else m_pictures[name] = now;
        emit picturesChanged();
    });
    const QString file = WebStore::picturesFolder() + QStringLiteral("/object-") + shortHash(name);
    const auto job = QtConcurrent::run(&Workers::pictures(), [file, chosen, places, stack = m_stacks->bestStack(name), place = m_stacks->placeOf(name), photos = m_gallery->photosOf(name), before = m_made.value(name), state] {
        return make(file, chosen, places, stack, place, photos, before, state);
    });
    m_jobs.removeIf([](const QFuture<Made> &one) { return one.isFinished(); });
    m_jobs << job;
    if (m_running++ == 0) emit readingChanged();
    watcher->setFuture(job);
}

LibraryPictures::Made LibraryPictures::make(const QString &file, const QString &chosen, const QStringList &places,
                                            const std::optional<ObjectPictures::Stack> &stack, const std::optional<ObjectPictures::Place> &place, const QStringList &photos, const Made &before, const State &state)
{
    const auto stopped = [&] { return state->loadRelaxed() == PictureMaker::Stopped; };
    const auto attempt = [&](const QString &path, const QString &kind) -> Made {
        if (stopped() || !usable(path)) return {};
        const QFileInfo info(path);
        const QString id = path + '|' + QString::number(info.lastModified().toSecsSinceEpoch()) + '|' + QString::number(info.size());
        const QString target = file + '-' + shortHash(QStringLiteral("evened|") + id) + QStringLiteral(".jpg");
        Made made { {}, path, kind, target, {} };
        if (const auto kept = ObjectPictures::kept(target)) {
            made.small = *kept;
            return made;
        }
        if (before.file == target && before.small.source.startsWith(QLatin1String("data:"))) {
            made.small = before.small;
            return made;
        }
        PictureMaker::Look look;
        look.automatic = true;
        if (kind == QLatin1String("stack") || (kind == QLatin1String("chosen") && ObjectPictures::stackAt(path))) {
            look.finish = look.trim = true;
            look.evenly = 1;
        } else if (const auto levels = FitsImageProvider::levels(path, look); levels && levels->noisy > 0.5) {
            look.finish = true;
            look.sky = 0.18;
            look.denoise = 2;
        }
        made.small = ObjectPictures::smallPicture(path, look, target, state.get(), place);
        if (made.small.source.isEmpty()) return {};
        const QDir folder = QFileInfo(target).dir();
        for (const QString &old : folder.entryList({ QFileInfo(file).fileName() + QStringLiteral("-*.jpg") }, QDir::Files))
            if (old != QFileInfo(target).fileName()) QFile::remove(folder.filePath(old));
        return made;
    };

    if (!chosen.isEmpty()) {
        if (Made made = attempt(chosen, QStringLiteral("chosen")); !made.small.source.isEmpty()) return made;
        if (!stopped() && !QFileInfo::exists(chosen)) {
            const QString ending = '/' + QFileInfo(chosen).fileName();
            QStringList elsewhere = places;
            for (const QString &photo : photos) if (photo.endsWith(ending)) elsewhere << photo;
            for (const QString &place : std::as_const(elsewhere)) {
                Made made = attempt(place, QStringLiteral("chosen"));
                if (made.small.source.isEmpty()) continue;
                made.moved = place;
                return made;
            }
        }
    }
    if (stack)
        if (Made made = attempt(stack->path, QStringLiteral("stack")); !made.small.source.isEmpty()) return made;
    int unreadable = 0;
    for (const QString &photo : photos) {
        if (stopped() || unreadable > 5) break;
        if (!usable(photo)) continue;
        if (Made made = attempt(photo, QStringLiteral("photo")); !made.small.source.isEmpty()) return made;
        ++unreadable;
    }
    return {};
}

void LibraryPictures::forget()
{
    m_pictures.clear();
    m_made.clear();
    emit picturesChanged();
    refresh();
}

void LibraryPictures::save() const
{
    QSettings().setValue(kChoices, QJsonDocument(QJsonObject::fromVariantMap(m_choices)).toJson(QJsonDocument::Compact));
}
