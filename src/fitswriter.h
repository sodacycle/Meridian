#pragma once

#include <QByteArray>
#include <QString>
#include <functional>
#include <vector>

namespace FitsWriter {

using Check = std::function<void()>;

QByteArray fitsString(const QString &key, const QString &value);
QByteArray fitsNumber(const QString &key, double value);
bool writeFloatFits(const QString &path, int W, int H, int channels,
                    const std::vector<float> &pixels,
                    const QString &object, int stackCount, const QByteArray &photoCards,
                    const Check &check);

enum class Kind { NoGlow, Glow };
enum class Outcome { Saved, Stopped, OnTelescope, UnreadableOriginal, WrongSize, CannotWrite };

struct Picture {
    int width = 0, height = 0;
    std::vector<const std::vector<float> *> planes;
};

struct Result {
    Outcome outcome = Outcome::CannotWrite;
    QString path;
};

Result saveBeside(const QString &original, const Picture &picture, const QString &history, Kind kind = Kind::NoGlow,
                  const QString &telescope = {}, const QString &folder = {}, const std::function<bool()> &stopped = {});

}
