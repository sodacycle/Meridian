#include "tips.h"

#include <QCoreApplication>
#include <QColor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickWindow>

#include <algorithm>

namespace {

constexpr qreal Gap = 6;
constexpr qreal Edge = 6;
constexpr qreal Near = 140;

QString tipOf(const QQuickItem *item)
{
    return item->property("tip").toString();
}

bool isSolid(const QQuickItem *item)
{
    if (!tipOf(item).isEmpty()) return true;
    if (item->isEnabled() && (item->acceptedMouseButtons() != Qt::NoButton || item->acceptHoverEvents())) return true;
    if (!item->flags().testFlag(QQuickItem::ItemHasContents)) return false;
    if (item->inherits("QQuickText")) return !item->property("text").toString().isEmpty();
    if (item->inherits("QQuickRectangle"))
        return item->property("color").value<QColor>().alpha() > 0 || QQmlProperty::read(item, QStringLiteral("border.width")).toReal() > 0;
    return true;
}

QQuickItem *topAt(QQuickItem *item, const QPointF &scene)
{
    if (!item->isVisible() || item->opacity() <= 0 || item->property("keepClear").toString() == QLatin1String("outlined")) return nullptr;
    const bool inside = item->contains(item->mapFromScene(scene));
    if (item->clip() && !inside) return nullptr;

    QList<QQuickItem *> children = item->childItems();
    std::stable_sort(children.begin(), children.end(), [](const QQuickItem *a, const QQuickItem *b) { return a->z() < b->z(); });
    auto child = children.crbegin();
    for (; child != children.crend() && (*child)->z() >= 0; ++child)
        if (QQuickItem *found = topAt(*child, scene)) return found;
    if (inside && isSolid(item)) return item;
    for (; child != children.crend(); ++child)
        if (QQuickItem *found = topAt(*child, scene)) return found;
    return nullptr;
}

QString cutText(const QQuickItem *item, int depth, const QPointF *scene = nullptr)
{
    if (!item->isVisible()) return {};
    if (item->inherits("QQuickText") && item->property("truncated").toBool() && (!scene || item->contains(item->mapFromScene(*scene))))
        return item->property("text").toString();
    if (depth == 0) return {};
    for (const QQuickItem *child : item->childItems()) {
        const QString text = cutText(child, depth - 1, scene);
        if (!text.isEmpty()) return text;
    }
    return {};
}

QRectF shownPart(const QQuickItem *item)
{
    QRectF area = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    for (const QQuickItem *over = item->parentItem(); over; over = over->parentItem())
        if (over->clip()) area = area.intersected(over->mapRectToScene(QRectF(0, 0, over->width(), over->height())));
    return area.intersected(QRectF(QPointF(0, 0), QSizeF(item->window()->size())));
}

QQuickItem *listAround(QQuickItem *item)
{
    for (; item; item = item->parentItem()) {
        if (!item->inherits("QQuickPopupItem")) continue;
        const QObject *popup = item->parent();
        const bool list = popup && (popup->inherits("QQuickMenu") || (popup->parent() && popup->parent()->inherits("QQuickComboBox")));
        return list ? item : nullptr;
    }
    return nullptr;
}

}

Tips::Tips(QQmlEngine *engine, const QUrl &bubble, QObject *parent)
    : QObject(parent), m_engine(engine), m_source(bubble)
{
    m_delay.setSingleShot(true);
    m_delay.setInterval(Delay);
    m_watch.setInterval(150);
    connect(&m_delay, &QTimer::timeout, this, &Tips::show);
    connect(&m_watch, &QTimer::timeout, this, &Tips::look);
    qApp->installEventFilter(this);
}

Tips::Found Tips::of(QQuickItem *item, const QPointF *scene)
{
    QQuickItem *leaf = item;
    const QString own = item ? cutText(item, 0) : QString();
    for (; item; item = item->parentItem()) {
        const QString tip = tipOf(item);
        if (tip.isEmpty()) continue;
        QString cut = own;
        if (cut.isEmpty() && scene) cut = cutText(item, 6, scene);
        if (cut.isEmpty() && item->height() <= 80) cut = cutText(item, 6);
        return { item, cut.isEmpty() || tip.contains(cut) ? tip : cut + QLatin1Char('\n') + tip, cut };
    }
    if (!own.isEmpty()) return { leaf, own, own };
    return {};
}

Tips::Found Tips::at(QQuickWindow *window, const QPointF &place)
{
    QQuickItem *top = topAt(window->contentItem(), place);
    return top ? of(top, &place) : Found();
}

Tips::Found Tips::wanted(const Found &found) const
{
    if (m_on) return found;
    return found.cut.isEmpty() ? Found() : Found { found.item, found.cut, found.cut };
}

void Tips::setOn(bool on)
{
    if (m_on == on) return;
    m_on = on;
    hide();
}

Tips::Found Tips::now() const
{
    if (!m_window) return {};
    if (!m_keys) return wanted(at(m_window, m_pointer));
    return m_focused && m_focused->isVisible() ? wanted(of(m_focused)) : Found();
}

void Tips::wait(QQuickWindow *window, QQuickItem *item, bool keys)
{
    hide();
    m_window = window;
    m_target = item;
    m_keys = keys;
    if (item) m_delay.start();
}

void Tips::point(QQuickWindow *window, const QPointF &place)
{
    const Found found = wanted(at(window, place));
    m_pointer = place;
    if (m_quiet && found.item != m_quiet) m_quiet = nullptr;
    if (found.item == m_target && window == m_window && (m_shown || m_delay.isActive())) return;
    if (found.item && found.item == m_quiet) return;
    if (!found.item && m_keys) return;
    wait(window, found.item, false);
}

void Tips::follow(QQuickWindow *window)
{
    QQuickItem *item = window->activeFocusItem();
    while (item) {
        auto *current = item->property("currentItem").value<QQuickItem *>();
        if (!current || current == item) break;
        item = current;
    }
    const Found found = item ? wanted(of(item)) : Found();
    if (item == m_focused) return;
    m_focused = item;
    wait(window, found.item, true);
}

void Tips::show()
{
    const Found found = now();
    if (!found.item || found.item != m_target) {
        hide();
        return;
    }
    if (m_bubble && m_bubble->window() != m_window) delete m_bubble;
    if (!m_bubble) {
        QQmlComponent component(m_engine, m_source);
        m_bubble = qobject_cast<QQuickItem *>(component.create());
        if (!m_bubble) {
            qWarning("%s", qPrintable(component.errorString()));
            return;
        }
        QQmlEngine::setObjectOwnership(m_bubble, QQmlEngine::CppOwnership);
        m_bubble->setParent(m_window);
        m_bubble->setParentItem(m_window->contentItem());
    }
    m_text = found.text;
    m_shown = true;
    place();
    m_bubble->setVisible(true);
    m_watch.start();
}

void Tips::look()
{
    const Found found = now();
    if (!found.item || found.item != m_target) {
        hide();
        return;
    }
    if (found.text == m_text) return;
    m_text = found.text;
    place();
}

void Tips::hide()
{
    m_delay.stop();
    m_watch.stop();
    m_shown = false;
    m_target = nullptr;
    if (m_bubble) m_bubble->setVisible(false);
}

void Tips::place()
{
    fit(m_bubble, m_text, m_target, m_keys ? nullptr : &m_pointer);
}

void Tips::fit(QQuickItem *bubble, const QString &text, QQuickItem *item, const QPointF *pointer)
{
    const qreal room = item->window()->width() - 2 * Edge;
    bubble->setProperty("text", text);
    for (const qreal width : { room, qreal(240), qreal(170), room }) {
        bool clean = false;
        bubble->setProperty("room", std::min(room, width));
        bubble->setPosition(spot(item, { bubble->width(), bubble->height() }, pointer, &clean));
        if (clean) break;
    }
}

Tips::Clear Tips::clearOf(const QQuickWindow *window)
{
    Clear found;
    QList<const QQuickItem *> left { window->contentItem() };
    while (!left.isEmpty()) {
        const QQuickItem *one = left.takeLast();
        if (!one->isVisible()) continue;
        const QString keep = one->property("keepClear").toString();
        if (keep == QLatin1String("always")) found.always << shownPart(one);
        else if (!keep.isEmpty()) found.outlined << shownPart(one);
        for (const QQuickItem *child : one->childItems()) left << child;
    }
    return found;
}

QPointF Tips::spot(QQuickItem *item, const QSizeF &size, const QPointF *pointer, bool *clean)
{
    if (clean) *clean = true;
    const QSizeF room = item->window()->size();
    const QRectF target = shownPart(item);
    const QPointF from = pointer ? *pointer : target.center();

    const auto fits = [&](const QPointF &at) {
        const QRectF area(at, size);
        return area.left() >= 0 && area.top() >= 0 && area.right() <= room.width() && area.bottom() <= room.height();
    };
    const auto held = [&](QPointF at) {
        at.setX(std::clamp(at.x(), Edge, std::max(Edge, room.width() - size.width() - Edge)));
        at.setY(std::clamp(at.y(), Edge, std::max(Edge, room.height() - size.height() - Edge)));
        return at;
    };

    QList<QPointF> places;
    if (const QQuickItem *list = listAround(item)) {
        const QRectF around = shownPart(list);
        const qreal y = held({ 0, target.top() }).y();
        places << QPointF(around.right() + Gap, y) << QPointF(around.left() - Gap - size.width(), y);
    }
    const qreal x = held({ from.x() - size.width() / 2, 0 }).x();
    const qreal y = held({ 0, from.y() - size.height() / 2 }).y();
    if (!pointer || target.bottom() - from.y() < Near) places << QPointF(x, target.bottom() + Gap);
    if (!pointer || from.y() - target.top() < Near) places << QPointF(x, target.top() - Gap - size.height());
    if (!pointer || target.right() - from.x() < Near) places << QPointF(target.right() + Gap, y);
    if (!pointer || from.x() - target.left() < Near) places << QPointF(target.left() - Gap - size.width(), y);
    const QList<QPointF> beside { QPointF(x, from.y() + 22), QPointF(x, from.y() - 12 - size.height()) };
    if (pointer && target.height() >= Near) places << beside;

    const Clear clear = clearOf(item->window());
    QList<QRectF> taken = clear.always + clear.outlined;
    const auto free = [&](const QPointF &at) {
        const QRectF area(at, size);
        return fits(at) && std::none_of(taken.cbegin(), taken.cend(), [&](const QRectF &one) { return one.intersects(area); });
    };
    if (const auto good = std::find_if(places.cbegin(), places.cend(), free); good != places.cend()) return *good;

    taken = clear.always;
    for (const QRectF &one : clear.outlined)
        if (!one.contains(target)) taken << one;
    if (taken.size() < clear.always.size() + clear.outlined.size())
        if (const auto good = std::find_if(places.cbegin(), places.cend(), free); good != places.cend()) return *good;

    if (!taken.isEmpty()) {
        taken << (target.height() < Near ? target : QRectF(from - QPointF(12, 12), QSizeF(24, 24)));
        if (const QQuickItem *list = listAround(item)) taken << shownPart(list);
        QPointF best;
        qreal least = -1;
        for (qreal top = Edge; top + size.height() <= room.height() - Edge; top += 8)
            for (qreal left = Edge; left + size.width() <= room.width() - Edge; left += 8) {
                const qreal dx = left + size.width() / 2 - from.x(), dy = top + size.height() / 2 - from.y();
                const qreal far = dx * dx + dy * dy;
                if ((least < 0 || far < least) && free({ left, top })) {
                    least = far;
                    best = { left, top };
                }
            }
        if (least >= 0) return best;
    }
    if (clean) *clean = clear.always.isEmpty() && clear.outlined.isEmpty();
    if (pointer) places << beside;
    if (const auto good = std::find_if(places.cbegin(), places.cend(), fits); good != places.cend()) return *good;
    return held({ x, target.bottom() - size.height() - Gap });
}

bool Tips::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseMove:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::Wheel:
    case QEvent::Leave:
    case QEvent::KeyPress:
    case QEvent::ShortcutOverride:
    case QEvent::TouchBegin:
    case QEvent::WindowDeactivate:
    case QEvent::Hide:
        break;
    default:
        return false;
    }
    auto *window = qobject_cast<QQuickWindow *>(watched);
    if (!window) return false;

    if (event->type() == QEvent::MouseMove) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->deviceType() == QInputDevice::DeviceType::TouchScreen) return false;
        if (mouse->buttons() == Qt::NoButton) point(window, mouse->position());
        else hide();
    } else if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
        const Found found = at(window, static_cast<QMouseEvent *>(event)->position());
        hide();
        m_keys = false;
        m_quiet = found.item;
        m_focused = nullptr;
    } else if (event->type() == QEvent::ShortcutOverride) {
        if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) hide();
    } else if (event->type() == QEvent::KeyPress) {
        hide();
        if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) return false;
        QMetaObject::invokeMethod(this, [this, held = QPointer<QQuickWindow>(window)] { if (held) follow(held); }, Qt::QueuedConnection);
    } else if (window == m_window || event->type() == QEvent::Wheel || event->type() == QEvent::TouchBegin) {
        hide();
        if (event->type() == QEvent::WindowDeactivate) m_focused = nullptr;
    }
    return false;
}
