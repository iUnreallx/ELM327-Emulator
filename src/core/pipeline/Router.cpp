#include "src/core/pipeline/Router.h"
#include "../commands/AtCommandHandler.h"
#include "../commands/ObdCommandHandler.h"
#include "../state/VehicleProfile.h"
#include "Preprocessor.h"
#include "Formatter.h"
#include <QDebug>
#include <QRegularExpression>

namespace {
/// Настоящий ELM327 держит до ~128 символов, дальше "BUFFER FULL".
constexpr int maxLineLength = 256;
}

Router::Router()
{
    VehicleProfile::defaults().applyTo(m_ecuState, m_elmConfig);
}

QByteArray Router::routeIncomingData(const QByteArray& rawData)
{
    m_buffer += rawData;

    QByteArray response;
    int end;
    while ((end = m_buffer.indexOf('\r')) >= 0) {
        QByteArray line = m_buffer.left(end);
        m_buffer.remove(0, end + 1);

        // Пустая строка (одиночный \r) — повтор прошлой команды.
        if (Preprocessor::cleanRequest(line).isEmpty())
            line = m_lastCommand;
        else
            m_lastCommand = line;

        response += handleCommand(line);
    }

    if (m_buffer.size() > maxLineLength)
        m_buffer.clear();

    return response;
}

Router::Actions Router::takeActions()
{
    const Actions a = m_actions;
    m_actions = Actions();
    return a;
}

QByteArray Router::handleCommand(const QByteArray& line)
{
    /// логика приведения всей строки полученных байт к одному стилю
    const QString request = Preprocessor::cleanRequest(line);
    qDebug() << "получили запрос от транспорта: " << request;

    if (request.isEmpty())
        return m_elmConfig.appendPrompt ? QByteArray(">") : QByteArray();

    QByteArray response;
    if (request.startsWith("AT")) {
        const QString text = AtCommandHandler::handle(request, m_elmConfig, m_ecuState);
        response = Formatter::formatResponse(text, request, m_elmConfig);
    } else {
        response = handleObd(request);
    }

    qDebug() << "ответ движка нашего: " << response;
    return response;
}

QByteArray Router::handleObd(const QString& request)
{
    using Kind = FaultSimulator::Kind;
    static const QRegularExpression hexRequest("^[0-9A-F]{2,}$");

    // Сбой выбирается до выполнения: "упавший" 04 не должен стереть коды.
    FaultSimulator::Decision fault;
    if (hexRequest.match(request).hasMatch())
        fault = m_faults.decide();
    m_actions.extraDelayMs = qMax(m_actions.extraDelayMs, fault.extraDelayMs);

    const bool autoSearch = m_elmConfig.currentProtocol == 0 && !m_elmConfig.protocolDetected;
    QStringList lines;
    switch (fault.kind) {
    case Kind::NoResponse:
        return {};
    case Kind::Disconnect:
        m_actions.disconnect = true;
        return {};
    case Kind::UnableToConnect:
        // Протокол так и не найден: следующий запрос снова начнёт поиск.
        if (autoSearch)
            lines << "SEARCHING...";
        lines << "UNABLE TO CONNECT";
        return Formatter::formatLines(lines, request, m_elmConfig);
    case Kind::NoData:
    case Kind::BusError:
        if (autoSearch) {
            lines << "SEARCHING...";
            m_elmConfig.protocolDetected = true;
        }
        lines << (fault.kind == Kind::NoData ? QString("NO DATA")
                                             : m_faults.busErrorText(m_ecuState.storedCodes.protocol()));
        return Formatter::formatLines(lines, request, m_elmConfig);
    default:
        break;
    }

    QByteArray response;
    {
        const ObdReply reply = ObdCommandHandler::handle(request, m_ecuState, m_elmConfig);

        // При автопоиске (ATSP0) первый запрос к машине печатает SEARCHING...
        const bool searching = m_elmConfig.currentProtocol == 0
                               && !m_elmConfig.protocolDetected
                               && reply.text != "?";
        if (searching)
            m_elmConfig.protocolDetected = true;

        response = Formatter::formatObd(reply, request, m_ecuState, m_elmConfig, searching);
    }

    if (fault.kind == Kind::Truncated)
        return m_faults.truncate(response);
    if (fault.kind == Kind::Malformed) {
        // эхо и SEARCHING... оставляем целыми, портим данные
        int skip = 0;
        if (m_elmConfig.echoEnabled)
            skip = request.size() + 1;
        const int searching = response.indexOf("SEARCHING...");
        if (searching >= 0)
            skip = searching + 12;
        return m_faults.corrupt(response, skip);
    }
    return response;
}
