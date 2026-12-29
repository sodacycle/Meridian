#pragma once
#include <QString>

inline bool isPlace(double latitude, double longitude)
{
    return latitude >= -90.0 && latitude <= 90.0 && longitude >= -180.0 && longitude <= 180.0;
}

inline QString coarseCoordinate(double degrees)
{
    return QString::number(degrees, 'f', 2);
}
