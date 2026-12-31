#pragma once
#include "skyglow.h"

#include <QByteArray>
#include <QString>
#include <memory>
#include <optional>

namespace SkyGlowStore {

struct Kept {
    std::shared_ptr<const SkyGlow::Cells> cells;
    QByteArray signature;
    std::shared_ptr<const SkyGlow::Glow> glow;
};

constexpr qint64 kMost = 60LL * 1024 * 1024;

QString resultsFolder();
QString settingsFolder();

std::optional<Kept> find(const QString &photo);
bool keep(const QString &photo, const Kept &kept, qint64 most = kMost);

std::optional<SkyGlow::Settings> settings(const QString &photo);
bool keepSettings(const QString &photo, const SkyGlow::Settings &settings);
void dropSettings(const QString &photo);

}
