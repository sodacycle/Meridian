#pragma once

#include "objectpictures.h"

#include <QAtomicInt>
#include <QFuture>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <memory>

class PhotoGalleryModel;

class LibraryPictures : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap pictures READ pictures NOTIFY picturesChanged)
    Q_PROPERTY(QVariantMap choices READ choices NOTIFY choicesChanged)
    Q_PROPERTY(bool reading READ reading NOTIFY readingChanged)
    Q_PROPERTY(QObject *gallery READ gallery WRITE setGallery NOTIFY galleryChanged)

public:
    explicit LibraryPictures(ObjectPictures *stacks, QObject *parent = nullptr);
    ~LibraryPictures() override;

    QVariantMap pictures() const { return m_pictures; }
    QVariantMap choices() const { return m_choices; }
    bool reading() const { return m_running > 0; }
    QObject *gallery() const;
    void setGallery(QObject *gallery);

    Q_INVOKABLE void want(const QString &name);
    Q_INVOKABLE void leave(const QString &name);
    Q_INVOKABLE void choose(const QString &name, const QString &path);
    Q_INVOKABLE void automatic(const QString &name);
    Q_INVOKABLE QString objectOf(const QString &path) const;
    Q_INVOKABLE void stop();

public slots:
    void refresh();
    void forget();

signals:
    void picturesChanged();
    void choicesChanged();
    void readingChanged();
    void galleryChanged();

private:
    struct Made {
        ObjectPictures::Small small;
        QString path, kind, file, moved;
    };
    using State = std::shared_ptr<QAtomicInt>;

    void refresh(const QString &name);
    void save() const;
    static Made make(const QString &file, const QString &chosen, const QStringList &places,
                     const std::optional<ObjectPictures::Stack> &stack, const std::optional<ObjectPictures::Place> &place, const QStringList &photos, const Made &before, const State &state);

    ObjectPictures *m_stacks;
    PhotoGalleryModel *m_gallery = nullptr;
    QVariantMap m_pictures;
    QVariantMap m_choices;
    QHash<QString, int> m_wanted;
    QSet<QString> m_checked;
    QHash<QString, State> m_states;
    QHash<QString, Made> m_made;
    QList<QFuture<Made>> m_jobs;
    int m_running = 0;
};
