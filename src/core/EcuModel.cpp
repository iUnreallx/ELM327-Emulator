#include "EcuModel.h"
#include "src/core/obd/PidTable.h"
#include "src/core/state/VehicleProfile.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QVariantMap>
#include <algorithm>

namespace {
constexpr int pidSpeed = 0x0D;
constexpr int pidRpm = 0x0C;
constexpr int pidCoolant = 0x05;
constexpr int pidLoad = 0x04;
constexpr int pidThrottle = 0x11;
constexpr int pidVoltage = 0x42;

const char* settingsKey = "vehicle/profilePath";
}

EcuModel::EcuModel(
    EcuState* state,
    ElmConfig* config,
    QObject* parent )
    : QObject(parent),
    m_state(state),
    m_config(config)
{
}

// ── значения PID ──

double EcuModel::pidValue(int pid) const
{
    if (pid == pidVoltage)
        return voltage();
    if (!m_state)
        return 0;
    const PidDef* def = PidTable::find(pid);
    return m_state->value(pid, def ? def->defaultValue : 0);
}

void EcuModel::setPidValue(int pid, double value)
{
    if (!m_state)
        return;
    if (pid == pidVoltage) {
        setVoltage(value);
        return;
    }
    if (const PidDef* def = PidTable::find(pid))
        value = qBound(def->min, value, def->max);
    if (m_state->values.contains(pid) && qFuzzyCompare(m_state->values.value(pid) + 1.0, value + 1.0))
        return;

    m_state->values.insert(pid, value);
    notifyPid(pid);
}

void EcuModel::notifyPid(int pid)
{
    switch (pid) {
    case pidSpeed:    emit speedChanged(); break;
    case pidRpm:      emit rpmChanged(); break;
    case pidCoolant:  emit coolantTempChanged(); break;
    case pidLoad:     emit engineLoadChanged(); break;
    case pidThrottle: emit throttlePositionChanged(); break;
    case pidVoltage:  emit voltageChanged(); break;
    default: break;
    }
    emit pidValueChanged(pid);
}

void EcuModel::emitAllValues()
{
    for (const PidDef& def : PidTable::all())
        notifyPid(def.pid);
}

int EcuModel::speed() const { return qRound(pidValue(pidSpeed)); }
void EcuModel::setSpeed(int newSpeed) { setPidValue(pidSpeed, newSpeed); }

int EcuModel::rpm() const { return qRound(pidValue(pidRpm)); }
void EcuModel::setRpm(int newRpm) { setPidValue(pidRpm, newRpm); }

int EcuModel::coolantTemp() const { return qRound(pidValue(pidCoolant)); }
void EcuModel::setCoolantTemp(int newCoolantTemp) { setPidValue(pidCoolant, newCoolantTemp); }

int EcuModel::engineLoad() const { return qRound(pidValue(pidLoad)); }
void EcuModel::setEngineLoad(int newEngineLoad) { setPidValue(pidLoad, qBound(0, newEngineLoad, 100)); }

int EcuModel::throttlePosition() const { return qRound(pidValue(pidThrottle)); }
void EcuModel::setThrottlePosition(int newThrottlePosition)
{
    setPidValue(pidThrottle, qBound(0, newThrottlePosition, 100));
}

double EcuModel::voltage() const
{
    return m_config ? m_config->voltage : 0.0;
}

void EcuModel::setVoltage(double newVoltage)
{
    if (!m_config)
        return;

    if (qFuzzyCompare(m_config->voltage + 1.0, newVoltage + 1.0))
        return;

    m_config->voltage = newVoltage;
    emit voltageChanged();
    emit pidValueChanged(pidVoltage);
}

// ── профиль ──

QString EcuModel::profileName() const { return m_state ? m_state->profileName : QString(); }
QString EcuModel::vin() const { return m_state ? m_state->vin : QString(); }
QString EcuModel::elmVersion() const { return m_state ? m_state->elmVersion : QString(); }

QVariantList EcuModel::ecus() const
{
    QVariantList list;
    if (!m_state)
        return list;
    for (const EcuDef& ecu : m_state->ecus) {
        QList<int> pids;
        for (int pid : ecu.pids) {
            if (!PidTable::isRangePid(pid))
                pids.append(pid);
        }
        std::sort(pids.begin(), pids.end());
        QStringList hex;
        for (int pid : pids)
            hex.append(QString("%1").arg(pid, 2, 16, QChar('0')).toUpper());

        QVariantMap row;
        row["name"] = ecu.name;
        row["header"] = ecu.header;
        row["pids"] = hex.join(' ');
        list.append(row);
    }
    return list;
}

QList<int> EcuModel::editablePids() const
{
    QList<int> out;
    for (const QVariant& row : profilePids()) {
        const QVariantMap m = row.toMap();
        if (m.value("editable").toBool())
            out.append(m.value("pid").toInt());
    }
    return out;
}

QVariantList EcuModel::profilePids() const
{
    QVariantList list;
    if (!m_state)
        return list;

    QList<int> pids;
    for (const EcuDef& ecu : m_state->ecus) {
        for (int pid : ecu.pids) {
            if (!PidTable::isRangePid(pid) && pid != 0x01 && !pids.contains(pid))
                pids.append(pid);
        }
    }
    std::sort(pids.begin(), pids.end());

    for (int pid : pids) {
        const PidDef* def = PidTable::find(pid);
        const bool editable = def && !m_state->raw.contains(pid);
        QVariantMap row;
        row["pid"] = pid;
        row["hex"] = QString("01%1").arg(pid, 2, 16, QChar('0')).toUpper();
        row["name"] = def ? QString::fromUtf8(def->name) : QString("PID %1").arg(pid, 2, 16, QChar('0')).toUpper();
        row["unit"] = def ? QString::fromUtf8(def->unit) : QString();
        row["min"] = def ? def->min : 0;
        row["max"] = def ? def->max : 0;
        row["step"] = def ? def->step : 1;
        row["editable"] = editable;
        list.append(row);
    }
    return list;
}

QString EcuModel::loadProfileFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return tr("Cannot open %1: %2").arg(QFileInfo(path).fileName(), file.errorString());

    VehicleProfile profile;
    QString error;
    if (!VehicleProfile::fromJson(file.readAll(), profile, &error))
        return error;

    profile.applyTo(*m_state, *m_config);
    m_profilePath = path;
    emit profileChanged();
    emit voltageChanged();
    emitAllValues();
    return {};
}

QString EcuModel::loadProfile(const QUrl& file)
{
    if (!m_state || !m_config)
        return tr("Emulator core is not ready");

    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    const QString error = loadProfileFile(path);
    if (error.isEmpty())
        QSettings().setValue(settingsKey, path);
    return error;
}

void EcuModel::resetProfile()
{
    if (!m_state || !m_config)
        return;
    VehicleProfile::defaults().applyTo(*m_state, *m_config);
    m_profilePath.clear();
    QSettings().remove(settingsKey);
    emit profileChanged();
    emit voltageChanged();
    emitAllValues();
}

void EcuModel::restoreLastProfile()
{
    const QString path = QSettings().value(settingsKey).toString();
    if (path.isEmpty() || !m_state || !m_config)
        return;
    const QString error = loadProfileFile(path);
    if (!error.isEmpty())
        qWarning() << "Не удалось загрузить сохранённый профиль:" << error;
}
