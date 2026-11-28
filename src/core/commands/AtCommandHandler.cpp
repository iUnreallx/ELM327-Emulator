#include "AtCommandHandler.h"

QString AtCommandHandler::handle(const QString& request, ElmConfig& config, int vehicleProtocol) {

    /// полный сброс настреок адаптера
    /// к заводским
    if (request == "ATZ") {
        config.currentProtocol = 0;
        config.echoEnabled = false;
        config.spacesEnabled = true;
        config.linefeedsEnabled = false;
        config.appendPrompt = true;
        config.headersEnabled = false;

        return "ELM327 v1.5";
    }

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

    // загoловки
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

    if (request.startsWith("ATSP")) {
        bool ok = false;
        const int protocol = request.mid(4).toInt(&ok, 16);
        if (!ok || request.size() != 5 || protocol > 0xC)
            return "?";
        config.currentProtocol = protocol;
        return "OK";
    }

    /// на будущее аппаратные настройки ( тайминги,
    /// пробуждение эбу и тд )
    if (request.startsWith("ATST") || request.startsWith("ATWM") ||
        request.startsWith("ATCRA") || request.startsWith("ATSH")) {
        return "OK";
    }

    /// если чёт неизвестное
    return "?";
}
