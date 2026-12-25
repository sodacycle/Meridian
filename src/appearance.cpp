#include "appearance.h"

#include <QApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QPalette>
#include <QQuickStyle>
#include <QQuickWindow>

void Appearance::apply(bool followDesktop)
{
    if (followDesktop)
        return;

    const QColor background("#0f1519");
    const QColor surface("#182127");
    const QColor surfaceHigh("#222d35");
    const QColor surfaceTop("#2c3942");
    const QColor line("#2f3c45");
    const QColor lineStrong("#6f818d");
    const QColor text("#eef2f4");
    const QColor textSoft("#b4c0c8");
    const QColor accent("#f2b85c");
    const QColor accentInk("#1b1406");

    QPalette p;
    p.setColor(QPalette::Window, background);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, surface);
    p.setColor(QPalette::AlternateBase, surfaceHigh);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, textSoft);
    p.setColor(QPalette::Button, surfaceTop);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, text);
    p.setColor(QPalette::ToolTipBase, surfaceTop);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Light, lineStrong);
    p.setColor(QPalette::Midlight, surfaceTop);
    p.setColor(QPalette::Mid, line);
    p.setColor(QPalette::Dark, background);
    p.setColor(QPalette::Shadow, Qt::black);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, accentInk);
    p.setColor(QPalette::Accent, accent);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::LinkVisited, accent);
    for (const auto role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
        p.setColor(QPalette::Disabled, role, lineStrong);
    p.setColor(QPalette::Disabled, QPalette::Highlight, surfaceTop);
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, lineStrong);
    QApplication::setPalette(p);

    QQuickStyle::setStyle(QStringLiteral("MeridianStyle"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Fusion"));
}

void Appearance::chooseRenderer()
{
#if defined(Q_OS_LINUX)
    if (qEnvironmentVariableIsSet("QT_QUICK_BACKEND") || qEnvironmentVariableIsSet("QSG_RHI_BACKEND")) return;

    QOffscreenSurface surface;
    surface.create();
    QOpenGLContext context;
    if (context.create() && context.makeCurrent(&surface)) {
        context.doneCurrent();
        return;
    }
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
#endif
}
