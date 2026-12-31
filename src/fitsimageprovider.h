#ifndef FITSIMAGEPROVIDER_H
#define FITSIMAGEPROVIDER_H

#include <QQuickImageProvider>
#include <QImage>
#include <optional>
#include "picturemaker.h"
#include "skyglow.h"

class FitsImageProvider : public QQuickImageProvider
{
public:
    FitsImageProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    static QImage plain(const QString &path, const PictureMaker::Look &look);
    static std::optional<PictureMaker::Levels> levels(const QString &path, const PictureMaker::Look &look);
    static QImage plain(const SkyGlow::View &picture, bool topFirst, const QString &path, const PictureMaker::Look &look);
    static PictureMaker::Levels levels(const SkyGlow::View &picture, const PictureMaker::Look &look);
    static double suitedStretch(const QString &path);
};

#endif
