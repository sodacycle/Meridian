#ifndef FITSIMAGEPROVIDER_H
#define FITSIMAGEPROVIDER_H

#include <QQuickImageProvider>
#include <QImage>
#include "picturemaker.h"

class FitsImageProvider : public QQuickImageProvider
{
public:
    FitsImageProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    static QImage plain(const QString &path, const PictureMaker::Look &look);
};

#endif
