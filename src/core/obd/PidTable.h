#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

/// Описание PID Mode 01 с линейной формулой SAE J1979:
/// value = raw * scale + offset, raw — беззнаковое число из `bytes` байт.
struct PidDef {
    int pid;
    const char* key;    // короткое имя для профиля ("rpm", "coolant"...)
    const char* name;
    const char* unit;
    int bytes;
    double scale;
    double offset;
    double min;
    double max;
    double step;
    double defaultValue;
};

namespace PidTable {

/// Все PID, для которых эмулятор умеет считать ответ из значения.
const QVector<PidDef>& all();

/// nullptr, если формулы нет.
const PidDef* find(int pid);

/// PID по ключу ("rpm") или по hex ("0C"). -1, если не распознан.
int parsePid(const QString& keyOrHex);

/// Длина ответа (байт данных после "41 xx") для стандартных PID 01–60.
/// 0 — неизвестно.
int dataLength(int pid);

/// Значение -> байты ответа (зажимается в допустимый диапазон).
QByteArray encode(const PidDef& def, double value);

/// PID-«маски» поддерживаемых: 00, 20, 40 ... E0.
inline bool isRangePid(int pid) { return pid % 0x20 == 0; }

}
