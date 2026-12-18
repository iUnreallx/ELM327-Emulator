#include "BleTransport.h"
#include <QDebug>
#include <QLowEnergyAdvertisingData>
#include <QLowEnergyAdvertisingParameters>
#include <QLowEnergyCharacteristicData>
#include <QLowEnergyController>
#include <QLowEnergyDescriptorData>
#include <QLowEnergyService>
#include <QLowEnergyServiceData>

namespace {
/// Пауза между кусками ответа: стек BLE не любит очередь из десятков уведомлений.
constexpr int chunkIntervalMs = 4;
}

BleTransport::BleTransport()
{
    m_sendTimer.setInterval(chunkIntervalMs);
    connect(&m_sendTimer, &QTimer::timeout, this, &BleTransport::sendNextChunk);
}

BleTransport::~BleTransport()
{
    m_connectionCallback = nullptr;
    close();
}

void BleTransport::setDeviceName(const QString& name)
{
    const QString n = name.trimmed();
    m_name = n.isEmpty() ? QString("OBDII") : n.left(20);
}

void BleTransport::setLayout(Layout layout)
{
    m_layout = layout;
}

QBluetoothUuid BleTransport::serviceUuid() const
{
    return QBluetoothUuid(quint16(m_layout == Layout::Fff0 ? 0xFFF0 : 0xFFE0));
}

QBluetoothUuid BleTransport::notifyUuid() const
{
    return QBluetoothUuid(quint16(m_layout == Layout::Fff0 ? 0xFFF1 : 0xFFE1));
}

QBluetoothUuid BleTransport::writeUuid() const
{
    return QBluetoothUuid(quint16(m_layout == Layout::Fff0 ? 0xFFF2 : 0xFFE1));
}

QString BleTransport::transportName() const
{
    return QString("BLE (%1, %2)").arg(m_name, m_layout == Layout::Fff0 ? "FFF0/FFF1/FFF2" : "FFE0/FFE1");
}

void BleTransport::setDataCallback(DataReceivedCallback callback)
{
    m_dataCallback = callback;
}

void BleTransport::setConnectionCallback(ConnectionChangedCallback callback)
{
    m_connectionCallback = callback;
}

bool BleTransport::open()
{
    if (m_open)
        return true;

    m_controller = QLowEnergyController::createPeripheral(this);
    if (!m_controller) {
        m_error = tr("Bluetooth LE peripheral mode is not available");
        return false;
    }

    // ответы (notify) и команды (write); у FFE0 это одна характеристика
    QLowEnergyDescriptorData cccd(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                  QByteArray(2, 0));
    QLowEnergyServiceData serviceData;
    serviceData.setType(QLowEnergyServiceData::ServiceTypePrimary);
    serviceData.setUuid(serviceUuid());

    if (m_layout == Layout::Fff0) {
        QLowEnergyCharacteristicData notify;
        notify.setUuid(notifyUuid());
        notify.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
        notify.setValue(QByteArray());
        notify.setValueLength(0, 512);
        notify.addDescriptor(cccd);

        QLowEnergyCharacteristicData write;
        write.setUuid(writeUuid());
        write.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);
        write.setValue(QByteArray());
        write.setValueLength(0, 512);

        serviceData.addCharacteristic(notify);
        serviceData.addCharacteristic(write);
    } else {
        QLowEnergyCharacteristicData both;
        both.setUuid(notifyUuid());
        both.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read
                           | QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);
        both.setValue(QByteArray());
        both.setValueLength(0, 512);
        both.addDescriptor(cccd);
        serviceData.addCharacteristic(both);
    }

    m_service = m_controller->addService(serviceData, m_controller);
    if (!m_service) {
        m_error = tr("Cannot add the BLE service");
        m_controller->deleteLater();
        return false;
    }

    // клиент записал команду
    connect(m_service, &QLowEnergyService::characteristicChanged, this,
            [this](const QLowEnergyCharacteristic& c, const QByteArray& value) {
                if (c.uuid() == writeUuid() && m_dataCallback && !value.isEmpty())
                    m_dataCallback(value);
            });

    connect(m_controller, &QLowEnergyController::connected, this, [this]() {
        m_clientConnected = true;
        ++m_session;
        qDebug() << "BLE: клиент подключился";
        emit clientChanged(true);
    });
    connect(m_controller, &QLowEnergyController::disconnected, this, [this]() {
        m_clientConnected = false;
        m_chunks.clear();
        qDebug() << "BLE: клиент отключился";
        emit clientChanged(false);
        if (m_open)
            startAdvertising();   // ждём следующего
    });
    connect(m_controller, &QLowEnergyController::errorOccurred, this,
            [this](QLowEnergyController::Error error) {
                m_error = m_controller ? m_controller->errorString() : QString::number(int(error));
                qDebug() << "BLE: ошибка" << m_error;
                emit failed(m_error);
            });

    m_open = true;
    startAdvertising();
    if (m_connectionCallback)
        m_connectionCallback(true);
    return true;
}

void BleTransport::startAdvertising()
{
    if (!m_controller)
        return;
    QLowEnergyAdvertisingData adv;
    adv.setDiscoverability(QLowEnergyAdvertisingData::DiscoverabilityGeneral);
    adv.setIncludePowerLevel(false);
    adv.setLocalName(m_name);
    adv.setServices({serviceUuid()});
    m_controller->startAdvertising(QLowEnergyAdvertisingParameters(), adv, adv);
    qDebug() << "BLE: реклама" << transportName();
}

void BleTransport::close()
{
    const bool wasOpen = m_open;
    m_open = false;
    m_sendTimer.stop();
    m_chunks.clear();
    if (m_controller) {
        m_controller->stopAdvertising();
        if (m_clientConnected)
            m_controller->disconnectFromDevice();
        m_controller->disconnect(this);
        m_controller->deleteLater();
    }
    m_controller = nullptr;
    m_service = nullptr;
    if (m_clientConnected) {
        m_clientConnected = false;
        emit clientChanged(false);
    }
    if (wasOpen && m_connectionCallback)
        m_connectionCallback(false);
}

bool BleTransport::isOpen() const
{
    return m_open;
}

void BleTransport::write(const QByteArray& data)
{
    if (!m_open || !m_service || data.isEmpty())
        return;

    // ответ режем по размеру пакета: ATT MTU минус 3 байта заголовка
    int chunk = 20;
    if (m_controller && m_controller->mtu() > 23)
        chunk = m_controller->mtu() - 3;
    for (int i = 0; i < data.size(); i += chunk)
        m_chunks.enqueue(data.mid(i, chunk));
    if (!m_sendTimer.isActive()) {
        sendNextChunk();
        if (!m_chunks.isEmpty())
            m_sendTimer.start();
    }
}

void BleTransport::sendNextChunk()
{
    if (m_chunks.isEmpty() || !m_service) {
        m_sendTimer.stop();
        return;
    }
    const QLowEnergyCharacteristic c = m_service->characteristic(notifyUuid());
    if (!c.isValid()) {
        m_chunks.clear();
        m_sendTimer.stop();
        return;
    }
    m_service->writeCharacteristic(c, m_chunks.dequeue());
    if (m_chunks.isEmpty())
        m_sendTimer.stop();
}
