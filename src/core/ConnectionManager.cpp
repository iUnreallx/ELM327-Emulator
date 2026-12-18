#include "ConnectionManager.h"
#include "../io/SerialTransport.h"
#include "../io/TcpTransport.h"
#ifdef ELM_HAVE_BLE
#include "../io/BleTransport.h"
#include <QCoreApplication>
#include <QPermissions>
#endif
#include <QNetworkInterface>
#include <QSerialPortInfo>
#include <QDebug>
#include <QTime>
#include <QFile>
#include <QTextStream>
#include <QUrl>
#include <QSerialPort>
#include <QPointer>
#include <QThread>

ConnectionManager::ConnectionManager(std::shared_ptr<ElmCore> core, QObject *parent) :
    QObject(parent), m_core(core) {

    m_core->setConnectionLostCallback([this]() {
        m_core->setTransport(nullptr);
        setConnected(false);
        emit errorOccurred(tr("The connection to the port was lost unexpectedly."));
    });

    m_core->setConnectionGetCallback([this]() {
        emit successOccurred(tr("Session started."));
    });

    m_core->setInterruptCallback([this](bool down) {
        emit interruptedChanged(down);
    });

}

QStringList ConnectionManager::getAvailablePorts() const {
    QStringList ports;

    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        ports << info.portName();
    }

    return ports;
}

void ConnectionManager::interrupt(int outageMs) {
    if (m_isConnected)
        m_core->interruptConnection(outageMs);
}

QStringList ConnectionManager::localAddresses() const {
    QStringList out;
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                out << entry.ip().toString();
        }
    }
    return out;
}

void ConnectionManager::setBleName(const QString& name) {
    const QString n = name.trimmed().left(20);
    if (n.isEmpty() || n == m_bleName)
        return;
    m_bleName = n;
    emit bleChanged();
}

void ConnectionManager::setBleLayout(int layout) {
    layout = qBound(0, layout, 1);
    if (layout == m_bleLayout)
        return;
    m_bleLayout = layout;
    emit bleChanged();
}

void ConnectionManager::setBaudRate(int baud) {
    if (baud <= 0 || baud == m_baudRate)
        return;
    m_baudRate = baud;
    emit baudRateChanged();
}

bool ConnectionManager::isConnected() const {
    return m_isConnected;
}

bool ConnectionManager::isConnecting() const {
    return m_isConnecting;
}

void ConnectionManager::setConnecting(bool state) {
    if (m_isConnecting != state) {
        m_isConnecting = state;
        emit connectingChanged(m_isConnecting);
    }
}

void ConnectionManager::setConnected(bool state) {
    if (m_isConnected != state) {
        m_isConnected = state;
        emit connectionChanged(m_isConnected);
    }
}

void ConnectionManager::toggleConnection(
    int mode, const QString& ip,
    const QString& port, const QString& comPort
        ) {

    if (m_isConnected) {
        m_core->setTransport(nullptr);
        setConnected(false);
        if (!m_clientAddress.isEmpty()) {
            m_clientAddress.clear();
            emit clientChanged(m_clientAddress);
        }
        emit successOccurred(tr("Emulation stopped."));
        return;
    }

    if (m_isConnecting) {
        return;
    }

    if (mode == 2 || mode == 1) {
        if (comPort.isEmpty()) {
            emit errorOccurred(tr("Choose a serial port first."));
            return;
        }

        // Windows: "com5" -> "COM5". On macOS/Linux device names are
        // case-sensitive (cu.usbserial-XXXX, ttyUSB0), so keep them as-is.
#ifdef Q_OS_WIN
        const QString mainComPort = comPort.trimmed().toUpper();
#else
        const QString mainComPort = comPort.trimmed();
#endif

        // Открытие порта (особенно Bluetooth) может блокироваться на секунды,
        // поэтому пробуем открыть его в фоновом потоке, чтобы интерфейс не вис.
        setConnecting(true);
        QPointer<ConnectionManager> self(this);
        const int baud = m_baudRate;
        // QThread, а не std::thread: у него свой диспетчер событий, и
        // QSerialPort закрывается до его удаления (без QSocketNotifier-предупреждений)
        QThread* probeThread = QThread::create([self, mainComPort, baud]() {
            QSerialPort probe;
            probe.setPortName(mainComPort);
            probe.setBaudRate(baud);
            const bool ok = probe.open(QIODevice::ReadWrite);
            const QString err = ok ? QString() : probe.errorString();
            if (ok) {
                probe.close();
            }
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(self.data(), [self, mainComPort, ok, err]() {
                if (self) {
                    self->finishSerialOpen(mainComPort, ok, err);
                }
            }, Qt::QueuedConnection);
        });
        connect(probeThread, &QThread::finished, probeThread, &QObject::deleteLater);
        probeThread->start();
    }

    else if (mode == 0) { // Wi-Fi
        startTcp(ip, port);
    }

    else if (mode == 3) { // Bluetooth LE
        startBle();
    }
}


void ConnectionManager::finishSerialOpen(const QString& portName, bool probeOk, const QString& probeError) {
    if (!probeOk) {
        setConnecting(false);
        qDebug() << "Не удалось открыть порт - " << probeError;
        emit errorOccurred(tr("Cannot open port %1: %2").arg(portName, probeError));
        return;
    }

    // Драйвер уже ответил при пробном открытии, поэтому повторное открытие быстрое.
    auto serialTransport = std::make_shared<SerialTransport>();
    serialTransport->setPortName(portName);
    serialTransport->setBaudRate(m_baudRate);

    m_core->setTransport(serialTransport);
    const bool opened = serialTransport->open();
    setConnecting(false);

    if (opened) {
        setConnected(true);
        emit successOccurred(tr("Connected: %1").arg(serialTransport->transportName()));
    } else {
        m_core->setTransport(nullptr);
        emit errorOccurred(tr("Cannot open port %1").arg(portName));
    }
}

void ConnectionManager::startTcp(const QString& address, const QString& port) {
    bool ok = false;
    const int portNumber = port.trimmed().toInt(&ok);
    if (!ok || portNumber <= 0 || portNumber > 65535) {
        emit errorOccurred(tr("The port must be a number from 1 to 65535."));
        return;
    }

    auto tcp = std::make_shared<TcpTransport>();
    tcp->setListenAddress(address);
    tcp->setPort(quint16(portNumber));

    connect(tcp.get(), &TcpTransport::clientChanged, this, [this](const QString& client) {
        m_clientAddress = client;
        emit clientChanged(client);
        if (!client.isEmpty())
            emit successOccurred(tr("Client connected: %1").arg(client));
    });

    m_core->setTransport(tcp);
    if (!tcp->open()) {
        const QString why = tcp->errorString();
        m_core->setTransport(nullptr);
        emit errorOccurred(tr("Cannot start the TCP server on %1:%2: %3. "
                              "Use 0.0.0.0 or an IP address of this computer.")
                               .arg(address.trimmed(), port.trimmed(), why));
        return;
    }
    setConnected(true);
    emit successOccurred(tr("TCP server started: %1").arg(tcp->transportName()));
}

#ifdef ELM_HAVE_BLE
void ConnectionManager::startBle() {
    // macOS спрашивает разрешение один раз; без него CoreBluetooth не работает
    QBluetoothPermission permission;
    permission.setCommunicationModes(QBluetoothPermission::Access | QBluetoothPermission::Advertise);
    switch (qApp->checkPermission(permission)) {
    case Qt::PermissionStatus::Granted:
        startBleGranted();
        return;
    case Qt::PermissionStatus::Denied:
        emit errorOccurred(tr("Bluetooth access is denied. Allow it in System Settings → Privacy & Security → Bluetooth."));
        return;
    case Qt::PermissionStatus::Undetermined:
        setConnecting(true);
        qApp->requestPermission(permission, this, [this](const QPermission& p) {
            setConnecting(false);
            if (p.status() == Qt::PermissionStatus::Granted)
                startBleGranted();
            else
                emit errorOccurred(tr("Bluetooth access is denied. Allow it in System Settings → Privacy & Security → Bluetooth."));
        });
        return;
    }
}

void ConnectionManager::startBleGranted() {
    auto ble = std::make_shared<BleTransport>();
    ble->setDeviceName(m_bleName);
    ble->setLayout(m_bleLayout == 0 ? BleTransport::Layout::Fff0 : BleTransport::Layout::Ffe0);

    connect(ble.get(), &BleTransport::clientChanged, this, [this](bool connected) {
        m_clientAddress = connected ? QStringLiteral("BLE") : QString();
        emit clientChanged(m_clientAddress);
        if (connected)
            emit successOccurred(tr("BLE client connected"));
    });
    connect(ble.get(), &BleTransport::failed, this, [this](const QString& why) {
        emit errorOccurred(tr("Bluetooth LE error: %1").arg(why));
    });

    m_core->setTransport(ble);
    if (!ble->open()) {
        const QString why = ble->errorString();
        m_core->setTransport(nullptr);
        emit errorOccurred(tr("Cannot start Bluetooth LE: %1").arg(why));
        return;
    }
    setConnected(true);
    emit successOccurred(tr("Advertising as %1").arg(ble->transportName()));
}
#else
void ConnectionManager::startBle() {
    emit errorOccurred(tr("This build has no Bluetooth LE support (Qt Bluetooth was not found)."));
}

void ConnectionManager::startBleGranted() {}
#endif
