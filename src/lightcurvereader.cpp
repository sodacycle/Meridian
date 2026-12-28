#include "lightcurvereader.h"
#include <QFile>
#include <QHash>
#include <QStringDecoder>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace LightCurve {

namespace {

constexpr qint64 kLargest = 64 * 1024 * 1024;
constexpr int    kStarsInPhoto = 8;
constexpr double kSmallestChange = 0.05;
constexpr int    kMinutes = 5;
constexpr int    kPointsForAverage = 3;
constexpr int    kEnoughToSmooth = 6;

QString plain(const QString &heading)
{
    QString out;
    for (const QChar c : heading)
        if (c.isLetterOrNumber()) out += c.toLower();
    return out;
}

bool nextRecord(const QString &text, qsizetype &at, QChar separator, QStringList &fields)
{
    fields.clear();
    if (at >= text.size()) return false;
    QString field;
    bool quoted = false;
    for (; at < text.size(); ++at) {
        const QChar c = text.at(at);
        if (quoted) {
            if (c != '"') field += c;
            else if (at + 1 < text.size() && text.at(at + 1) == '"') { field += c; ++at; }
            else quoted = false;
        } else if (c == '"' && field.trimmed().isEmpty()) {
            field.clear();
            quoted = true;
        } else if (c == separator) {
            fields << field;
            field.clear();
        } else if (c == '\n' || c == '\r') {
            if (c == '\r' && at + 1 < text.size() && text.at(at + 1) == '\n') ++at;
            ++at;
            break;
        } else {
            field += c;
        }
    }
    fields << field;
    return true;
}

double number(QString text, bool commaDecimals)
{
    text = text.trimmed();
    if (text.endsWith('s', Qt::CaseInsensitive)) text.chop(1);
    if (commaDecimals) text.replace(',', '.');
    bool ok = false;
    const double value = text.toDouble(&ok);
    return ok && std::isfinite(value) ? value : kUnknown;
}

double angle(QString text, bool hours, bool commaDecimals)
{
    text = text.trimmed();
    if (const double plainNumber = number(text, commaDecimals); std::isfinite(plainNumber)) return plainNumber;
    const bool south = text.startsWith('-') || text.startsWith(QChar(0x2212));
    QStringList parts;
    QString part;
    for (const QChar c : std::as_const(text)) {
        if (c.isDigit() || c == '.') part += c;
        else if (!part.isEmpty()) { parts << part; part.clear(); }
    }
    if (!part.isEmpty()) parts << part;
    if (parts.size() < 2 || parts.size() > 3) return kUnknown;
    const double value = parts.at(0).toDouble() + parts.at(1).toDouble() / 60.0 + (parts.size() > 2 ? parts.at(2).toDouble() / 3600.0 : 0.0);
    return (south ? -value : value) * (hours ? 15.0 : 1.0);
}

bool says(const QString &text)
{
    const QString word = text.trimmed().toLower();
    return word == QLatin1String("true") || word == QLatin1String("yes") || word == QLatin1String("1");
}

QChar separatorOf(const QString &text)
{
    int commas = 0, semicolons = 0, tabs = 0;
    bool quoted = false;
    for (const QChar c : text) {
        if (c == '"') quoted = !quoted;
        else if (quoted) continue;
        else if (c == '\n' || c == '\r') break;
        else if (c == ',') ++commas;
        else if (c == ';') ++semicolons;
        else if (c == '\t') ++tabs;
    }
    return semicolons > commas && semicolons >= tabs ? QChar(';') : tabs > commas ? QChar('\t') : QChar(',');
}

QString decoded(const QByteArray &bytes)
{
    if (const auto known = QStringConverter::encodingForData(bytes)) {
        QStringDecoder decoder(*known);
        const QString text = decoder(bytes);
        return text.startsWith(QChar(0xfeff)) ? text.mid(1) : text;
    }
    return QString::fromUtf8(bytes);
}

double scatter(const QList<Point> &points)
{
    QList<double> steps;
    for (qsizetype i = 1; i < points.size(); ++i) steps << std::abs(points.at(i).magnitude - points.at(i - 1).magnitude);
    return steps.isEmpty() ? 0.0 : median(steps) * 1.4826 / std::sqrt(2.0);
}

}

double median(QList<double> values)
{
    if (values.isEmpty()) return kUnknown;
    const auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    if (values.size() % 2) return *middle;
    return (*middle + *std::max_element(values.begin(), middle)) / 2.0;
}

Contents read(const QString &path, const QAtomicInt *stop)
{
    QFile file(path);
    Contents out;
    if (!file.open(QIODevice::ReadOnly)) {
        out.kind = Contents::Kind::Unreadable;
        return out;
    }
    const QByteArray start = file.peek(4096);
    if (!decoded(start).contains(QLatin1String("Mag(obs)"), Qt::CaseInsensitive)) return out;
    if (file.size() > kLargest) {
        out.kind = Contents::Kind::TooBig;
        return out;
    }
    const QByteArray text = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        out.kind = Contents::Kind::Unreadable;
        return out;
    }
    return parse(text, stop);
}

Contents parse(const QByteArray &bytes, const QAtomicInt *stop)
{
    Contents out;
    const QString text = decoded(bytes);
    const QChar separator = separatorOf(text);
    const bool commaDecimals = separator != ',';
    qsizetype at = 0;
    QStringList fields;
    if (!nextRecord(text, at, separator, fields)) return out;

    QHash<QString, int> columns;
    for (int i = 0; i < fields.size(); ++i)
        if (const QString name = plain(fields.at(i)); !columns.contains(name)) columns.insert(name, i);
    const auto column = [&](const char *name) { return columns.value(QString::fromLatin1(name), -1); };
    const int magnitude = column("magobs"), jd = column("expstartjd"), mjd = column("expstartmjd");
    if (magnitude < 0 || (jd < 0 && mjd < 0 && column("expstart") < 0)) return out;
    const int name = column("name"), type = column("type"), ra = column("ra"), dec = column("dec"), error = column("magerr"),
              x = column("xaxis"), y = column("yaxis"), signal = column("snr"), variable = column("isvariable");
    const qsizetype width = fields.size();

    out.kind = Contents::Kind::Log;
    QHash<qint64, int> together;
    int line = 0;
    while (nextRecord(text, at, separator, fields)) {
        if (stop && ++line % 1024 == 0 && stop->loadRelaxed()) break;
        if (fields.size() == 1 && fields.first().trimmed().isEmpty()) continue;
        if (fields.size() < width) { ++out.unusable; continue; }
        const auto value = [&](int index) { return index < 0 ? kUnknown : number(fields.at(index), commaDecimals); };
        Row row;
        row.point.jd = value(jd);
        if (!std::isfinite(row.point.jd)) row.point.jd = value(mjd) + 2400000.5;
        row.point.magnitude = value(magnitude);
        if (!(row.point.jd > 2440000.0 && row.point.jd < 2500000.0) || !(row.point.magnitude > -5.0 && row.point.magnitude < 30.0)) {
            ++out.unusable;
            continue;
        }
        if (++together[std::llround(row.point.jd * 864000.0)] > kStarsInPhoto) {
            out.rows.clear();
            out.unusable = 0;
            out.kind = Contents::Kind::WholePhoto;
            return out;
        }
        row.point.error = value(error);
        if (row.point.error < 0.0) row.point.error = kUnknown;
        row.point.signal = value(signal);
        if (row.point.signal < 0.0) row.point.signal = kUnknown;
        row.point.x = value(x);
        row.point.y = value(y);
        if (ra >= 0) row.ra = angle(fields.at(ra), true, commaDecimals);
        if (dec >= 0) row.dec = angle(fields.at(dec), false, commaDecimals);
        if (name >= 0) row.name = fields.at(name).simplified().left(120);
        if (row.name == QLatin1String("/")) row.name.clear();
        if (type >= 0) row.reference = fields.at(type).trimmed().startsWith(QLatin1String("reference"), Qt::CaseInsensitive);
        if (variable >= 0) row.variable = says(fields.at(variable));
        out.rows << row;
    }
    if (together.size() == 1 && out.rows.size() > 1) {
        out.rows.clear();
        out.kind = Contents::Kind::WholePhoto;
    }
    return out;
}

Weakness weakness(const Point &point, const Limits &limits)
{
    if (std::isfinite(point.signal) && point.signal < limits.signal) return Weakness::LowSignal;
    if (std::isfinite(point.error) && point.error > limits.error) return Weakness::LargeError;
    if (!std::isfinite(point.signal) && !std::isfinite(point.error)) return Weakness::NothingKnown;
    return Weakness::None;
}

QList<Average> averages(const QList<Point> &points, int minutes)
{
    QList<Average> out;
    if (minutes <= 0) return out;
    const double perDay = 1440.0 / minutes;
    qsizetype from = 0;
    while (from < points.size()) {
        const double bin = std::floor(points.at(from).jd * perDay);
        qsizetype to = from;
        QList<double> values;
        double times = 0.0;
        while (to < points.size() && std::floor(points.at(to).jd * perDay) == bin) {
            values << points.at(to).magnitude;
            times += points.at(to).jd - points.at(from).jd;
            ++to;
        }
        Average average;
        average.count = int(values.size());
        average.jd = points.at(from).jd + times / average.count;
        average.magnitude = median(values);
        if (values.size() > 1) {
            QList<double> apart;
            for (const double v : std::as_const(values)) apart << std::abs(v - average.magnitude);
            average.error = median(apart) * 1.4826 * 1.2533 / std::sqrt(double(values.size()));
        }
        out << average;
        from = to;
    }
    return out;
}

Verdict judge(const QList<Point> &night, const Limits &limits)
{
    Verdict verdict;
    QList<Point> good;
    QList<double> errors;
    for (const Point &point : night) {
        if (weakness(point, limits) != Weakness::None) continue;
        good << point;
        if (std::isfinite(point.error)) errors << point.error;
    }
    QList<double> level;
    for (const Average &average : averages(good, kMinutes))
        if (average.count >= kPointsForAverage) level << average.magnitude;
    if (level.size() < 3) return verdict;

    verdict.noise = std::max(scatter(good), errors.isEmpty() ? 0.0 : median(errors));
    const double needed = std::max(kSmallestChange, 3.0 * verdict.noise);

    QList<double> smooth = level;
    if (level.size() >= kEnoughToSmooth) {
        for (qsizetype i = 1; i + 1 < level.size(); ++i) smooth[i] = median({ level.at(i - 1), level.at(i), level.at(i + 1) });
        const auto end = [](double outer, double next, double inner) { return median({ outer, next, 3.0 * next - 2.0 * inner }); };
        const qsizetype last = smooth.size() - 1;
        smooth.first() = end(level.first(), smooth.at(1), smooth.at(2));
        smooth.last() = end(level.last(), smooth.at(last - 1), smooth.at(last - 2));
    }

    QList<double> turns { smooth.first() };
    double low = smooth.first(), high = smooth.first();
    int heading = 0;
    for (const double now : std::as_const(smooth)) {
        low = std::min(low, now);
        high = std::max(high, now);
        if (heading == 0) {
            if (now - low > needed) { turns = { low }; heading = 1; high = now; }
            else if (high - now > needed) { turns = { high }; heading = -1; low = now; }
        } else if (heading > 0 && high - now > needed) {
            turns << high;
            heading = -1;
            low = now;
        } else if (heading < 0 && now - low > needed) {
            turns << low;
            heading = 1;
            high = now;
        }
    }
    if (heading == 0) {
        verdict.shape = Verdict::Shape::Steady;
        return verdict;
    }
    turns << (heading > 0 ? high : low);
    const bool startsFainter = turns.at(1) > turns.at(0);
    if (turns.size() == 2) {
        verdict.shape = startsFainter ? Verdict::Shape::Fainter : Verdict::Shape::Brighter;
        verdict.size = std::abs(turns.at(1) - turns.at(0));
    } else if (turns.size() == 3) {
        verdict.shape = startsFainter ? Verdict::Shape::Dip : Verdict::Shape::Peak;
        verdict.size = std::abs(turns.at(1) - (turns.at(0) + turns.at(2)) / 2.0);
    } else {
        verdict.shape = Verdict::Shape::UpAndDown;
        const auto [least, most] = std::minmax_element(turns.cbegin(), turns.cend());
        verdict.size = *most - *least;
    }
    return verdict;
}

}
