#pragma once
#include <QDate>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class CatalogService;

class SchedulerService : public QObject
{
    Q_OBJECT
public:
    explicit SchedulerService(QObject *parent = nullptr);

    Q_INVOKABLE void setPlace(double latitude, double longitude);
    Q_INVOKABLE void setCatalog(QObject *catalog);

    Q_INVOKABLE QString titleOf(const QString &objectName) const;
    Q_INVOKABLE QString catalogNameOf(const QString &objectName) const;

    Q_INVOKABLE void toggleObject(const QString &dateStr, const QString &objectName);

    Q_INVOKABLE bool        isScheduled(const QString &dateStr, const QString &objectName) const;
    Q_INVOKABLE QStringList objectsForDate(const QString &dateStr) const;
    Q_INVOKABLE int         countForDate(const QString &dateStr) const;
    Q_INVOKABLE QStringList plannedForDate(const QString &dateStr) const;

    Q_INVOKABLE QVariantMap  nightOf(const QString &dateStr) const;
    Q_INVOKABLE QVariantMap  check(const QString &dateStr, double startMs, double endMs) const;
    Q_INVOKABLE QVariantMap  suggest(const QString &dateStr, double fromMs, double untilMs) const;
    Q_INVOKABLE QVariantMap  read(const QString &dateStr, const QString &text, double nearMs, bool utc = false) const;
    Q_INVOKABLE QVariantList timesForDate(const QString &dateStr) const;

    Q_INVOKABLE int  addTime(const QString &dateStr, const QString &objectName, double startMs, double endMs);
    Q_INVOKABLE bool changeTime(int id, double startMs, double endMs);
    Q_INVOKABLE void removeTime(int id);

signals:
    void scheduleChanged();
    void placeChanged();
    void namesChanged();

private:
    struct Block {
        int     id = 0;
        QString object;
        QString date;
        int     clockStart = 0;
        int     clockEnd   = 0;
        qint64  start = 0;
        qint64  end   = 0;
    };
    struct Night {
        bool   open = false;
        qint64 midnight = 0;
        qint64 from  = 0;
        qint64 until = 0;
        qint64 dusk  = 0;
        qint64 dawn  = 0;
    };
    struct Span { qint64 start; qint64 end; };

    bool   placed() const { return m_latitude != 0.0 || m_longitude != 0.0; }
    qint64 midnightOf(const QDate &date) const;
    Night  nightFor(const QString &dateStr) const;
    bool   belongs(const Block &block, const QString &dateStr, qint64 midnight) const;
    QString dateOf(const Block &block) const;
    static Span spanOf(const Block &block);

    void readNames();
    void load();
    void save() const;

    QHash<QString, QStringList> m_schedule;
    QList<Block> m_blocks;
    QPointer<CatalogService> m_catalog;
    QHash<QString, QString> m_names;
    int    m_nextId    = 1;
    double m_latitude  = 0.0;
    double m_longitude = 0.0;
};
