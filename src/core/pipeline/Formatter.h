#pragma once
#include <QByteArray>
#include <QString>
#include <QStringList>
#include "../commands/ObdCommandHandler.h"
#include "../state/EcuState.h"
#include "../state/ElmConfig.h"

class Formatter {
public:
    /// AT-ответы и текстовые статусы ("OK", "NO DATA", "?").
    static QByteArray formatResponse(
        const QString& text,
        const QString& request,
        const ElmConfig& config
        );

    /// Несколько строк текста (например "SEARCHING..." и "UNABLE TO CONNECT").
    static QByteArray formatLines(
        const QStringList& lines,
        const QString& request,
        const ElmConfig& config
        );

    /// Ответ на OBD-запрос: кадры с заголовками (ATH1) или без, ISO-TP для CAN.
    static QByteArray formatObd(
        const ObdReply& reply,
        const QString& request,
        const EcuState& state,
        const ElmConfig& config,
        bool searching
        );

    /// Строки ответа без эха и приглашения — удобно для тестов.
    static QStringList obdLines(
        const ObdReply& reply,
        const EcuState& state,
        const ElmConfig& config
        );
};
