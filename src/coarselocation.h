#pragma once
#include <QString>

inline QString coarseCoordinate(double degrees)
{
    return QString::number(degrees, 'f', 2);
}
