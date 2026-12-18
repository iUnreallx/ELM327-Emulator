#pragma once

#include "StoredCodes.h"

#include <QByteArray>
#include <QMap>
#include <QSet>
#include <QString>
#include <QVector>

/// Один блок управления на шине (двигатель, АКПП...).
struct EcuDef {
    QString name = "ECM-EngineControl";   // ответ на 090A
    QString header = "7E8";               // CAN 11 бит
    int address = 0x10;                   // CAN 29 бит (18 DA F1 xx) и старые протоколы
    QSet<int> pids;                       // Mode 01, включая 00/20/40... («маски»)
    bool mode09 = false;                  // отвечает ли на 09 (VIN и т.д.)
    bool dtcs = false;                    // хранит ли коды из storedCodes
};

struct EcuState {
    StoredCodes storedCodes;

    QString profileName = "Default";
    QString elmVersion = "ELM327 v1.5";
    QString vin;
    QString calibrationId;
    QVector<EcuDef> ecus;

    /// Текущие значения PID Mode 01 (в единицах SAE: rpm, °C, % ...).
    QMap<int, double> values;
    /// Готовые байты ответа для PID без формулы (из профиля).
    QMap<int, QByteArray> raw;

    double value(int pid, double fallback = 0) const { return values.value(pid, fallback); }
};
