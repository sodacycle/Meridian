#ifndef METADATAMODEL_H
#define METADATAMODEL_H

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QVariantMap>
#include <QString>
#include <functional>

class MetadataTableModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY viewChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY viewChanged)
    Q_PROPERTY(int revision READ revision NOTIFY photosChanged)

public:
    enum Roles {
        RowRole = Qt::UserRole + 1
    };

    explicit MetadataTableModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int revision() const { return m_revision; }
    int totalCount() const { return static_cast<int>(m_allRows.size()); }
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    Q_INVOKABLE void setData(const QVariantList &rows, const QStringList &columns);
    Q_INVOKABLE void clear();

    Q_INVOKABLE void sortByColumn(const QString &column, bool ascending);
    Q_INVOKABLE void filterByCatalog(const QString &catalog);
    Q_INVOKABLE void filterByTarget(const QString &target);
    Q_INVOKABLE void filterByTargetAndDate(const QString &target, const QString &date);
    Q_INVOKABLE void showAll();
    Q_INVOKABLE void removeByPath(const QString &path);
    Q_INVOKABLE void removeByPaths(const QStringList &paths);
    Q_INVOKABLE QStringList viewPaths() const;
    Q_INVOKABLE QStringList allPaths() const;
    Q_INVOKABLE QStringList pathsForTarget(const QString &target) const;
    Q_INVOKABLE QStringList calibrationPaths() const;
    Q_INVOKABLE QVariantList framesForTarget(const QString &target) const;
    Q_INVOKABLE QStringList  nightAround(const QStringList &paths, const QString &photo) const;
    Q_INVOKABLE QStringList withoutTime(const QStringList &paths) const;
    Q_INVOKABLE QVariantMap  pointingsForPaths(const QStringList &paths) const;
    Q_INVOKABLE bool         hasPhoto(const QString &path) const;
    Q_INVOKABLE QString      targetOf(const QString &path) const;
    Q_INVOKABLE QStringList  pathsLike(const QString &path) const;
    Q_INVOKABLE QVariantMap  placesLike(const QString &path) const;
    Q_INVOKABLE QStringList  rejectedPaths() const;
    Q_INVOKABLE QVariantMap  nightTotals() const;
    Q_INVOKABLE QVariantList objectPlaces() const;
    Q_INVOKABLE QVariantMap  historyOf(const QString &target) const;

signals:
    void viewChanged();
    void photosChanged();

private:
    int rowOf(const QString &path) const;
    QList<int> rowsLike(const QString &path) const;
    void rebuildView(const std::function<bool(const QVariantMap &)> &keep);
    void applySort();

    QList<QVariantMap> m_allRows;
    QHash<QString, int> m_rowOf;
    QStringList        m_removed;
    int                m_revision = 0;
    QList<int>         m_view;
    std::function<bool(const QVariantMap &)> m_keep;
    QStringList        m_columns;
    QString            m_sortColumn;
    bool               m_sortAscending = true;
};

class TargetSummaryModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount)

public:
    enum Roles {
        TargetRole = Qt::UserRole + 1,
        FitsCountRole,
        FilesWithExposureRole,
        IntegrationTimeRole
    };

    explicit TargetSummaryModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    Q_INVOKABLE void   setEntries(const QVariantList &entries);
    Q_INVOKABLE void   sortBy(const QString &column, bool ascending);
    Q_INVOKABLE double integrationSecondsForTarget(const QString &targetName) const;
    Q_INVOKABLE int    sessionCountForTarget(const QString &targetName) const;

private:
    QList<QVariantMap> m_entries;
};

class CalibrationSummaryModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount)

public:
    enum Roles {
        FrameTypeRole = Qt::UserRole + 1,
        ExposureTimeRole,
        GainRole,
        BinningRole,
        SensorTempRole,
        CountRole,
        MostRecentRole
    };

    explicit CalibrationSummaryModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    Q_INVOKABLE void setEntries(const QVariantList &entries);

private:
    QList<QVariantMap> m_entries;
};

class CatalogModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount)

public:
    enum Roles {
        CatalogNameRole = Qt::UserRole + 1,
        CatalogCountRole
    };

    explicit CatalogModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    Q_INVOKABLE void buildFromTargets(const QVariantList &targetSummary);
    Q_INVOKABLE void clear();

private:
    struct CatalogEntry {
        QString name;
        int count = 0;
    };
    QList<CatalogEntry> m_catalogs;
};

#endif
