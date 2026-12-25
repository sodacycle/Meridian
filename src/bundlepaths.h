#pragma once

#include <QByteArray>
#include <QByteArrayList>
#include <QtGlobal>

namespace BundlePaths {

inline QByteArray without(const QByteArray &paths, const QByteArray &folder)
{
    QByteArrayList kept;
    for (const QByteArray &path : paths.split(':')) {
        if (!path.isEmpty() && path != folder && !path.startsWith(folder + '/')) kept << path;
    }
    return kept.join(':');
}

inline void hideFromOtherPrograms()
{
    const QByteArray folder = qgetenv("MERIDIAN_BUNDLE");
    if (folder.isEmpty()) return;

    for (const char *name : { "LD_LIBRARY_PATH", "QT_PLUGIN_PATH", "QML_IMPORT_PATH", "XDG_DATA_DIRS" }) {
        const QByteArray kept = without(qgetenv(name), folder);
        if (kept.isEmpty()) qunsetenv(name);
        else qputenv(name, kept);
    }
    if (qEnvironmentVariableIsSet("MERIDIAN_THEME")) qunsetenv("QT_QPA_PLATFORMTHEME");
    for (const char *name : { "QT_QPA_PLATFORM_PLUGIN_PATH", "QT_QPA_PLATFORM", "MERIDIAN_THEME", "MERIDIAN_BUNDLE" })
        qunsetenv(name);
}

}
