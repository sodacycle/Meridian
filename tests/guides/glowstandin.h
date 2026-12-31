#pragma once

#include "fitsimageprovider.h"

#include <QMutex>
#include <QObject>
#include <QVariant>
#include <QtMath>

class GlowStandIn : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path MEMBER m_path WRITE setPath NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString whyNot READ whyNot NOTIFY changed)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)
    Q_PROPERTY(QString chosen READ chosen NOTIFY changed)
    Q_PROPERTY(QString reason READ reason NOTIFY changed)
    Q_PROPERTY(QString warning MEMBER warning NOTIFY changed)
    Q_PROPERTY(bool busy MEMBER busy NOTIFY changed)
    Q_PROPERTY(QString look READ look NOTIFY changed)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY changed)
    Q_PROPERTY(bool changedByHand READ changedByHand NOTIFY changed)
    Q_PROPERTY(QVariantList points READ points NOTIFY changed)
    Q_PROPERTY(QVariantList areas READ areas NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool hasCopied READ hasCopied NOTIFY changed)
    Q_PROPERTY(bool saving MEMBER saving NOTIFY changed)
    Q_PROPERTY(QString savedPath MEMBER savedPath NOTIFY changed)
    Q_PROPERTY(QString savedGlowPath MEMBER savedGlowPath NOTIFY changed)
    Q_PROPERTY(QString lastError MEMBER lastError NOTIFY changed)
    Q_PROPERTY(bool needsFolder MEMBER needsFolder NOTIFY changed)

public:
    struct Marks { QVariantList points, areas; };
    struct Kept { QString mode = "off"; QVariantMap settings; Marks marks; bool byHand = false, forFinish = false; QList<Marks> undo, redo; };

    QString warning, savedPath, savedGlowPath, lastError, folder = "/tmp/elsewhere";
    bool busy = false, saving = false, needsFolder = false;
    QStringList calls;

    bool available() const { return !m_path.isEmpty() && !m_path.endsWith(".jpg"); }
    QString whyNot() const
    {
        return m_path.isEmpty() ? "Open a photo first." : available() ? "" : "This works on FITS files only. A JPEG no longer holds the faint detail it needs.";
    }
    QString path() const { return m_path; }
    QString mode() const { return !available() ? "off" : now().forFinish ? "auto" : now().mode; }
    QString chosen() const { return mode() == "auto" ? "gentle" : ""; }
    QString reason() const { return mode() == "auto" ? "Gentle, because the nebula fills most of the picture." : ""; }
    QString look() const
    {
        const int number = QStringList { "off", "auto", "gentle", "strong" }.indexOf(mode());
        return number <= 0 ? QString() : QString("gl=%1&gk=%2").arg(number).arg(m_turn);
    }
    QVariantMap settings() const { return now().settings; }
    bool changedByHand() const { return now().byHand; }
    QVariantList points() const { return now().marks.points; }
    QVariantList areas() const { return now().marks.areas; }
    bool canUndo() const { return !now().undo.isEmpty(); }
    bool canRedo() const { return !now().redo.isEmpty(); }
    bool hasCopied() const { return !m_copied.isEmpty(); }

    void setPath(const QString &path)
    {
        if (path == m_path) return;
        now().forFinish = false;
        m_path = path;
        calls << "path";
        savedPath = savedGlowPath = lastError = QString();
        fresh();
    }
    void setMode(const QString &mode)
    {
        now().mode = mode;
        now().forFinish = false;
        calls << "mode " + mode;
        if (mode == "gentle") now().settings["shape"] = "curve";
        if (mode == "strong") now().settings["shape"] = "flexible";
        fresh();
    }
    Q_INVOKABLE void useAutomaticForFinish(bool on)
    {
        calls << QString("finish %1").arg(on);
        now().forFinish = on && now().mode == "off";
        fresh();
    }
    QString keptMode() const { return now().mode; }
    void fresh() { ++m_turn; emit changed(); }

    Q_INVOKABLE void set(const QString &key, const QVariant &value)
    {
        calls << QString("set %1 %2").arg(key, value.toString());
        now().settings[key] = value;
        now().byHand = true;
        if (key == "shape") now().forFinish = false;
        if (key == "shape") now().mode = value.toString() == "flexible" ? "strong" : "gentle";
        fresh();
    }
    Q_INVOKABLE void addPoint(double x, double y)
    {
        change("addPoint");
        now().marks.points << QVariantMap { { "id", ++m_id }, { "x", x }, { "y", y }, { "used", true }, { "own", true } };
        fresh();
    }
    Q_INVOKABLE void movePoint(int id, double x, double y)
    {
        change("movePoint");
        for (QVariant &one : now().marks.points) {
            QVariantMap point = one.toMap();
            if (point["id"].toInt() == id) { point["x"] = x; point["y"] = y; point["own"] = true; one = point; }
        }
        fresh();
    }
    Q_INVOKABLE void removePoint(int id) { change("removePoint"); drop(now().marks.points, id); fresh(); }
    Q_INVOKABLE void placeAgain() { change("placeAgain"); now().marks.points = automatic(); fresh(); }
    Q_INVOKABLE void addCircle(double x, double y, double r)
    {
        change("addCircle");
        now().marks.areas << QVariantMap { { "id", ++m_id }, { "kind", "circle" }, { "x", x }, { "y", y }, { "r", r }, { "own", true } };
        fresh();
    }
    Q_INVOKABLE void addOutline(const QVariantList &line)
    {
        change("addOutline");
        double x = 0, y = 0;
        for (const QVariant &one : line) { x += one.toMap()["x"].toDouble() / line.size(); y += one.toMap()["y"].toDouble() / line.size(); }
        now().marks.areas << QVariantMap { { "id", ++m_id }, { "kind", "free" }, { "x", x }, { "y", y }, { "r", 0.1 }, { "outline", line }, { "own", true } };
        fresh();
    }
    Q_INVOKABLE void moveArea(int id, double dx, double dy)
    {
        change("moveArea");
        eachArea(id, [&](QVariantMap &area) {
            area["x"] = area["x"].toDouble() + dx;
            area["y"] = area["y"].toDouble() + dy;
            QVariantList line;
            for (const QVariant &one : area["outline"].toList()) line << QVariantMap { { "x", one.toMap()["x"].toDouble() + dx }, { "y", one.toMap()["y"].toDouble() + dy } };
            if (!line.isEmpty()) area["outline"] = line;
        });
    }
    Q_INVOKABLE void resizeArea(int id, double r)
    {
        change("resizeArea");
        eachArea(id, [&](QVariantMap &area) {
            const double by = r / area["r"].toDouble(), x = area["x"].toDouble(), y = area["y"].toDouble();
            area["r"] = r;
            QVariantList line;
            for (const QVariant &one : area["outline"].toList())
                line << QVariantMap { { "x", x + (one.toMap()["x"].toDouble() - x) * by }, { "y", y + (one.toMap()["y"].toDouble() - y) * by } };
            if (!line.isEmpty()) area["outline"] = line;
        });
    }
    Q_INVOKABLE void removeArea(int id) { change("removeArea"); drop(now().marks.areas, id); fresh(); }
    Q_INVOKABLE void undo() { calls << "undo"; now().redo << now().marks; now().marks = now().undo.takeLast(); fresh(); }
    Q_INVOKABLE void redo() { calls << "redo"; now().undo << now().marks; now().marks = now().redo.takeLast(); fresh(); }
    Q_INVOKABLE void copySettings() { calls << "copySettings"; m_copied = now().settings; emit changed(); }
    Q_INVOKABLE void useCopied() { calls << "useCopied"; now().settings = m_copied; fresh(); }
    Q_INVOKABLE void reset() { calls << "reset"; m_kept.remove(m_path); now().mode = "auto"; fresh(); }
    Q_INVOKABLE QString chooseFolder() { calls << "chooseFolder"; return folder; }
    Q_INVOKABLE void save(bool alsoGlow, const QString &folder) { calls << QString("save %1 '%2'").arg(alsoGlow).arg(folder); saving = true; emit changed(); }
    Q_INVOKABLE void cancelSave() { calls << "cancelSave"; saving = false; emit changed(); }
    Q_INVOKABLE void clearSaved() { savedPath = savedGlowPath = lastError = QString(); emit changed(); }

signals:
    void changed();

private:
    static Kept usual()
    {
        Kept kept;
        kept.settings = { { "count", 0.5 }, { "tolerance", 0.4 }, { "shape", "curve" }, { "smoothness", 0.7 }, { "amount", 1.0 }, { "divide", false }, { "sameShape", false } };
        kept.marks.points = automatic();
        kept.marks.areas << QVariantMap { { "id", 1 }, { "kind", "circle" }, { "x", 0.5 }, { "y", 0.5 }, { "r", 0.13 }, { "own", false } };
        return kept;
    }
    static QVariantList automatic()
    {
        QVariantList points;
        for (int y = 0; y < 5; ++y)
            for (int x = 0; x < 7; ++x) {
                const double px = 0.07 + x * 0.143, py = 0.1 + y * 0.2;
                if (qAbs(px - 0.5) < 0.17 && qAbs(py - 0.5) < 0.24) continue;
                points << QVariantMap { { "id", 100 + y * 7 + x }, { "x", px }, { "y", py }, { "used", (x * 3 + y) % 8 != 5 }, { "own", false } };
            }
        return points;
    }
    Kept &now() const { return m_kept.contains(m_path) ? m_kept[m_path] : *m_kept.insert(m_path, usual()); }
    void change(const QString &what) { calls << what; now().undo << now().marks; now().redo.clear(); now().byHand = true; }
    static void drop(QVariantList &list, int id) { list.removeIf([id](const QVariant &one) { return one.toMap()["id"].toInt() == id; }); }
    template <typename Work> void eachArea(int id, Work work)
    {
        for (QVariant &one : now().marks.areas) {
            QVariantMap area = one.toMap();
            if (area["id"].toInt() == id) { work(area); one = area; }
        }
        fresh();
    }

    QString m_path;
    QVariantMap m_copied;
    mutable QHash<QString, Kept> m_kept;
    int m_turn = 0, m_id = 1000;
};

class GlowPictures : public FitsImageProvider
{
public:
    static inline QMutex lock;
    static inline QStringList asked;

    static QStringList list() { const QMutexLocker held(&lock); return asked; }
    static void clear() { const QMutexLocker held(&lock); asked.clear(); }

    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override
    {
        { const QMutexLocker held(&lock); asked << id; }
        QString look = id;
        const bool gone = id.contains("gl=1") || id.contains("gl=2") || id.contains("gl=3");
        if (gone) look.replace("_glow.fit", id.contains("gv=1") ? "_only.fit" : "_clean.fit");
        return FitsImageProvider::requestImage(look, size, wanted);
    }
};
