#pragma once
#include <QDate>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimeZone>
#include <functional>

class WorldClock : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString choice READ choice WRITE setChoice NOTIFY changed)
    Q_PROPERTY(QString label  READ label  NOTIFY changed)
    Q_PROPERTY(bool estimated READ estimated NOTIFY changed)

public:
    explicit WorldClock(QObject *parent = nullptr);

    QString choice() const { return m_choice; }
    QString label() const;
    bool estimated() const;
    void setChoice(const QString &choice);

    Q_INVOKABLE QStringList zones() const;
    Q_INVOKABLE QString time(double ms, bool utc = false) const;
    Q_INVOKABLE QString day(double ms) const;
    Q_INVOKABLE void setPlace(double latitude, double longitude);

    static QTimeZone zoneFor(const QString &choice, bool placed, double longitude,
                             const QTimeZone &computer, qint64 ms);
    static QTimeZone zoneAt(qint64 ms);
    static std::function<QTimeZone(qint64)> zoneReader();
    static QString nightOf(const QString &utc);

signals:
    void changed();

private:
    static QTimeZone chosenZone(const QString &choice);

    QString m_choice;
    QTimeZone m_zone;
    bool    m_placed = false;
    double  m_longitude = 0.0;
    static QPointer<WorldClock> s_active;
    static QHash<QString, QString> s_nights;
};
