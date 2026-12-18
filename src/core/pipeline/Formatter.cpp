#include "Formatter.h"
#include <QStringList>

namespace {

QString hexBytes(const QByteArray& bytes, bool spaced)
{
    return QString::fromLatin1(bytes.toHex(spaced ? ' ' : '\0')).toUpper();
}

/// SAE J1850 CRC-8 (полином 0x1D).
quint8 j1850Crc(const QByteArray& bytes)
{
    quint8 crc = 0xFF;
    for (char c : bytes) {
        crc ^= static_cast<quint8>(c);
        for (int i = 0; i < 8; ++i)
            crc = (crc & 0x80) ? quint8((crc << 1) ^ 0x1D) : quint8(crc << 1);
    }
    return crc ^ 0xFF;
}

/// Заголовок ответа на старых протоколах (с ATH1), байты перед данными.
QByteArray legacyHeader(int protocol, int address, int dataSize)
{
    QByteArray h;
    switch (protocol) {
    case 1:  h += char(0x41); h += char(0x6B); break;               // J1850 PWM
    case 2:
    case 3:  h += char(0x48); h += char(0x6B); break;               // J1850 VPW, ISO 9141-2
    default: h += static_cast<char>(0x80 | dataSize); h += char(0xF1); // KWP
    }
    h += static_cast<char>(address);
    return h;
}

QStringList legacyLines(const ObdMessage& msg, const EcuDef& ecu, int protocol, const ElmConfig& config)
{
    if (!config.headersEnabled)
        return {hexBytes(msg.bytes, config.spacesEnabled)};

    QByteArray frame = legacyHeader(protocol, ecu.address, msg.bytes.size()) + msg.bytes;
    quint8 check = 0;
    if (protocol <= 2) {
        check = j1850Crc(frame);
    } else {
        for (char c : frame)
            check += static_cast<quint8>(c);
    }
    frame += static_cast<char>(check);
    return {hexBytes(frame, config.spacesEnabled)};
}

QString canHeader(const EcuDef& ecu, int protocol, bool spaced)
{
    if (protocol == 7 || protocol == 9) {
        QByteArray id;
        id += char(0x18); id += char(0xDA); id += char(0xF1);
        id += static_cast<char>(ecu.address);
        return hexBytes(id, spaced);
    }
    return ecu.header;
}

/// CAN: без заголовков — как ELM327 с CAF1 (длина и "0:", "1:" для длинных);
/// с заголовками — сырые кадры ISO-TP: PCI-байт, первый кадр 10 LL, далее 21, 22...
QStringList canLines(const ObdMessage& msg, const EcuDef& ecu, int protocol, const ElmConfig& config)
{
    const bool spaced = config.spacesEnabled;
    const QByteArray& data = msg.bytes;
    const int size = data.size();
    QStringList lines;

    if (!config.headersEnabled) {
        if (size <= 7)
            return {hexBytes(data, spaced)};
        lines.append(QString("%1").arg(size, 3, 16, QChar('0')).toUpper());
        int offset = 0;
        for (int frame = 0; offset < size; ++frame) {
            const int take = frame == 0 ? 6 : 7;
            const QString prefix = QString::number(frame % 16, 16).toUpper() + ":";
            lines.append(prefix + (spaced ? " " : "") + hexBytes(data.mid(offset, take), spaced));
            offset += take;
        }
        return lines;
    }

    const QString header = canHeader(ecu, protocol, spaced) + (spaced ? " " : "");
    if (size <= 7) {
        const QByteArray frame = QByteArray(1, static_cast<char>(size)) + data;
        return {header + hexBytes(frame, spaced)};
    }

    QByteArray first;
    first += static_cast<char>(0x10 | ((size >> 8) & 0x0F));
    first += static_cast<char>(size & 0xFF);
    lines.append(header + hexBytes(first + data.left(6), spaced));
    int offset = 6;
    for (int seq = 1; offset < size; ++seq) {
        const QByteArray pci(1, static_cast<char>(0x20 | (seq & 0x0F)));
        lines.append(header + hexBytes(pci + data.mid(offset, 7), spaced));
        offset += 7;
    }
    return lines;
}

QByteArray wrap(const QStringList& lines, const QString& request, const ElmConfig& config)
{
    /// AT L1 / AT L0: перенос строки после \r
    const QString lineEnd = config.linefeedsEnabled ? "\r\n" : "\r";

    QString result;
    /// эхо: сначала повторяем запрос
    if (config.echoEnabled && !request.isEmpty())
        result = request + lineEnd;

    result += lines.join(lineEnd) + lineEnd;

    if (config.appendPrompt) {
        if (!result.endsWith("\r\n"))
            result += result.endsWith("\r") ? "\n" : "\r\n";
        result += ">";
    }
    return result.toUtf8();
}

}

QByteArray Formatter::formatResponse(
    const QString& text,
    const QString& request,
    const ElmConfig& config)
{
    return wrap({text}, request, config);
}

QByteArray Formatter::formatLines(
    const QStringList& lines,
    const QString& request,
    const ElmConfig& config)
{
    return wrap(lines, request, config);
}

QStringList Formatter::obdLines(const ObdReply& reply, const EcuState& state, const ElmConfig& config)
{
    if (reply.messages.isEmpty())
        return {reply.text};

    const int protocol = state.storedCodes.protocol();
    QStringList lines;
    for (const ObdMessage& msg : reply.messages) {
        const EcuDef& ecu = state.ecus.at(msg.ecu);
        lines += protocol >= 6 ? canLines(msg, ecu, protocol, config)
                               : legacyLines(msg, ecu, protocol, config);
    }
    return lines;
}

QByteArray Formatter::formatObd(
    const ObdReply& reply,
    const QString& request,
    const EcuState& state,
    const ElmConfig& config,
    bool searching)
{
    QStringList lines = obdLines(reply, state, config);
    if (searching)
        lines.prepend("SEARCHING...");
    return wrap(lines, request, config);
}
