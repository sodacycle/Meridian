#pragma once
#include <QAbstractListModel>
#include <QList>
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <optional>

class PhotoGalleryModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject* scanner READ scanner WRITE setScanner NOTIFY scannerChanged)
    Q_PROPERTY(int  count     READ count     NOTIFY countChanged)
    Q_PROPERTY(bool hasResult READ hasResult NOTIFY countChanged)

public:
    enum Roles {
        TargetNameRole = Qt::UserRole + 1,
        PhotoCountRole,
        TotalTimeRole,
        LastNightRole,
        PreviewPathRole
    };

    explicit PhotoGalleryModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QObject *scanner() const { return m_scanner; }
    void setScanner(QObject *scanner);
    int  count() const { return static_cast<int>(m_items.size()); }
    bool hasResult() const { return m_hasResult; }

    Q_INVOKABLE int rowOf(const QString &targetName) const;
    Q_INVOKABLE QVariantMap get(int row) const;
    QString nameAt(int row) const { return m_items.value(row).name; }
    int photosAt(int row) const { return m_items.value(row).photoCount; }
    qint64 bytesAt(int row) const { return m_items.value(row).bytes; }
    std::optional<QPointF> placeAt(int row) const { return m_items.value(row).place; }
    QStringList photosOf(const QString &targetName) const;

    static QString plainDuration(double seconds);
    static QString plainNight(const QString &utcStart);

public slots:
    void retranslate();
    void load(const QVariantList &files, const QVariantList &targets);

signals:
    void scannerChanged();
    void countChanged();

private:
    struct Item {
        QString name;
        int     photoCount = 0;
        double  seconds = 0.0;
        qint64  bytes = 0;
        std::optional<QPointF> place;
        QString lastStart;
        QString previewStart;
        QString previewPath;
        QList<QPair<QString, QString>> photos;
    };

    QObject    *m_scanner = nullptr;
    QList<Item> m_items;
    bool        m_hasResult = false;
};
