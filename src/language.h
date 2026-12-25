#pragma once
#include <QLocale>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTranslator>
#include <QVariantList>

class AppSettings;

class Language : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY changed)
    Q_PROPERTY(QString effective READ effective NOTIFY changed)
    Q_PROPERTY(QVariantList choices READ choices CONSTANT)

public:
    explicit Language(AppSettings *settings, QObject *parent = nullptr);
    Language(AppSettings *settings, const QString &folder, QObject *parent = nullptr);
    ~Language() override;

    static Language *instance();

    QString current() const { return m_current; }
    QString effective() const { return m_effective; }
    QVariantList choices() const;
    void setCurrent(const QString &code);

    static QStringList codes();
    static QString bestMatch(const QStringList &uiLanguages, const QStringList &available);
    static QLocale localeFor(const QString &code, const QLocale &computer);

signals:
    void changed();

private:
    void follow();
    void apply();
    void install(QTranslator &translator, const QString &name, bool fromQt);

    AppSettings *m_settings;
    QString      m_folder;
    QStringList  m_available;
    QString      m_current;
    QString      m_effective;
    QTranslator  m_qtBase;
    QTranslator  m_qtDeclarative;
    QTranslator  m_app;
};
