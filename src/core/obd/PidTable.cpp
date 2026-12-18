#include "PidTable.h"

#include <QtGlobal>
#include <cmath>

namespace {

const QVector<PidDef> table = {
    // pid   key                 name                               unit    b  scale        offset  min    max        step  default
    {0x04, "load",             "Calculated engine load",          "%",    1, 100.0 / 255, 0,      0,     100,       1,    0},
    {0x05, "coolant",          "Coolant temperature",             "°C",   1, 1,           -40,    -40,   215,       1,    40},
    {0x06, "stft",             "Short term fuel trim, bank 1",    "%",    1, 100.0 / 128, -100,   -100,  99.2,      0.8,  0},
    {0x07, "ltft",             "Long term fuel trim, bank 1",     "%",    1, 100.0 / 128, -100,   -100,  99.2,      0.8,  0},
    {0x0A, "fuelPressure",     "Fuel pressure",                   "kPa",  1, 3,           0,      0,     765,       3,    300},
    {0x0B, "map",              "Intake manifold pressure",        "kPa",  1, 1,           0,      0,     255,       1,    35},
    {0x0C, "rpm",              "Engine RPM",                      "rpm",  2, 0.25,        0,      0,     16383.75,  50,   0},
    {0x0D, "speed",            "Vehicle speed",                   "km/h", 1, 1,           0,      0,     255,       1,    0},
    {0x0E, "timing",           "Timing advance",                  "°",    1, 0.5,         -64,    -64,   63.5,      0.5,  10},
    {0x0F, "intakeTemp",       "Intake air temperature",          "°C",   1, 1,           -40,    -40,   215,       1,    25},
    {0x10, "maf",              "MAF air flow rate",               "g/s",  2, 0.01,        0,      0,     655.35,    0.1,  3},
    {0x11, "throttle",         "Throttle position",               "%",    1, 100.0 / 255, 0,      0,     100,       1,    0},
    {0x1C, "obdStandard",      "OBD standard",                    "",     1, 1,           0,      0,     255,       1,    6},
    {0x1F, "runTime",          "Run time since engine start",     "s",    2, 1,           0,      0,     65535,     1,    0},
    {0x21, "distanceMil",      "Distance with MIL on",            "km",   2, 1,           0,      0,     65535,     1,    0},
    {0x2F, "fuelLevel",        "Fuel tank level",                 "%",    1, 100.0 / 255, 0,      0,     100,       1,    60},
    {0x31, "distanceCleared",  "Distance since codes cleared",    "km",   2, 1,           0,      0,     65535,     1,    1200},
    {0x33, "baro",             "Barometric pressure",             "kPa",  1, 1,           0,      0,     255,       1,    101},
    {0x42, "voltage",          "Control module voltage",          "V",    2, 0.001,       0,      0,     65.535,    0.1,  13.7},
    {0x46, "ambientTemp",      "Ambient air temperature",         "°C",   1, 1,           -40,    -40,   215,       1,    20},
    {0x51, "fuelType",         "Fuel type",                       "",     1, 1,           0,      0,     255,       1,    1},
    {0x5C, "oilTemp",          "Engine oil temperature",          "°C",   1, 1,           -40,    -40,   215,       1,    90},
    {0x5E, "fuelRate",         "Engine fuel rate",                "L/h",  2, 0.05,        0,      0,     3276.75,   0.1,  0.8},
};

/// SAE J1979: число байт данных у PID 01–60 (0 — PID не определён / зависит от машины).
constexpr int lengths[0x61] = {
    /*00*/ 4, 4, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1,
    /*10*/ 2, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 2,
    /*20*/ 4, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 1, 1, 1, 1,
    /*30*/ 1, 2, 2, 1, 4, 4, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2,
    /*40*/ 4, 4, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 4,
    /*50*/ 4, 1, 1, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 2, 2, 1,
    /*60*/ 4,
};

}

namespace PidTable {

const QVector<PidDef>& all()
{
    return table;
}

const PidDef* find(int pid)
{
    for (const PidDef& def : table) {
        if (def.pid == pid)
            return &def;
    }
    return nullptr;
}

int parsePid(const QString& keyOrHex)
{
    const QString s = keyOrHex.trimmed();
    for (const PidDef& def : table) {
        if (s.compare(QLatin1String(def.key), Qt::CaseInsensitive) == 0)
            return def.pid;
    }
    bool ok = false;
    const int pid = s.toInt(&ok, 16);
    return ok && s.size() <= 2 && pid >= 0 && pid <= 0xFF ? pid : -1;
}

int dataLength(int pid)
{
    if (const PidDef* def = find(pid))
        return def->bytes;
    return pid >= 0 && pid <= 0x60 ? lengths[pid] : 0;
}

QByteArray encode(const PidDef& def, double value)
{
    const double maxRaw = std::pow(256.0, def.bytes) - 1;
    const double raw = qBound(0.0, std::round((value - def.offset) / def.scale), maxRaw);
    quint32 r = static_cast<quint32>(raw);

    QByteArray out(def.bytes, '\0');
    for (int i = def.bytes - 1; i >= 0; --i) {
        out[i] = static_cast<char>(r & 0xFF);
        r >>= 8;
    }
    return out;
}

}
