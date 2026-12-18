#pragma once

#include "src/core/state/EcuState.h"
#include "src/core/state/ElmConfig.h"
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

class EcuModel : public QObject {
    Q_OBJECT

    Q_PROPERTY(
        int speed
        READ speed
        WRITE setSpeed
        NOTIFY speedChanged
    )

    Q_PROPERTY(
        int rpm
        READ rpm
        WRITE setRpm
        NOTIFY rpmChanged
    )

    Q_PROPERTY(
        int coolantTemp
        READ coolantTemp
        WRITE setCoolantTemp
        NOTIFY coolantTempChanged
    )

    Q_PROPERTY(
        double voltage
        READ voltage
        WRITE setVoltage
        NOTIFY voltageChanged
    )

    Q_PROPERTY(
        int engineLoad
        READ engineLoad
        WRITE setEngineLoad
        NOTIFY engineLoadChanged
    )

    Q_PROPERTY(
        int throttlePosition
        READ throttlePosition
        WRITE setThrottlePosition
        NOTIFY throttlePositionChanged
    )

    /// Профиль машины (см. profiles/README.md)
    Q_PROPERTY(QString profileName READ profileName NOTIFY profileChanged)
    Q_PROPERTY(QString profilePath READ profilePath NOTIFY profileChanged)
    Q_PROPERTY(QString vin READ vin NOTIFY profileChanged)
    Q_PROPERTY(QString elmVersion READ elmVersion NOTIFY profileChanged)
    /// [{ name, header, pids: "04 05 0C" }]
    Q_PROPERTY(QVariantList ecus READ ecus NOTIFY profileChanged)
    /// PID Mode 01 из профиля: [{ pid, hex, name, unit, min, max, step, editable }]
    Q_PROPERTY(QVariantList profilePids READ profilePids NOTIFY profileChanged)

public:
    explicit EcuModel(EcuState* ecuState, ElmConfig* elmConfig, QObject *parent = nullptr);

    int speed() const;
    void setSpeed(int newSpeed);

    int rpm() const;
    void setRpm(int newRpm);

    int coolantTemp() const;
    void setCoolantTemp(int newCoolantTemp);

    double voltage() const;
    void setVoltage(double newVoltage);

    int engineLoad() const;
    void setEngineLoad(int newEngineLoad);

    int throttlePosition() const;
    void setThrottlePosition(int newThrottlePosition);

    QString profileName() const;
    QString profilePath() const { return m_profilePath; }
    QString vin() const;
    QString elmVersion() const;
    QVariantList ecus() const;
    QVariantList profilePids() const;

    /// PID профиля, у которых есть формула и нет точных байтов (raw).
    QList<int> editablePids() const;

    /// Значение любого PID Mode 01 в единицах SAE.
    Q_INVOKABLE double pidValue(int pid) const;
    Q_INVOKABLE void setPidValue(int pid, double value);

    /// Загрузить профиль из JSON. Возвращает "" или текст ошибки.
    Q_INVOKABLE QString loadProfile(const QUrl& file);
    /// Вернуть профиль по умолчанию.
    Q_INVOKABLE void resetProfile();
    /// Загрузить профиль, выбранный в прошлый запуск (если файл ещё есть).
    void restoreLastProfile();

signals:
    void speedChanged();
    void rpmChanged();
    void coolantTempChanged();
    void voltageChanged();
    void engineLoadChanged();
    void throttlePositionChanged();
    void profileChanged();
    void pidValueChanged(int pid);

private:
    QString loadProfileFile(const QString& path);
    void emitAllValues();
    void notifyPid(int pid);

    EcuState* m_state = nullptr;
    ElmConfig* m_config = nullptr;
    QString m_profilePath;
};
