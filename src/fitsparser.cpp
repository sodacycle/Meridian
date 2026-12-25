#include "fitsparser.h"
#include <QFile>
#include <QTextStream>

static bool containsEndCard(const QByteArray &block)
{
    for (qsizetype i = 0; i < block.size(); i += 80) {
        if (block.mid(i, 80).trimmed() == "END")
            return true;
    }
    return false;
}

static QString quotedText(const QString &raw)
{
    QString text;
    for (qsizetype i = 1; i < raw.size(); ++i) {
        if (raw[i] == '\'') {
            if (i + 1 < raw.size() && raw[i + 1] == '\'')
                ++i;
            else
                break;
        }
        text.append(raw[i]);
    }
    return text.trimmed();
}

QHash<QString, QVariant> FitsParser::parseHeader(const QString &filePath, bool *damaged)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return {};

    constexpr qint64 blockSize = 2880;
    constexpr qint64 maxHeaderSize = blockSize * 400;
    QByteArray headerData;
    qint64 offset = 0;

    while (offset < maxHeaderSize) {
        QByteArray block = file.read(blockSize);
        if (block.isEmpty()) break;
        if (offset == 0 && !block.startsWith("SIMPLE")) return {};
        headerData.append(block);
        offset += block.size();
        if (containsEndCard(block)) break;
    }

    if (damaged) *damaged = file.error() == QFileDevice::ReadError;
    file.close();

    QHash<QString, QVariant> header;
    for (int i = 0; i < headerData.size(); i += 80) {
        QByteArray card = headerData.mid(i, 80);
        if (card.trimmed().isEmpty()) continue;

        QString key = QString::fromLatin1(card.left(8)).trimmed();
        if (key == "END") break;
        if (key.isEmpty()) continue;

        QString rest = QString::fromLatin1(card.mid(8)).trimmed();

        if (rest.startsWith('=')) {
            QString valuePart = rest.mid(1);
            const bool quoted = valuePart.trimmed().startsWith('\'');
            if (!quoted) {
                int commentIndex = valuePart.indexOf('/');
                if (commentIndex != -1)
                    valuePart = valuePart.left(commentIndex);
            }
            valuePart = valuePart.trimmed();

            QVariant value;
            if (quoted) {
                value = quotedText(valuePart);
            } else if (valuePart == "T") {
                value = true;
            } else if (valuePart == "F") {
                value = false;
            } else {
                bool ok;
                if (valuePart.contains('.')) {
                    double d = valuePart.toDouble(&ok);
                    if (ok) value = d;
                } else {
                    int n = valuePart.toInt(&ok);
                    if (ok) value = n;
                }
                if (!ok && !valuePart.isEmpty())
                    value = valuePart;
            }

            if (value.isValid())
                header[key] = value;
        }
    }

    return header;
}
