#pragma once

#include "EcuState.h"
#include "ElmConfig.h"

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

/// Профиль конкретной машины: протокол, блоки, поддерживаемые PID, VIN, коды.
/// Формат файла описан в profiles/README.md.
struct VehicleProfile {
    QString name = "Default";
    int protocol = 6;
    QString elmVersion = "ELM327 v1.5";
    double voltage = 13.7;
    QString vin;
    QString calibrationId;
    QStringList dtcs;
    QStringList pendingDtcs;   ///< режим 07
    QVector<EcuDef> ecus;
    QMap<int, double> values;
    QMap<int, QByteArray> raw;

    /// Профиль по умолчанию: один блок двигателя, CAN 11/500.
    static VehicleProfile defaults();

    /// Разбор JSON. При ошибке возвращает false и пишет причину в error.
    static bool fromJson(const QByteArray& json, VehicleProfile& out, QString* error);

    /// Записать профиль в состояние эмулятора.
    void applyTo(EcuState& state, ElmConfig& config) const;
};
