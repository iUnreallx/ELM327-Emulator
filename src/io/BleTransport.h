#pragma once

#include "src/core/interfaces/ITransport.h"
#include <QBluetoothUuid>
#include <QLowEnergyCharacteristic>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QTimer>

class QLowEnergyController;
class QLowEnergyService;

/// BLE ELM327: этот компьютер становится BLE-периферией, как китайские
/// адаптеры «OBDII» / «Vgate» / «Veepeak». Клиент (ESP32, телефон) находит
/// его по имени или по сервису и общается через две характеристики:
///
///   Fff0: сервис 0xFFF0, ответы — notify 0xFFF1, команды — write 0xFFF2
///   Ffe0: сервис 0xFFE0, одна характеристика 0xFFE1 (notify + write)
///
/// open() начинает рекламу, close() её останавливает. Отключение клиента —
/// не потеря связи: реклама возобновляется, ждём следующего.
class BleTransport : public QObject, public ITransport
{
    Q_OBJECT

public:
    enum class Layout { Fff0, Ffe0 };

    BleTransport();
    ~BleTransport() override;

    void setDeviceName(const QString& name);
    void setLayout(Layout layout);

    QString transportName() const override;
    quint64 session() const override { return m_session; }

    void setDataCallback(DataReceivedCallback callback) override;
    void setConnectionCallback(ConnectionChangedCallback callback) override;
    void write(const QByteArray& data) override;

    bool open() override;
    void close() override;
    bool isOpen() const override;

    QString errorString() const { return m_error; }
    bool clientConnected() const { return m_clientConnected; }

signals:
    void clientChanged(bool connected);
    void failed(const QString& error);

private:
    void startAdvertising();
    void sendNextChunk();
    QBluetoothUuid serviceUuid() const;
    QBluetoothUuid notifyUuid() const;
    QBluetoothUuid writeUuid() const;

    QString m_name = "OBDII";
    Layout m_layout = Layout::Fff0;
    QPointer<QLowEnergyController> m_controller;
    QPointer<QLowEnergyService> m_service;
    bool m_open = false;
    bool m_clientConnected = false;
    quint64 m_session = 0;
    QString m_error;
    QQueue<QByteArray> m_chunks;
    QTimer m_sendTimer;

    DataReceivedCallback m_dataCallback;
    ConnectionChangedCallback m_connectionCallback;
};
