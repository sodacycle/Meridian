#include "lightcurveview.h"
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <algorithm>
#include <cmath>

using namespace LightCurve;

LightCurveView::LightCurveView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &LightCurveView::lookChanged, this, [this] { pointAway(); arrange(); update(); });
}

void LightCurveView::setCurves(LightCurves *curves)
{
    if (m_curves == curves) return;
    if (m_curves) disconnect(m_curves, nullptr, this, nullptr);
    m_curves = curves;
    if (curves) {
        connect(curves, &LightCurves::changed, this, &LightCurveView::lookChanged);
        connect(curves, &QObject::destroyed, this, [this] { m_curves = nullptr; });
    }
    emit lookChanged();
}

void LightCurveView::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickPaintedItem::geometryChange(now, before);
    if (now.size() == before.size()) return;
    pointAway();
    arrange();
    update();
}

double LightCurveView::niceStep(double range, int most)
{
    if (!(range > 0.0) || most < 1) return 1.0;
    const double rough = range / most, ten = std::pow(10.0, std::floor(std::log10(rough)));
    for (const double step : { 1.0, 2.0, 5.0 })
        if (step * ten >= rough * 0.999999) return step * ten;
    return 10.0 * ten;
}

QColor LightCurveView::colour(int index) const
{
    return m_nightColors.isEmpty() ? m_ink : m_nightColors.at(index % m_nightColors.size());
}

double LightCurveView::y(double level) const
{
    return m_plot.top() + (level - m_top) / (m_bottom - m_top) * m_plot.height();
}

void LightCurveView::arrange()
{
    m_panels.clear();
    m_shown = m_curves ? m_curves->star(m_star) : nullptr;
    if (!m_shown || width() < 20 || height() < 20) return;

    QFont font = QGuiApplication::font();
    font.setPixelSize(m_textSize);
    const QFontMetricsF text(font);
    m_plot = m_compact ? QRectF(4, 4, width() - 8, height() - 8)
                       : QRectF(text.horizontalAdvance(QLocale().toString(-88.88, 'f', 2)) + 10, 8, 0, 0);
    if (!m_compact) {
        m_plot.setRight(width() - 10);
        m_plot.setBottom(height() - 2 * text.height() - 10);
    }
    if (m_plot.width() < 10 || m_plot.height() < 10) return;

    QList<double> levels;
    double total = 0.0;
    for (int i = 0; i < m_shown->nights.size(); ++i) {
        const LightCurves::Night &night = m_shown->nights.at(i);
        if (!m_night.isEmpty() && night.date != m_night) continue;
        Panel panel;
        panel.night = &night;
        panel.colour = i;
        double middleX = 0.0, middleY = 0.0;
        if (m_position) {
            QList<double> across, down;
            for (const Point &point : night.points)
                if (std::isfinite(point.x) && std::isfinite(point.y)) { across << point.x; down << point.y; }
            if (across.isEmpty()) continue;
            middleX = median(across);
            middleY = median(down);
        }
        for (Point point : night.points) {
            const bool weak = weakness(point, m_curves->limits()) != Weakness::None;
            if (weak && m_hideWeak) continue;
            if (m_position) {
                if (!std::isfinite(point.x) || !std::isfinite(point.y)) continue;
                point.magnitude = std::hypot(point.x - middleX, point.y - middleY);
            }
            panel.points << point;
            panel.weak << weak;
            if (!weak || m_position) levels << point.magnitude;
        }
        if (panel.points.isEmpty()) continue;
        panel.from = panel.points.first().jd;
        panel.to = panel.points.last().jd;
        total += panel.to - panel.from;
        m_panels << panel;
    }
    if (m_panels.isEmpty()) return;
    if (levels.isEmpty())
        for (const Panel &panel : std::as_const(m_panels))
            for (const Point &point : panel.points) levels << point.magnitude;

    std::sort(levels.begin(), levels.end());
    const qsizetype edge = levels.size() / 500;
    if (m_position) {
        m_top = std::max(levels.last() * 1.08, 2.0);
        m_bottom = 0.0;
    } else {
        const double bright = levels.at(edge), faint = levels.at(levels.size() - 1 - edge);
        const double middle = (bright + faint) / 2.0, half = std::max((faint - bright) * 0.56, 0.06);
        m_top = middle - half;
        m_bottom = middle + half;
    }

    const double gap = m_panels.size() > 1 ? std::min(18.0, m_plot.width() * 0.3 / (m_panels.size() - 1)) : 0.0;
    const double room = m_plot.width() - gap * (m_panels.size() - 1), share = 0.35 * room / m_panels.size();
    double left = m_plot.left();
    for (Panel &panel : m_panels) {
        const double part = total > 0.0 ? (panel.to - panel.from) / total : 1.0 / m_panels.size();
        panel.left = left;
        panel.right = left + share + part * room * 0.65;
        left = panel.right + gap;
    }
}

void LightCurveView::paint(QPainter *painter)
{
    if (m_panels.isEmpty()) return;
    painter->setRenderHint(QPainter::Antialiasing);
    QFont font = QGuiApplication::font();
    font.setPixelSize(m_textSize);
    painter->setFont(font);
    const QFontMetricsF text(font);

    if (!m_compact) {
        const double low = std::min(m_top, m_bottom), high = std::max(m_top, m_bottom);
        const double step = niceStep(high - low, std::max(3, int(m_plot.height() / (text.height() * 2.6))));
        const int places = step < 0.1 ? 2 : step < 1.0 ? 1 : 0;
        for (double level = std::ceil(low / step) * step; level <= high; level += step) {
            const double at = y(level);
            painter->setPen(QPen(m_lines, 1));
            painter->drawLine(QPointF(m_plot.left(), at), QPointF(m_plot.right(), at));
            painter->setPen(m_ink);
            painter->drawText(QRectF(0, at - text.height() / 2, m_plot.left() - 8, text.height()), Qt::AlignRight | Qt::AlignVCenter, QLocale().toString(level, 'f', places));
        }
        double free = 0.0;
        for (const Panel &panel : std::as_const(m_panels)) {
            const double hours = (panel.to - panel.from) * 24.0, wide = panel.right - panel.left;
            const double widest = text.horizontalAdvance(LightCurves::timeText(panel.to)) + 18;
            static const double steps[] = { 1.0 / 12, 1.0 / 6, 0.25, 0.5, 1, 2, 3, 6, 12 };
            double every = 24;
            for (const double one : steps)
                if (hours / one * widest <= wide) { every = one; break; }
            const qint64 stepMs = std::llround(every * 3600000.0);
            const qint64 first = LightCurves::msOf(panel.from), last = LightCurves::msOf(panel.to);
            for (qint64 ms = (first + stepMs - 1) / stepMs * stepMs; ms <= last; ms += stepMs) {
                const double jd = ms / 86400000.0 + 2440587.5, at = panel.x(jd);
                painter->setPen(QPen(m_lines, 1));
                painter->drawLine(QPointF(at, m_plot.bottom()), QPointF(at, m_plot.bottom() + 4));
                painter->setPen(m_ink);
                const QString label = LightCurves::timeText(jd);
                const double half = text.horizontalAdvance(label) / 2, centre = std::clamp(at, half, width() - half);
                painter->drawText(QRectF(centre - half - 2, m_plot.bottom() + 5, 2 * half + 4, text.height()), Qt::AlignCenter, label);
            }
            const QString date = LightCurves::dateText(panel.night->date, m_panels.size() == 1);
            const double half = text.horizontalAdvance(date) / 2, centre = std::clamp((panel.left + panel.right) / 2, half, width() - half);
            if (centre - half >= free) {
                painter->setPen(m_panels.size() > 1 ? colour(panel.colour) : m_ink);
                painter->drawText(QRectF(centre - half - 2, m_plot.bottom() + 7 + text.height(), 2 * half + 4, text.height()), Qt::AlignCenter, date);
                free = centre + half + 10;
            }
        }
    }

    painter->save();
    painter->setClipRect(m_plot.adjusted(-4, -4, 4, 4));
    for (const Panel &panel : std::as_const(m_panels)) {
        const QColor shade = colour(panel.colour);
        QList<Point> good;
        for (qsizetype i = 0; i < panel.points.size(); ++i)
            if (!panel.weak.at(i) || m_position) good << panel.points.at(i);
        const auto bar = [&](double at, double level, double error, double cap) {
            const double from = y(level - error), to = y(level + error);
            painter->drawLine(QPointF(at, from), QPointF(at, to));
            painter->drawLine(QPointF(at - cap, from), QPointF(at + cap, from));
            painter->drawLine(QPointF(at - cap, to), QPointF(at + cap, to));
        };
        const bool bars = m_errorBars && !m_position && !m_compact;
        if (!m_compact) {
            QSet<qint64> drawn;
            QColor soft = shade;
            soft.setAlphaF(m_minutes > 0 ? 0.42f : 0.85f);
            QColor faint = shade;
            faint.setAlphaF(0.35f);
            for (qsizetype i = 0; i < panel.points.size(); ++i) {
                const Point &point = panel.points.at(i);
                const QPointF at(panel.x(point.jd), y(point.magnitude));
                const bool weak = panel.weak.at(i);
                if (at.y() < m_plot.top() - 6 || at.y() > m_plot.bottom() + 6) continue;
                const qint64 cell = (std::llround(at.x() * 2) * 100000 + std::llround(at.y() * 2)) * 2 + (weak ? 1 : 0);
                if (drawn.contains(cell)) continue;
                drawn.insert(cell);
                if (bars && m_minutes <= 0 && std::isfinite(point.error)) {
                    painter->setPen(QPen(faint, 1));
                    bar(at.x(), point.magnitude, point.error, 2.0);
                }
                painter->setPen(weak ? QPen(shade, 1.2) : Qt::NoPen);
                painter->setBrush(weak ? Qt::NoBrush : QBrush(soft));
                painter->drawEllipse(at, weak ? 3.0 : 2.2, weak ? 3.0 : 2.2);
            }
        }
        if (m_minutes <= 0) continue;
        const QList<Average> line = averages(good, m_minutes);
        QPainterPath path;
        double before = 0.0;
        bool alone = true;
        for (const Average &average : line) {
            const QPointF at(panel.x(average.jd), y(average.magnitude));
            if (before == 0.0 || average.jd - before > 2.5 * m_minutes / 1440.0) {
                path.moveTo(at);
            } else {
                path.lineTo(at);
                alone = false;
            }
            before = average.jd;
        }
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(shade, m_compact ? 1.6 : 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPath(path);
        if (bars) {
            painter->setPen(QPen(shade, 1.2));
            for (const Average &average : line)
                if (average.error > 0.0) bar(panel.x(average.jd), average.magnitude, average.error, 3.0);
        }
        if (alone) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(shade);
            for (const Average &average : line) painter->drawEllipse(QPointF(panel.x(average.jd), y(average.magnitude)), 2.4, 2.4);
        }
    }
    painter->restore();
}

void LightCurveView::pointAt(double x, double y)
{
    double nearest = 14.0 * 14.0;
    const Point *found = nullptr;
    QPointF place;
    for (const Panel &panel : std::as_const(m_panels)) {
        if (x < panel.left - 14 || x > panel.right + 14) continue;
        for (const Point &point : panel.points) {
            const QPointF at(panel.x(point.jd), this->y(point.magnitude));
            const double apart = (at.x() - x) * (at.x() - x) + (at.y() - y) * (at.y() - y);
            if (apart < nearest && at.y() >= m_plot.top() - 4 && at.y() <= m_plot.bottom() + 4) { nearest = apart; found = &point; place = at; }
        }
    }
    if (!found) { pointAway(); return; }
    static const char *reasons[] = { "", "signal", "error", "unknown" };
    const QVariantMap now { { "x", place.x() }, { "y", place.y() }, { "time", LightCurves::timeText(found->jd) },
                            { "magnitude", QLocale().toString(found->magnitude, 'f', m_position ? 1 : 2) }, { "position", m_position },
                            { "error", std::isfinite(found->error) ? QLocale().toString(found->error, 'f', 2) : QString() },
                            { "weak", QString::fromLatin1(reasons[int(weakness(*found, m_curves ? m_curves->limits() : Limits()))]) } };
    if (now == m_pointed) return;
    m_pointed = now;
    emit pointedChanged();
}

void LightCurveView::pointAway()
{
    if (m_pointed.isEmpty()) return;
    m_pointed.clear();
    emit pointedChanged();
}

QPointF LightCurveView::placeOf(int night, int point) const
{
    if (night < 0 || night >= m_panels.size() || point < 0 || point >= m_panels.at(night).points.size()) return {};
    const Point &wanted = m_panels.at(night).points.at(point);
    return { m_panels.at(night).x(wanted.jd), y(wanted.magnitude) };
}

QImage LightCurveView::picture(const QSize &size, const QColor &background, const QColor &title) const
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(background);
    if (!m_shown || m_panels.isEmpty()) return image;
    const int big = std::max(12, size.height() / 28), edge = big;
    LightCurveView copy;
    copy.m_curves = m_curves;
    copy.m_star = m_star;
    copy.m_night = m_night;
    copy.m_minutes = m_minutes;
    copy.m_errorBars = m_errorBars;
    copy.m_hideWeak = m_hideWeak;
    copy.m_position = m_position;
    copy.m_ink = m_ink;
    copy.m_lines = m_lines;
    copy.m_nightColors = m_nightColors;
    copy.m_textSize = std::max(9, big * 2 / 3);
    const double head = big * 3.4;
    copy.setSize(QSizeF(size.width() - 2 * edge, size.height() - head - edge));
    copy.arrange();

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font = QGuiApplication::font();
    font.setPixelSize(big);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(title);
    painter.drawText(QRectF(edge, edge * 0.6, size.width() - 2 * edge, big * 1.5), Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(font).elidedText(m_shown->name, Qt::ElideRight, size.width() - 2 * edge));
    font.setPixelSize(copy.m_textSize);
    font.setWeight(QFont::Normal);
    painter.setFont(font);
    painter.setPen(m_ink);
    painter.drawText(QRectF(edge, edge * 0.6 + big * 1.5, size.width() - 2 * edge, big * 1.2), Qt::AlignLeft | Qt::AlignVCenter,
                     m_position ? tr("Distance from the usual place, in pixels") : tr("Brightness in magnitudes, brighter is up"));
    painter.translate(edge, head);
    copy.paint(&painter);
    return image;
}

QString LightCurveView::choosePicture(const QColor &background, const QColor &title)
{
    if (!m_curves || !m_shown) return {};
    const QString path = m_curves->askWhere(tr("Save the graph"), m_star, m_night, QStringLiteral(".png"), tr("PNG picture (*.png)"));
    if (path.isEmpty()) return {};
    const bool saved = !m_curves->onTelescope(path) && picture({ 1920, 1080 }, background, title).save(path, "PNG");
    return m_curves->savedText(saved, path);
}
