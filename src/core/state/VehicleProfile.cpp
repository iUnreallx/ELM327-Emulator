#include "VehicleProfile.h"
#include "../obd/PidTable.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

/// Добавляет «маски» 00/20/40..., без которых клиент не доберётся до PID.
void addRangePids(QSet<int>& pids)
{
    pids.insert(0x00);
    const QSet<int> copy = pids;
    for (int pid : copy) {
        for (int range = 0x20; range < pid; range += 0x20)
            pids.insert(range);
    }
}

bool parsePidList(const QJsonArray& list, QSet<int>& out, QString* error)
{
    for (const QJsonValue& v : list) {
        const int pid = PidTable::parsePid(v.toString());
        if (pid < 0) {
            *error = QString("Unknown PID \"%1\"").arg(v.toString());
            return false;
        }
        out.insert(pid);
    }
    return true;
}

/// "masks": {"00": "BE3FA813", "20": "..."} — ответы 0100/0120... из лога машины.
bool parseMasks(const QJsonObject& masks, QSet<int>& out, QString* error)
{
    for (auto it = masks.begin(); it != masks.end(); ++it) {
        bool okBase = false, okMask = false;
        const int base = it.key().toInt(&okBase, 16);
        QString hex = it.value().toString();
        hex.remove(' ');
        const quint32 mask = hex.toUInt(&okMask, 16);
        if (!okBase || base % 0x20 != 0 || base > 0xE0 || !okMask || hex.size() != 8) {
            *error = QString("Bad mask \"%1\": \"%2\" (expected \"00\": \"BE3FA813\")")
                         .arg(it.key(), it.value().toString());
            return false;
        }
        out.insert(base);
        for (int bit = 0; bit < 32; ++bit) {
            if (mask & (quint32(1) << (31 - bit)))
                out.insert(base + 1 + bit);
        }
    }
    return true;
}

bool parseHexByte(const QJsonValue& v, int& out)
{
    bool ok = false;
    const int value = v.toString().toInt(&ok, 16);
    if (!ok || value < 0 || value > 0xFF)
        return false;
    out = value;
    return true;
}

}

VehicleProfile VehicleProfile::defaults()
{
    VehicleProfile p;
    p.name = "Default";
    p.protocol = 6;
    p.vin = "1HGBH41JXMN109186";
    p.calibrationId = "EMU-CAL-0001";
    p.dtcs = {"P0133"};

    EcuDef ecm;
    ecm.pids = {0x01, 0x04, 0x05, 0x0C, 0x0D, 0x11, 0x42};
    addRangePids(ecm.pids);
    ecm.mode09 = true;
    ecm.dtcs = true;
    p.ecus = {ecm};
    return p;
}

bool VehicleProfile::fromJson(const QByteArray& json, VehicleProfile& out, QString* error)
{
    QString dummy;
    if (!error)
        error = &dummy;

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        *error = QString("JSON error at offset %1: %2")
                     .arg(parseError.offset).arg(parseError.errorString());
        return false;
    }
    if (!doc.isObject()) {
        *error = "Profile must be a JSON object";
        return false;
    }

    const QJsonObject root = doc.object();
    VehicleProfile p;
    p.name = root.value("name").toString("Unnamed vehicle");
    p.protocol = root.value("protocol").toInt(6);
    p.elmVersion = root.value("elmVersion").toString(p.elmVersion);
    p.voltage = root.value("voltage").toDouble(p.voltage);
    p.vin = root.value("vin").toString().trimmed().toUpper();
    p.calibrationId = root.value("calibrationId").toString().trimmed();

    if (p.protocol < 1 || p.protocol > 9) {
        *error = "\"protocol\" must be 1–9 (as in ATDPN)";
        return false;
    }
    if (p.vin.size() > 17) {
        *error = "\"vin\" is longer than 17 characters";
        return false;
    }
    if (p.calibrationId.size() > 16) {
        *error = "\"calibrationId\" is longer than 16 characters";
        return false;
    }

    static const QRegularExpression dtcPattern("^[PCBU][0-3][0-9A-F]{3}$");
    for (const char* key : {"dtcs", "pendingDtcs"}) {
        QStringList& list = QLatin1String(key) == QLatin1String("dtcs") ? p.dtcs : p.pendingDtcs;
        for (const QJsonValue& v : root.value(QLatin1String(key)).toArray()) {
            const QString code = v.toString().trimmed().toUpper();
            if (!dtcPattern.match(code).hasMatch()) {
                *error = QString("Bad fault code \"%1\" in \"%2\"").arg(v.toString(), QLatin1String(key));
                return false;
            }
            if (!list.contains(code))
                list.append(code);
        }
    }

    const QJsonArray ecus = root.value("ecus").toArray();
    if (ecus.isEmpty()) {
        *error = "\"ecus\" must list at least one control module";
        return false;
    }
    for (int i = 0; i < ecus.size(); ++i) {
        const QJsonObject e = ecus.at(i).toObject();
        EcuDef ecu;
        ecu.name = e.value("name").toString(i == 0 ? "ECM-EngineControl" : QString("ECU%1").arg(i + 1));
        ecu.header = e.value("header").toString(QString::number(0x7E8 + i, 16)).toUpper();
        ecu.address = 0x10 + 8 * i;
        ecu.mode09 = e.value("mode09").toBool(i == 0);
        ecu.dtcs = e.value("dtcs").toBool(i == 0);

        if (e.contains("address") && !parseHexByte(e.value("address"), ecu.address)) {
            *error = QString("ecus[%1].address must be a hex byte, e.g. \"10\"").arg(i);
            return false;
        }
        static const QRegularExpression headerPattern("^[0-7][0-9A-F]{2}$");
        if (!headerPattern.match(ecu.header).hasMatch()) {
            *error = QString("ecus[%1].header must be an 11-bit CAN id, e.g. \"7E8\"").arg(i);
            return false;
        }
        if (ecu.name.size() > 20) {
            *error = QString("ecus[%1].name is longer than 20 characters").arg(i);
            return false;
        }

        if (!parsePidList(e.value("pids").toArray(), ecu.pids, error)
            || !parseMasks(e.value("masks").toObject(), ecu.pids, error)) {
            *error = QString("ecus[%1]: %2").arg(i).arg(*error);
            return false;
        }
        addRangePids(ecu.pids);
        p.ecus.append(ecu);
    }

    const QJsonObject values = root.value("values").toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        const int pid = PidTable::parsePid(it.key());
        if (pid < 0 || !it.value().isDouble()) {
            *error = QString("values: bad entry \"%1\"").arg(it.key());
            return false;
        }
        p.values.insert(pid, it.value().toDouble());
    }

    const QJsonObject raw = root.value("raw").toObject();
    for (auto it = raw.begin(); it != raw.end(); ++it) {
        const int pid = PidTable::parsePid(it.key());
        QString hex = it.value().toString();
        hex.remove(' ');
        static const QRegularExpression hexPattern("^(?:[0-9A-Fa-f]{2})+$");
        if (pid < 0 || !hexPattern.match(hex).hasMatch()) {
            *error = QString("raw: bad entry \"%1\" (expected \"03\": \"0200\")").arg(it.key());
            return false;
        }
        p.raw.insert(pid, QByteArray::fromHex(hex.toLatin1()));
    }

    out = p;
    return true;
}

void VehicleProfile::applyTo(EcuState& state, ElmConfig& config) const
{
    state.profileName = name;
    state.elmVersion = elmVersion;
    state.vin = vin;
    state.calibrationId = calibrationId;
    state.ecus = ecus;
    state.raw = raw;

    state.values.clear();
    for (const PidDef& def : PidTable::all())
        state.values.insert(def.pid, def.defaultValue);
    for (auto it = values.begin(); it != values.end(); ++it)
        state.values.insert(it.key(), it.value());

    state.storedCodes.setCodes(dtcs);
    state.storedCodes.setPending(pendingDtcs);
    state.storedCodes.setProtocol(protocol);

    config.voltage = values.contains(0x42) ? values.value(0x42) : voltage;
    config.protocolDetected = false;
}
