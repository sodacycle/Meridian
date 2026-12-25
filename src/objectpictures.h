#pragma once

#include <QAtomicInt>
#include <QFuture>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <memory>
#include <optional>

class CatalogService;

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

    explicit ObjectPictures(CatalogService *catalog, QObject *parent = nullptr);
    ~ObjectPictures() override;

    QVariantMap pictures() const { return m_pictures; }
    QString choice() const { return m_choice; }
    void setChoice(const QString &choice);
    void setFolders(const QStringList &folders);
    bool busy() const;
    bool reading() const { return m_indexing || !m_rendering.isEmpty(); }

    Q_INVOKABLE void want(const QStringList &names);
    Q_INVOKABLE void stop();

    static std::optional<Stack> stackAt(const QString &path);
    static QHash<QString, Stack> findStacks(const QStringList &folders, const QAtomicInt &stopped);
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

private:
    static void weigh(Stack &stack);
    struct Found {
        QString file;
        QString data;
        QString credit;
        QString page;
        qint64  asked = 0;
    };

    QStringList keysOf(const QString &name) const;
    void show(const QString &name);
    void gather();
    void index();
    void render(const QString &name, const Stack &stack);
    void askWeb(const QStringList &names);
    void askCredits(const QHash<QString, QStringList> &byFile);
    void download(const QString &url, const QStringList &names, const QString &credit, const QString &page);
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
    QHash<QString, Stack> m_stacks;
    QHash<QString, QString> m_mine;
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
