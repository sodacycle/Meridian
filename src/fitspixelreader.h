#ifndef FITSPIXELREADER_H
#define FITSPIXELREADER_H

#include <QString>
#include <vector>

struct FitsPixelData {
    bool   valid = false;
    int    width  = 0;
    int    height = 0;
    std::vector<float> pixels;
    QString bayerPattern;
};

struct FitsColorData {
    bool   valid = false;
    int    width  = 0;
    int    height = 0;
    int    channels = 1;            // 1 = mono, 3 = RGB
    QString bayerPattern;
    std::vector<float> luma;        // width*height, used for alignment
    double redX = 0, redY = 0, blueX = 0, blueY = 0;
    std::vector<float> r, g, b;     // width*height each; r holds the plane when channels == 1
};

class FitsPixelReader
{
public:
    static FitsPixelData read(const QString &filePath);
    static qint64 freeMemory();
    static bool tooBig(const QString &filePath);
    static int whole(double value);
    static int bytesIn(int bitpix);
    static qint64 dataSize(int width, int height, qint64 planes, int bytesEach);
    static FitsColorData readColor(const QString &filePath, bool wantColor, bool fullRes = false);
};

#endif
