#pragma once
#include "lightcurves.h"
#include <QColor>
#include <QImage>
#include <QQuickPaintedItem>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class LightCurveView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(LightCurves *curves MEMBER m_curves WRITE setCurves NOTIFY lookChanged)
    Q_PROPERTY(QString star MEMBER m_star NOTIFY lookChanged)
    Q_PROPERTY(QString night MEMBER m_night NOTIFY lookChanged)
    Q_PROPERTY(int minutes MEMBER m_minutes NOTIFY lookChanged)
    Q_PROPERTY(bool errorBars MEMBER m_errorBars NOTIFY lookChanged)
    Q_PROPERTY(bool hideWeak MEMBER m_hideWeak NOTIFY lookChanged)
    Q_PROPERTY(bool position MEMBER m_position NOTIFY lookChanged)
    Q_PROPERTY(bool compact MEMBER m_compact NOTIFY lookChanged)
    Q_PROPERTY(int textSize MEMBER m_textSize NOTIFY lookChanged)
    Q_PROPERTY(QColor ink MEMBER m_ink NOTIFY lookChanged)
    Q_PROPERTY(QColor lines MEMBER m_lines NOTIFY lookChanged)
    Q_PROPERTY(QList<QColor> nightColors MEMBER m_nightColors NOTIFY lookChanged)
    Q_PROPERTY(QVariantMap pointed READ pointed NOTIFY pointedChanged)

public:
    explicit LightCurveView(QQuickItem *parent = nullptr);

    void paint(QPainter *painter) override;
    void setCurves(LightCurves *curves);
    QVariantMap pointed() const { return m_pointed; }

    Q_INVOKABLE void pointAt(double x, double y);
    Q_INVOKABLE void pointAway();
    Q_INVOKABLE QPointF placeOf(int night, int point) const;

    Q_INVOKABLE QString choosePicture(const QColor &background, const QColor &title);
    QImage picture(const QSize &size, const QColor &background, const QColor &title) const;

    static double niceStep(double range, int most);

signals:
    void lookChanged();
    void pointedChanged();

protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    struct Panel {
        const LightCurves::Night *night = nullptr;
        QList<LightCurve::Point> points;
        QList<bool> weak;
        int    colour = 0;
        double from = 0.0, to = 0.0;
        double left = 0.0, right = 0.0;
        double x(double jd) const { return to > from ? left + (jd - from) / (to - from) * (right - left) : (left + right) / 2.0; }
    };
    void arrange();
    double y(double level) const;
    QColor colour(int index) const;

    LightCurves *m_curves = nullptr;
    QSharedPointer<const LightCurves::Star> m_shown;
    QList<Panel> m_panels;
    QRectF  m_plot;
    double  m_top = 0.0, m_bottom = 1.0;
    QString m_star, m_night;
    int     m_minutes = 5;
    int     m_textSize = 13;
    bool    m_errorBars = false, m_hideWeak = false, m_position = false;
    bool    m_compact = false;
    QColor  m_ink = Qt::white, m_lines = Qt::darkGray;
    QList<QColor> m_nightColors;
    QVariantMap   m_pointed;
};
