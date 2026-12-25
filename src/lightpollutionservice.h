#pragma once
#include <QList>
#include <QObject>
#include <QStringList>

class LightPollutionService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int         bortleClass READ bortleClass NOTIFY dataChanged)
    Q_PROPERTY(QString     bortleLabel READ bortleLabel NOTIFY dataChanged)
    Q_PROPERTY(QStringList labels      READ labels      NOTIFY dataChanged)
    Q_PROPERTY(bool        estimated   READ estimated   NOTIFY dataChanged)
    Q_PROPERTY(bool        available   READ available   NOTIFY dataChanged)

public:
    explicit LightPollutionService(QObject *parent = nullptr);

    int         bortleClass() const { return m_bortle; }
    QString     bortleLabel() const { return labels().value(m_bortle - 1); }
    QStringList labels()      const;
    bool        available()   const { return m_bortle > 0; }
    bool        estimated()   const { return m_estimated; }

    static double skyBrightness(double latitude, double longitude);
    static int    bortleFor(double brightness);

    Q_INVOKABLE void setPlace(double latitude, double longitude);
    Q_INVOKABLE void choose(int bortle);

signals:
    void dataChanged();

private:
    struct Place { double latitude, longitude; int bortle; };

    qsizetype nearest() const;
    void show();
    void read();
    void write() const;

    QList<Place> m_places;
    double m_latitude  = 0.0;
    double m_longitude = 0.0;
    int    m_bortle    = 0;
    bool   m_estimated = false;
};
