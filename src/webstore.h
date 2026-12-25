#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <atomic>
#include <optional>

class WebStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(double bytes READ bytes NOTIFY bytesChanged)

public:
    explicit WebStore(QObject *parent = nullptr);
    ~WebStore() override;

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    double bytes() const { return m_bytes; }

    Q_INVOKABLE void measure();
    Q_INVOKABLE void clear();

    static bool keeps() { return s_keeps.load(); }
    static QString picturesFolder();
    static std::optional<QByteArray> find(const QString &key, qint64 seconds);
    static std::optional<QByteArray> findAny(const QString &key);
    static void keep(const QString &key, const QByteArray &data);

signals:
    void enabledChanged();
    void bytesChanged();
    void cleared();

private:
    static QString folder();
    static QString fileFor(const QString &key);
    void trim();

    bool   m_enabled = true;
    double m_bytes = 0;
    static std::atomic<bool> s_keeps;
};
