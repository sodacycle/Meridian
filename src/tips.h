#pragma once

#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QQuickItem>
#include <QTimer>
#include <QUrl>

class QQmlEngine;
class QQuickWindow;

class Tips : public QObject
{
    Q_OBJECT

public:
    struct Found {
        QQuickItem *item = nullptr;
        QString text;
        QString cut;
    };

    struct Clear {
        QList<QRectF> always;
        QList<QRectF> outlined;
    };

    static constexpr int Delay = 500;

    Tips(QQmlEngine *engine, const QUrl &bubble, QObject *parent = nullptr);

    static Found at(QQuickWindow *window, const QPointF &place);
    static Found of(QQuickItem *item, const QPointF *scene = nullptr);
    static Clear clearOf(const QQuickWindow *window);
    static QPointF spot(QQuickItem *item, const QSizeF &size, const QPointF *pointer = nullptr, bool *clean = nullptr);
    static void fit(QQuickItem *bubble, const QString &text, QQuickItem *item, const QPointF *pointer);

    bool isOn() const { return m_on; }
    void setOn(bool on);

    QQuickItem *bubble() const { return m_bubble; }
    QQuickItem *target() const { return m_shown ? m_target.data() : nullptr; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void point(QQuickWindow *window, const QPointF &place);
    void follow(QQuickWindow *window);
    void wait(QQuickWindow *window, QQuickItem *item, bool keys);
    void show();
    void look();
    void hide();
    void place();
    Found now() const;
    Found wanted(const Found &found) const;

    QQmlEngine *m_engine;
    QUrl m_source;
    QTimer m_delay;
    QTimer m_watch;
    QPointer<QQuickWindow> m_window;
    QPointer<QQuickItem> m_bubble;
    QPointer<QQuickItem> m_target;
    QPointer<QQuickItem> m_quiet;
    QPointer<QQuickItem> m_focused;
    QPointF m_pointer;
    QString m_text;
    bool m_on = true;
    bool m_keys = false;
    bool m_shown = false;
};
