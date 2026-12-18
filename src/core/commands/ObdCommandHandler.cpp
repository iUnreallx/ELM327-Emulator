#include "ObdCommandHandler.h"
#include "../obd/PidTable.h"

#include <QRegularExpression>
#include <initializer_list>

namespace
{

bool isCan(int protocol) { return protocol >= 6; }

/// QByteArray не умеет {a, b, c}: {a, b} молча вызывает QByteArray(size, fill).
QByteArray bytes(std::initializer_list<int> values)
{
    QByteArray out;
    for (int v : values)
        out += static_cast<char>(v & 0xFF);
    return out;
}

/// "P0133" -> 2 байта по SAE J2012.
QByteArray encodeDtc(const QString& code)
{
    const int system = QStringLiteral("PCBU").indexOf(code.at(0));
    const int first = code.at(1).digitValue();
    const int rest = code.mid(2).toInt(nullptr, 16);
    const int value = (system << 14) | (first << 12) | rest;
    return bytes({value >> 8, value});
}

/// Битовая маска поддерживаемых PID в диапазоне (base, base + 0x20].
QByteArray supportedMask(const QSet<int>& pids, int base)
{
    quint32 mask = 0;
    for (int pid : pids) {
        if (pid > base && pid <= base + 0x20)
            mask |= quint32(1) << (base + 0x20 - pid);
    }
    return bytes({int(mask >> 24), int(mask >> 16), int(mask >> 8), int(mask)});
}

/// Данные одного PID Mode 01 для блока. Пусто — блок PID не поддерживает.
QByteArray mode01Data(int pid, const EcuDef& ecu, const EcuState& state, const ElmConfig& config)
{
    if (!ecu.pids.contains(pid))
        return {};

    if (PidTable::isRangePid(pid))
        return supportedMask(ecu.pids, pid);

    if (state.raw.contains(pid))
        return state.raw.value(pid);

    if (pid == 0x01) {
        // Статус мониторов: бит 7 — MIL, младшие 7 — число кодов.
        const int count = ecu.dtcs ? qMin(127, int(state.storedCodes.codes().size())) : 0;
        return bytes({(count > 0 ? 0x80 : 0) | count, 0x07, 0x65, 0x00});
    }

    if (const PidDef* def = PidTable::find(pid)) {
        const double value = pid == 0x42 ? config.voltage : state.value(pid, def->defaultValue);
        return PidTable::encode(*def, value);
    }

    // Машина объявила PID, а формулы нет: нули нужной длины.
    const int length = PidTable::dataLength(pid);
    return length > 0 ? QByteArray(length, '\0') : QByteArray();
}

/// Mode 01: один или несколько PID в запросе (CAN допускает до 6).
ObdReply mode01(const QByteArray& args, const EcuState& state, const ElmConfig& config, int protocol)
{
    ObdReply reply;
    if (args.isEmpty() || args.size() > 6 || (!isCan(protocol) && args.size() > 1)) {
        reply.text = "NO DATA";
        return reply;
    }

    for (int i = 0; i < state.ecus.size(); ++i) {
        QByteArray payload(1, 0x41);
        for (char p : args) {
            const int pid = static_cast<quint8>(p);
            const QByteArray data = mode01Data(pid, state.ecus.at(i), state, config);
            if (!data.isEmpty())
                payload += static_cast<char>(pid) + data;
        }
        if (payload.size() > 1)
            reply.messages.append({i, payload});
    }
    if (reply.messages.isEmpty())
        reply.text = "NO DATA";
    return reply;
}

/// Mode 03 / 07 / 0A: список кодов. На CAN — число кодов и все коды одним
/// сообщением; на старых протоколах — строки по три кода без числа.
ObdReply codesReply(int responseMode, const QStringList& codes, const EcuState& state, int protocol)
{
    ObdReply reply;
    for (int i = 0; i < state.ecus.size(); ++i) {
        const QStringList ecuCodes = state.ecus.at(i).dtcs ? codes : QStringList();
        QByteArray body;
        for (const QString& code : ecuCodes)
            body += encodeDtc(code);

        if (isCan(protocol)) {
            QByteArray msg(1, static_cast<char>(responseMode));
            msg += static_cast<char>(ecuCodes.size());
            reply.messages.append({i, msg + body});
            continue;
        }

        int offset = 0;
        do {
            QByteArray line(1, static_cast<char>(responseMode));
            QByteArray chunk = body.mid(offset, 6);
            chunk.append(6 - chunk.size(), '\0');
            reply.messages.append({i, line + chunk});
            offset += 6;
        } while (offset < body.size());
    }
    if (reply.messages.isEmpty())
        reply.text = "NO DATA";
    return reply;
}

/// Mode 09, данные из нескольких байт: на CAN — одно сообщение
/// "49 pid 01 <data>", на старых протоколах — строки "49 pid N" по 4 байта.
void appendMode09(ObdReply& reply, int ecu, int pid, QByteArray data, int protocol)
{
    if (isCan(protocol)) {
        QByteArray msg;
        msg += char(0x49);
        msg += static_cast<char>(pid);
        msg += char(0x01);
        reply.messages.append({ecu, msg + data});
        return;
    }
    if (data.size() % 4)
        data.prepend(QByteArray(4 - data.size() % 4, '\0'));
    for (int n = 0; n * 4 < data.size(); ++n) {
        QByteArray msg;
        msg += char(0x49);
        msg += static_cast<char>(pid);
        msg += static_cast<char>(n + 1);
        reply.messages.append({ecu, msg + data.mid(n * 4, 4)});
    }
}

QByteArray padded(const QString& text, int size, bool padLeft)
{
    QByteArray bytes = text.toLatin1().left(size);
    const QByteArray fill(size - bytes.size(), '\0');
    return padLeft ? fill + bytes : bytes + fill;
}

ObdReply mode09(const QByteArray& args, const EcuState& state, int protocol)
{
    ObdReply reply;
    if (args.size() != 1) {
        reply.text = "NO DATA";
        return reply;
    }
    const int pid = static_cast<quint8>(args.at(0));

    for (int i = 0; i < state.ecus.size(); ++i) {
        const EcuDef& ecu = state.ecus.at(i);
        if (!ecu.mode09)
            continue;

        if (pid == 0x00) {
            QSet<int> supported = {0x0A};
            if (!state.vin.isEmpty()) supported.insert(0x02);
            if (!state.calibrationId.isEmpty()) supported.insert(0x04);
            QByteArray msg;
            msg += char(0x49);
            msg += char(0x00);
            reply.messages.append({i, msg + supportedMask(supported, 0)});
        } else if (pid == 0x02 && !state.vin.isEmpty()) {
            // VIN — 17 символов; на старых протоколах впереди три нулевых байта.
            appendMode09(reply, i, pid, padded(state.vin, 17, true), protocol);
        } else if (pid == 0x04 && !state.calibrationId.isEmpty()) {
            appendMode09(reply, i, pid, padded(state.calibrationId, 16, false), protocol);
        } else if (pid == 0x0A) {
            appendMode09(reply, i, pid, padded(ecu.name, 20, false), protocol);
        }
    }
    if (reply.messages.isEmpty())
        reply.text = "NO DATA";
    return reply;
}

/// Ответ адаптера, когда протокол задан вручную и не совпадает с машиной.
QString protocolMismatch(int requested)
{
    if (requested >= 6)
        return "CAN ERROR";
    if (requested >= 3)
        return "BUS INIT: ...ERROR";
    return "NO DATA";
}

}

ObdReply ObdCommandHandler::handle(const QString& request, EcuState& state, const ElmConfig& config)
{
    ObdReply reply;

    static const QRegularExpression hexOnly("^[0-9A-F]+$");
    QString hex = request;
    if (!hexOnly.match(hex).hasMatch()) {
        reply.text = "?";
        return reply;
    }
    // Нечётная длина: последняя цифра — сколько ответов ждать ("010C1"), отбрасываем.
    if (hex.size() % 2)
        hex.chop(1);
    if (hex.size() < 2) {
        reply.text = "?";
        return reply;
    }

    const int protocol = state.storedCodes.protocol();
    if (config.currentProtocol != 0 && config.currentProtocol != protocol) {
        reply.text = protocolMismatch(config.currentProtocol);
        return reply;
    }

    const QByteArray bytes = QByteArray::fromHex(hex.toLatin1());
    const int mode = static_cast<quint8>(bytes.at(0));
    const QByteArray args = bytes.mid(1);

    switch (mode) {
    case 0x01:
        return mode01(args, state, config, protocol);
    case 0x03:
        return codesReply(0x43, state.storedCodes.codes(), state, protocol);
    case 0x04:
        state.storedCodes.clearAll();
        for (int i = 0; i < state.ecus.size(); ++i)
            reply.messages.append({i, QByteArray(1, 0x44)});
        return reply;
    case 0x07:
        return codesReply(0x47, state.storedCodes.pending(), state, protocol);
    case 0x0A:
        return codesReply(0x4A, {}, state, protocol);
    case 0x09:
        return mode09(args, state, protocol);
    default:
        reply.text = "NO DATA";
        return reply;
    }
}
