#pragma once

#include <QString>
#include "../state/ElmConfig.h"
#include "../state/EcuState.h"

class AtCommandHandler {
public:
    static QString handle(const QString& request, ElmConfig& config, const EcuState& state);
};
