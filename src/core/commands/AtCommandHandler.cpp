#include "AtCommandHandler.h"

#include <QStringList>

namespace {

const QStringList protocolNames = {
    "",                                // 0 — автопоиск
    "SAE J1850 PWM",
    "SAE J1850 VPW",
    "ISO 9141-2",
    "ISO 14230-4 (KWP 5BAUD)",
    "ISO 14230-4 (KWP FAST)",
    "ISO 15765-4 (CAN 11/500)",
    "ISO 15765-4 (CAN 29/500)",
    "ISO 15765-4 (CAN 11/250)",
    "ISO 15765-4 (CAN 29/250)",
    "SAE J1939 (CAN 29/250)",
    "USER1 (CAN 11/125)",
    "USER2 (CAN 11/50)",
};

/// Настройки, которые эмулятору не нужны, но клиенты их шлют: отвечаем OK.
const QStringList acceptedPrefixes = {
    "ATAL", "ATNL", "ATAT", "ATST", "ATWM", "ATCRA", "ATSH", "ATCAF", "ATCFC",
    "ATCF", "ATCM", "ATCSM", "ATFCSH", "ATFCSD", "ATFCSM", "ATIIA", "ATIB",
    "ATKW", "ATSW", "ATCP", "ATCEA", "ATJE", "ATJS", "ATJHF", "ATM0", "ATM1",
    "ATPC", "ATLP", "ATR0", "ATR1", "ATV0", "ATV1", "ATFE", "ATSR", "ATTA",
};

void resetToDefaults(ElmConfig& config)
{
    config.currentProtocol = 0;
    config.protocolDetected = false;
    config.echoEnabled = false;
    config.spacesEnabled = true;
    config.linefeedsEnabled = false;
    config.appendPrompt = true;
    config.headersEnabled = false;
}

/// ATSPx / ATSPAx / ATTPx / ATTPAx. "A" — автопоиск, начиная с x.
QString setProtocol(const QString& args, ElmConfig& config)
{
    QString value = args;
    bool automatic = false;
    if (value.startsWith('A')) {
        automatic = true;
        value.remove(0, 1);
    }
    bool ok = false;
    const int protocol = value.toInt(&ok, 16);
    if (!ok || value.size() != 1 || protocol > 0xC)
        return "?";

    config.currentProtocol = automatic ? 0 : protocol;
    config.protocolDetected = false;
    return "OK";
}

}

QString AtCommandHandler::handle(const QString& request, ElmConfig& config, const EcuState& state) {
    const int vehicleProtocol = state.storedCodes.protocol();

    /// полный сброс настроек адаптера к заводским
    if (request == "ATZ" || request == "ATWS") {
        resetToDefaults(config);
        return state.elmVersion;
    }
    if (request == "ATD") {
        resetToDefaults(config);
        return "OK";
    }
    if (request == "ATI")
        return state.elmVersion;
    if (request == "AT@1")
        return "OBDII to RS232 Interpreter";
    if (request == "ATIGN")
        return "ON";

    // эхо
    if (request == "ATE0") {
        config.echoEnabled = false;
        return "OK";
    }
    if (request == "ATE1") {
        config.echoEnabled = true;
        return "OK";
    }

    // пробелы
    if (request == "ATS0") {
        config.spacesEnabled = false;
        return "OK";
    }
    if (request == "ATS1") {
        config.spacesEnabled = true;
        return "OK";
    }

    // перенос строки
    if (request == "ATL0") {
        config.linefeedsEnabled = false;
        return "OK";
    }
    if (request == "ATL1") {
        config.linefeedsEnabled = true;
        return "OK";
    }

    // заголовки
    if (request == "ATH0") {
        config.headersEnabled = false;
        return "OK";
    }
    if (request == "ATH1") {
        config.headersEnabled = true;
        return "OK";
    }

    /// возврат напряжения бортовой системы.
    if (request == "ATRV") {
        return QString::number(config.voltage, 'f', 1) + "V";
    }

    /// номер протокола: при автопоиске (ATSP0) адаптер "нашёл" протокол
    /// машины и отвечает с буквой A, иначе возвращает выбранный вручную
    if (request == "ATDPN") {
        if (config.currentProtocol == 0)
            return "A" + QString::number(vehicleProtocol);
        return QString::number(config.currentProtocol, 16).toUpper();
    }
    if (request == "ATDP") {
        if (config.currentProtocol == 0)
            return "AUTO, " + protocolNames.at(vehicleProtocol);
        return protocolNames.at(config.currentProtocol);
    }

    if (request.startsWith("ATSP") || request.startsWith("ATTP"))
        return setProtocol(request.mid(4), config);

    /// аппаратные настройки (тайминги, пробуждение ЭБУ, фильтры CAN):
    /// принимаем, но на эмуляцию они не влияют
    for (const QString& prefix : acceptedPrefixes) {
        if (request.startsWith(prefix))
            return "OK";
    }

    /// если чёт неизвестное
    return "?";
}
