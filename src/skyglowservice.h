#pragma once
#include "skyglow.h"

#include <QFuture>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <memory>
#include <optional>

class SkyGlowService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString whyNot READ whyNot NOTIFY changed)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)
    Q_PROPERTY(QString chosen READ chosen NOTIFY changed)
    Q_PROPERTY(QString reason READ reason NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString look READ look NOTIFY changed)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY changed)
    Q_PROPERTY(bool changedByHand READ changedByHand NOTIFY changed)
    Q_PROPERTY(QVariantList points READ points NOTIFY changed)
    Q_PROPERTY(QVariantList areas READ areas NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool hasCopied READ hasCopied NOTIFY changed)
    Q_PROPERTY(bool saving READ saving NOTIFY changed)
    Q_PROPERTY(QString savedPath READ savedPath NOTIFY changed)
    Q_PROPERTY(QString savedGlowPath READ savedGlowPath NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)
    Q_PROPERTY(bool needsFolder READ needsFolder NOTIFY changed)

public:
    explicit SkyGlowService(QObject *parent = nullptr);
    ~SkyGlowService() override;

    QString path() const { return m_path; }
    bool available() const { return m_trouble == Trouble::None; }
    QString whyNot() const { return textOf(m_trouble); }
    QString mode() const;
    QString chosen() const;
    QString reason() const;
    QString warning() const;
    bool busy() const { return m_state != nullptr; }
    QString look() const;
    QVariantMap settings() const;
    bool changedByHand() const;
    QVariantList points() const { return m_points; }
    QVariantList areas() const { return m_areas; }
    bool canUndo() const { return !m_before.isEmpty(); }
    bool canRedo() const { return !m_after.isEmpty(); }
    bool hasCopied() const { return m_copied.has_value(); }
    bool saving() const { return m_saving != nullptr; }
    QString savedPath() const { return m_savedPath; }
    QString savedGlowPath() const { return m_savedGlowPath; }
    QString lastError() const { return textOf(m_error); }
    bool needsFolder() const { return m_needsFolder; }

    void setPath(const QString &path);
    void setMode(const QString &mode);
    void setTelescope(const QString &mountPath) { m_telescope = mountPath; }
    void retranslate() { emit changed(); }

    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void addPoint(double x, double y);
    Q_INVOKABLE void movePoint(int id, double x, double y);
    Q_INVOKABLE void removePoint(int id);
    Q_INVOKABLE void placeAgain();
    Q_INVOKABLE void addCircle(double x, double y, double r);
    Q_INVOKABLE void addOutline(const QVariantList &points);
    Q_INVOKABLE void moveArea(int id, double dx, double dy);
    Q_INVOKABLE void resizeArea(int id, double r);
    Q_INVOKABLE void removeArea(int id);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void copySettings();
    Q_INVOKABLE void useCopied();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void useAutomaticForFinish(bool on);
    Q_INVOKABLE void save(bool alsoGlow, const QString &folder);
    Q_INVOKABLE void cancelSave();
    Q_INVOKABLE void clearSaved();
    Q_INVOKABLE QString chooseFolder();

signals:
    void changed();

private:
    enum class Trouble { None, NoPhoto, Jpeg, Unreadable, TooLarge, TooSmall, OnTelescope, OriginalGone, OtherKind, CannotWrite, GlowNotWritten, NothingFound, Stopped };
    using State = std::shared_ptr<QAtomicInt>;
    struct Edits {
        std::vector<SkyGlow::Point> points;
        std::vector<int> removedPoints;
        std::vector<SkyGlow::Area> areas;
        QStringList removedAreas;
    };
    struct Found {
        std::shared_ptr<const SkyGlow::Cells> cells;
        std::shared_ptr<const SkyGlow::Glow> glow;
        Trouble trouble = Trouble::None;
        QString stamp;
        double tall = 0.0;
    };
    struct Saved { Trouble trouble = Trouble::None; QString path, glowPath; };
    struct Job { State state; QFuture<void> work; };

    static QString textOf(Trouble trouble);
    static QString stampOf(const QString &path);
    static Found findOut(const QString &path, const SkyGlow::Settings &settings, const QAtomicInt *state);
    static Saved write(const QString &path, const SkyGlow::Settings &settings, bool alsoGlow, const QString &folder, const QString &telescope, const QAtomicInt *state);

    SkyGlow::Mode modeNow() const;
    SkyGlow::Settings settingsNow() const;
    bool editable() const { return available() && modeNow() != SkyGlow::Mode::Off; }
    Edits edits() const;
    void apply(const Edits &edits);
    void rememberEdits();
    SkyGlow::Area *ownArea(int id);
    int newId() const;
    void update(bool keep = true);
    void showLists();
    void keepNow();
    void track(const State &state, const QFuture<void> &work);

    QString m_path, m_telescope;
    SkyGlow::Settings m_settings;
    std::optional<SkyGlow::Settings> m_copied;
    bool m_finishing = false, m_modeChosen = false;
    int m_key = 0;
    Trouble m_trouble = Trouble::NoPhoto;
    Found m_found;
    std::shared_ptr<const SkyGlow::Glow> m_shown;
    QByteArray m_foundFor;
    double m_tall = 1.0;
    QVariantList m_points, m_areas;
    QList<Edits> m_before, m_after;
    State m_state, m_saving;
    QList<Job> m_jobs;
    QTimer m_keepSoon;
    bool m_unkept = false;
    QString m_savedPath, m_savedGlowPath;
    Trouble m_error = Trouble::None;
    bool m_needsFolder = false;
};
