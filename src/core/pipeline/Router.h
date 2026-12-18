#pragma once

#include <QByteArray>
#include <QString>
#include "src/core/state/ElmConfig.h"
#include "src/core/state/EcuState.h"
#include "src/core/sim/FaultSimulator.h"

class Router {
public:
    Router();

    /// Принимает байты как пришли из порта. Команда выполняется, когда
    /// получен '\r' (как у настоящего ELM327); ответы на все готовые
    /// команды склеиваются. Пустая строка повторяет прошлую команду.
    QByteArray routeIncomingData(const QByteArray &data);

    /// Выполнить одну команду без '\r' (используют тесты).
    QByteArray handleCommand(const QByteArray& line);

private:
    QByteArray handleObd(const QString& request);

public:

    /// Что транспорт должен сделать с ответами последних команд
    /// (сбои FaultSimulator, которые не сводятся к тексту ответа).
    struct Actions {
        int extraDelayMs = 0;   ///< отправить ответ позже
        bool disconnect = false; ///< закрыть транспорт на faults().outageMs()
    };
    Actions takeActions();

    FaultSimulator& faults() { return m_faults; }

    EcuState& getEcuState() {
        return m_ecuState;
    }
    ElmConfig& getElmConfig() {
        return m_elmConfig;
    }


    /// Забыть недописанную команду и прошлую команду (для повтора по пустой
    /// строке): к адаптеру подключился другой клиент.
    void resetInput() { m_buffer.clear(); m_lastCommand.clear(); }

private:
    EcuState m_ecuState;
    ElmConfig m_elmConfig;
    FaultSimulator m_faults;
    Actions m_actions;
    QByteArray m_buffer;
    QByteArray m_lastCommand;
};
