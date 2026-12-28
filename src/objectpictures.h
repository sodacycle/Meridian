#pragma once

#include <QAtomicInt>
#include <QFuture>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <memory>
#include <optional>

class CatalogService;

namespace PictureMaker { struct Look; }

class ObjectPictures : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap pictures READ pictures NOTIFY picturesChanged)
    Q_PROPERTY(bool reading READ reading NOTIFY readingChanged)
    Q_PROPERTY(QString choice READ choice WRITE setChoice NOTIFY choiceChanged)

public:
    struct Stack {
        QString path;
        QString object;
        double  seconds = 0.0;
        qint64  mtime = 0;
        qint64  size = 0;
    };

    struct Place {
        double ra = 0.0, dec = 0.0, radius = 0.0;
    };
    struct Small {
        QString source;
        QPointF focus { 0.5, 0.5 };
        QVariantMap map() const { return { { "source", source }, { "focusX", focus.x() }, { "focusY", focus.y() } }; }
    };

    explicit ObjectPictures(CatalogService *catalog, QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    ~ObjectPictures() override;

    QVariantMap pictures() const { return m_pictures; }
    QString choice() const { return m_choice; }
    void setChoice(const QString &choice);
    void setFolders(const QStringList &folders);
    bool busy() const;
    bool reading() const { return m_indexing || !m_rendering.isEmpty(); }

    Q_INVOKABLE void want(const QStringList &names);
    Q_INVOKABLE void stop();

    void readStacks();
    bool stacksKnown() const { return m_indexed; }
    std::optional<Stack> bestStack(const QString &name) const;
    QStringList stacksNamed(const QString &fileName) const { return m_places.value(fileName); }
    bool sameObject(const QString &name, const QString &other) const;

    static std::optional<Stack> stackAt(const QString &path);
    static QHash<QString, Stack> findStacks(const QStringList &folders, const QAtomicInt &stopped, QHash<QString, QStringList> *places = nullptr);
    std::optional<Place> placeOf(const QString &name) const;
    static std::optional<QPointF> whereIs(const std::optional<Place> &place, const QString &path);
    static Small smallPicture(const QString &path, const PictureMaker::Look &look, const QString &file, const QAtomicInt *stop, const std::optional<Place> &place);
    static std::optional<Small> kept(const QString &file);
    static QString titleFor(const QStringList &names);
    static QString plain(const QString &html);
    static QString credit(const QVariantMap &about);

public slots:
    void lookAgain();
    void forget();

signals:
    void picturesChanged();
    void choiceChanged();
    void readingChanged();
    void stacksRead();
    void stacksOutdated();

private:
    struct Index {
        QHash<QString, Stack> best;
        QHash<QString, QStringList> places;
    };
    static void weigh(Stack &stack);
    struct Found {
        QString file;
        QString data;
        QString credit;
        QString page;
        qint64  asked = 0;
        QString version;
    };

    QStringList keysOf(const QString &name) const;
    void show(const QString &name);
    void gather();
    void index();
    void render(const QString &name, const Stack &stack);
    void askWeb(const QStringList &names);
    void askCredits(const QHash<QString, QStringList> &byFile);
    void download(const QString &url, const QStringList &names, const QString &credit, const QString &page, const QString &version);
    void remember(const QStringList &names, const Found &found);
    void load();
    void save() const;
    QNetworkReply *get(const QUrl &url);

    CatalogService *m_catalog;
    QNetworkAccessManager *m_network;
    QString m_home;
    QString m_choice;
    QStringList m_folders;
    QStringList m_wanted;
    QVariantMap m_pictures;
    mutable QHash<QString, Place> m_positions;
    QHash<QString, Stack> m_stacks;
    QHash<QString, QStringList> m_places;
    QHash<QString, Small> m_mine;
    QHash<QString, QString> m_mineFrom;
    QHash<QString, Found> m_web;
    QSet<QString> m_asking;
    QSet<QString> m_rendering;
    QSet<QString> m_unusable;
    std::shared_ptr<QAtomicInt> m_stop;
    QList<QFuture<void>> m_jobs;
    bool m_indexed = false;
    bool m_indexing = false;
    bool m_again = false;
};
