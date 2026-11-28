#include "Formatter.h"
#include <QStringList>
#include <QRegularExpression>

namespace {
QString formatCanPayload(const QString& hex, bool spaced, const QString& lineEnd)
{
    const int byteCount = hex.size() / 2;
    const bool multiFrame = byteCount > 7;
    QStringList lines;
    if (multiFrame)
        lines.append(QString("%1").arg(byteCount, 3, 16, QChar('0')).toUpper());

    int offset = 0;
    int frame = 0;
    while (offset < byteCount) {
        const int capacity = multiFrame && frame == 0 ? 6 : 7;
        const int end = qMin(byteCount, offset + capacity);
        QStringList bytes;
        while (offset < end) {
            bytes.append(hex.mid(offset * 2, 2));
            ++offset;
        }
        QString line = bytes.join(spaced ? " " : "");
        if (multiFrame) {
            const QString prefix = QString::number(frame % 16, 16).toUpper() + ":";
            line = prefix + (spaced ? " " : "") + line;
        }
        lines.append(line);
        ++frame;
    }
    return lines.join(lineEnd);
}
}


QByteArray Formatter::formatResponse(
    const QString &engineResponce,
    const QString &request,
    const ElmConfig &config)
{
    QString result = "";

    /// AT L1 / AT L0.
    /// Включёл ли перенос строки или нет
    QString lineEnd = config.linefeedsEnabled ? "\r\n" : "\r";

    /// проверка на эхо, если есть то возвращаем полную
    /// строку запроса (requets) + сам наш формированный ответ ниже
    if (config.echoEnabled && !request.isEmpty())
    {
        result = request + lineEnd;
    }

    /// если есть пробелы и запрос от нашей ситсемы не пуст
    /// идёт проверка на hex строку ( то есть ответ закодированной цифры )
    // OBD handlers return hex payloads. AT replies and status messages are text.
    static const QRegularExpression bytePairs("^(?:[0-9A-F]{2})+$");
    if (!request.startsWith("AT") && bytePairs.match(engineResponce).hasMatch())
    {
        result += formatCanPayload(engineResponce, config.spacesEnabled, lineEnd);
    }
    else
    {
        QString text = engineResponce;
        if (!config.spacesEnabled)
            text.remove(' ');
        result += text;
    }
    result += lineEnd;

    if (config.appendPrompt)
    {
        if (!result.endsWith("\r\n"))
        {
            if (result.endsWith("\r"))
            {
                result += "\n";
            }
            else
            {
                result += "\r\n";
            }
        }
        result += ">";
    }

    return result.toUtf8();
}
