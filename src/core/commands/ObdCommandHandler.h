#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>
#include "../state/EcuState.h"
#include "../state/ElmConfig.h"

/// Одно сообщение от блока: байты ответа без заголовков и PCI ("41 0D 32").
struct ObdMessage {
    int ecu = 0;        // индекс в EcuState::ecus
    QByteArray bytes;
};

/// Ответ на OBD-запрос: либо сообщения от блоков, либо текст ("NO DATA", "?").
struct ObdReply {
    QString text;
    QVector<ObdMessage> messages;
};

class ObdCommandHandler {
public:
    static ObdReply handle(const QString& request, EcuState& state, const ElmConfig& config);
};
