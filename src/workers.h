#pragma once

#include <QThreadPool>

namespace Workers {

inline QThreadPool &jobs()
{
    static QThreadPool pool;
    static const bool ready = [] { pool.setMaxThreadCount(32); return true; }();
    Q_UNUSED(ready)
    return pool;
}

inline QThreadPool &pictures()
{
    static QThreadPool pool;
    static const bool ready = [] { pool.setMaxThreadCount(2); return true; }();
    Q_UNUSED(ready)
    return pool;
}

inline QThreadPool &photos()
{
    static QThreadPool pool;
    return pool;
}

inline QThreadPool &parts()
{
    static QThreadPool pool;
    return pool;
}

}
