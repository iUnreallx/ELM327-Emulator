#pragma once

#include <QObject>
#include <QString>
#include <memory>
#include <QPointer>
#include "ElmCore.h"

class ConnectionManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isConnected READ isConnected NOTIFY connectionChanged)
    Q_PROPERTY(bool connecting READ isConnecting NOTIFY connectingChanged)
    /// Wi-Fi: кто подключён к TCP-серверу ("192.168.1.7:51234"), "" — никто.
    Q_PROPERTY(QString clientAddress READ clientAddress NOTIFY clientChanged)
    /// Скорость последовательного порта (USB / Bluetooth SPP).
    Q_PROPERTY(int baudRate READ baudRate WRITE setBaudRate NOTIFY baudRateChanged)
    /// BLE: имя в эфире и набор характеристик (0 — FFF0/FFF1/FFF2, 1 — FFE0/FFE1).
    Q_PROPERTY(QString bleName READ bleName WRITE setBleName NOTIFY bleChanged)
    Q_PROPERTY(int bleLayout READ bleLayout WRITE setBleLayout NOTIFY bleChanged)

public:
    explicit ConnectionManager(std::shared_ptr<ElmCore> core, QObject *parent = nullptr);

    bool isConnected() const;
    bool isConnecting() const;

    Q_INVOKABLE void toggleConnection(int mode, const QString& ip,
                                      const QString& port, const QString& comPort);

    Q_INVOKABLE QStringList getAvailablePorts() const;
    /// IPv4-адреса этой машины — их вводят в приложении вместо 192.168.0.10.
    Q_INVOKABLE QStringList localAddresses() const;

    QString clientAddress() const { return m_clientAddress; }
    int baudRate() const { return m_baudRate; }
    void setBaudRate(int baud);
    QString bleName() const { return m_bleName; }
    void setBleName(const QString& name);
    int bleLayout() const { return m_bleLayout; }
    void setBleLayout(int layout);

    /// Оборвать связь сейчас и восстановить через outageMs (страница Simulation).
    Q_INVOKABLE void interrupt(int outageMs);

signals:
    void connectionChanged(bool isConnected);
    void connectingChanged(bool connecting);
    void errorOccurred(const QString& msg);
    void successOccurred(const QString& msg);
    /// Связь оборвана нарочно (true) или восстановлена (false).
    void interruptedChanged(bool down);
    void clientChanged(const QString& address);
    void baudRateChanged();
    void bleChanged();

private:
    void setConnected(bool state);
    void setConnecting(bool state);
    void finishSerialOpen(const QString& portName, bool probeOk, const QString& probeError);
    void startTcp(const QString& address, const QString& port);
    void startBle();
    void startBleGranted();

    std::shared_ptr<ElmCore> m_core;

    bool m_isConnected = false;
    bool m_isConnecting = false;
    QString m_clientAddress;
    int m_baudRate = 38400;
    QString m_bleName = "OBDII";
    int m_bleLayout = 0;
};
