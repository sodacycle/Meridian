#include "exportservice.h"

#include <QCoreApplication>
#include <QFileDialog>
#include <QHash>
#include <QLocale>
#include <QSaveFile>
#include <QTextStream>
#include <QDateTime>

ExportService::ExportService(QObject *parent) : QObject(parent) {}

void ExportService::setSummary(const QStringList &columns, const QVariantList &targets, const QVariantList &photos)
{
    m_columns = columns;
    m_photos  = photos;
    m_targets = targets;
    emit dataChanged();
}

static bool startsFormula(const QString &value)
{
    if (value.isEmpty())
        return false;
    const QChar c = value.at(0);
    if (c == '=' || c == '+' || c == '@' || c == '\t' || c == '\r')
        return true;
    if (c == '-')
        return value.size() < 2 || !(value.at(1).isDigit() || value.at(1) == '.');
    return false;
}

static QString csvField(const QString &value)
{
    QString field = startsFormula(value) ? QStringLiteral("'") + value : value;
    if (field.contains(',') || field.contains('"') || field.contains('\n') || field.contains('\r')) {
        QString escaped = field;
        escaped.replace('"', "\"\"");
        return '"' + escaped + '"';
    }
    return field;
}

QString ExportService::csvRow(const QStringList &fields)
{
    QStringList out;
    out.reserve(fields.size());
    for (const QString &f : fields)
        out.append(csvField(f));
    return out.join(',') + '\n';
}

static QString htmlEscape(const QString &value)
{
    QString v = value;
    v.replace('&', "&amp;");
    v.replace('<', "&lt;");
    v.replace('>', "&gt;");
    return v;
}

static const QStringList kTargetColumns = {
    "Target", "FITS Count", "Files With Exposure", "Total Integration Time"
};

static const QStringList kReportHistoryColumns = {
    "Frame Type", "File", "Target", "Start Time UTC", "Filter Used",
    "Exposure Time s", "Number of Subs", "Camera Model", "Telescope", "Rejected"
};

QString ExportService::writeFile(const QString &path, const QString &contents)
{
    if (path.isEmpty())
        return QString();

    const bool written = writeText(path, contents);
    emit exportFinished(written, path);
    return written ? path : QString();
}

bool ExportService::writeText(const QString &path, const QString &contents)
{
    QSaveFile file(path);
    file.setDirectWriteFallback(true);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
#ifdef Q_OS_WIN
    out.setGenerateByteOrderMark(path.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive));
#endif
    out << contents;
    out.flush();
    return out.status() == QTextStream::Ok && file.commit();
}

QString ExportService::exportTargetSummaryCsv()
{
    const QString path = QFileDialog::getSaveFileName(
        nullptr, tr("Export Target Summary (CSV)"), "meridian-target-summary.csv",
        tr("CSV files (*.csv)"));
    if (path.isEmpty())
        return QString();

    QString csv = csvRow(kTargetColumns);
    for (const QVariant &v : m_targets) {
        const QVariantMap row = v.toMap();
        QStringList fields;
        for (const QString &col : kTargetColumns)
            fields.append(row.value(col).toString());
        csv += csvRow(fields);
    }
    return writeFile(path, csv);
}

QString ExportService::exportSessionHistoryCsv(const QVariantList &metadata)
{
    const QString path = QFileDialog::getSaveFileName(
        nullptr, tr("Export Session History (CSV)"), "meridian-session-history.csv",
        tr("CSV files (*.csv)"));
    if (path.isEmpty())
        return QString();

    QString csv = csvRow(m_columns);
    for (const QVariant &v : metadata) {
        const QVariantMap row = v.toMap();
        QStringList fields;
        for (const QString &col : m_columns)
            fields.append(row.value(col).toString());
        csv += csvRow(fields);
    }
    return writeFile(path, csv);
}

static QString heading(const QString &column)
{
    static const QHash<QString, std::pair<const char *, const char *>> plain {
        { "FITS Count", { "TargetSummaryView", "Photos" } },
        { "Total Integration Time", { "TargetSummaryView", "Total time" } },
        { "Rejected", { "BlinkPage", "Rejected" } }
    };
    const auto known = plain.constFind(column);
    if (known != plain.constEnd())
        return QCoreApplication::translate(known->first, known->second);
    if (column == QLatin1String("Files With Exposure"))
        return ExportService::tr("Photos with an exposure time");
    return QCoreApplication::translate("FileDetailsView", column.toUtf8().constData(), "column");
}

static QString htmlTable(const QStringList &columns, const QVariantList &rows)
{
    QString html = "<table>\n<thead><tr>";
    for (const QString &col : columns)
        html += "<th>" + htmlEscape(heading(col)) + "</th>";
    html += "</tr></thead>\n<tbody>\n";
    for (const QVariant &v : rows) {
        const QVariantMap row = v.toMap();
        const bool rejected = row.value("Rejected").toBool()
                              || row.value("Rejected").toString() == "true";
        html += rejected ? "<tr class=\"rejected\">" : "<tr>";
        for (const QString &col : columns)
            html += "<td>" + (col == QLatin1String("Rejected") ? (rejected ? QStringLiteral("✓") : QString())
                                                               : htmlEscape(row.value(col).toString())) + "</td>";
        html += "</tr>\n";
    }
    html += "</tbody>\n</table>\n";
    return html;
}

QString ExportService::exportReportHtml(const QVariantList &metadata)
{
    const QString path = QFileDialog::getSaveFileName(
        nullptr, tr("Export Report (HTML)"), "meridian-report.html",
        tr("HTML files (*.html *.htm)"));
    if (path.isEmpty())
        return QString();

    double totalIntegration = 0.0;
    for (const QVariant &v : m_targets)
        totalIntegration += v.toMap().value("Total Integration Time s").toDouble();

    const QString generated = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm");

    QString html;
    html += "<!DOCTYPE html>\n<html lang=\"" + QLocale().bcp47Name() + "\">\n<head>\n";
    html += "<meta charset=\"utf-8\">\n";
    html += "<title>" + htmlEscape(tr("Meridian Imaging Report")) + "</title>\n";
    html += "<style>\n"
            "  body { font-family: system-ui, sans-serif; margin: 32px; color: #1a1a1a; }\n"
            "  h1 { margin: 0 0 4px; font-size: 22px; }\n"
            "  .meta { color: #666; font-size: 13px; margin-bottom: 20px; }\n"
            "  h2 { font-size: 16px; margin: 28px 0 8px; border-bottom: 2px solid #ddd; padding-bottom: 4px; }\n"
            "  .stats { font-size: 13px; margin-bottom: 8px; }\n"
            "  table { border-collapse: collapse; width: 100%; font-size: 12px; }\n"
            "  th, td { border: 1px solid #ccc; padding: 4px 8px; text-align: left; }\n"
            "  th { background: #f0f0f0; }\n"
            "  tr:nth-child(even) td { background: #fafafa; }\n"
            "  tr.rejected td { color: #b00; text-decoration: line-through; }\n"
            "  @media print { body { margin: 0; } h2 { page-break-after: avoid; } tr { page-break-inside: avoid; } }\n"
            "</style>\n</head>\n<body>\n";

    html += "<h1>" + htmlEscape(tr("Meridian — Imaging Report")) + "</h1>\n";
    html += "<div class=\"meta\">" + htmlEscape(tr("Generated %1").arg(generated)) + "</div>\n";

    html += "<div class=\"stats\">"
            + htmlEscape(tr("%1 target(s) · %2 FITS file(s) · %3 h total integration")
                             .arg(m_targets.size()).arg(metadata.size())
                             .arg(totalIntegration / 3600.0, 0, 'f', 1))
            + "</div>\n";

    html += "<h2>" + htmlEscape(tr("Target Summary")) + "</h2>\n";
    html += htmlTable(kTargetColumns, m_targets);

    html += "<h2>" + htmlEscape(tr("Session History")) + "</h2>\n";
    html += htmlTable(kReportHistoryColumns, metadata);

    html += "</body>\n</html>\n";

    return writeFile(path, html);
}
