#include "TcpTransport.h"
#include <QDebug>

TcpTransport::TcpTransport()
{
    connect(&m_server, &QTcpServer::newConnection, this, &TcpTransport::handleNewConnection);
}

TcpTransport::~TcpTransport()
{
    m_connectionCallback = nullptr;
    close();
}

void TcpTransport::setListenAddress(const QString& address)
{
    const QString a = address.trimmed();
    m_address = (a.isEmpty() || a == "0.0.0.0" || a == "*") ? QHostAddress(QHostAddress::Any)
                                                             : QHostAddress(a);
}

void TcpTransport::setPort(quint16 port)
{
    m_port = port;
}

QString TcpTransport::transportName() const
{
    const QString host = m_address == QHostAddress(QHostAddress::Any) ? QString("0.0.0.0")
                                                                      : m_address.toString();
    return QString("TCP (%1:%2)").arg(host).arg(m_server.isListening() ? m_server.serverPort() : m_port);
}

void TcpTransport::setDataCallback(DataReceivedCallback callback)
{
    m_dataCallback = callback;
}

void TcpTransport::setConnectionCallback(ConnectionChangedCallback callback)
{
    m_connectionCallback = callback;
}

bool TcpTransport::open()
{
    if (m_server.isListening())
        return true;
    if (m_address.isNull()) {
        m_error = tr("Not an IP address");
        return false;
    }
    if (!m_server.listen(m_address, m_port)) {
        m_error = m_server.errorString();
        qDebug() << "TCP: не удалось слушать" << m_address << m_port << m_error;
        return false;
    }
    m_error.clear();
    qDebug() << "TCP: слушаем" << transportName();
    if (m_connectionCallback)
        m_connectionCallback(true);
    return true;
}

void TcpTransport::close()
{
    const bool wasOpen = m_server.isListening();
    dropClient();
    m_server.close();
    if (wasOpen && m_connectionCallback)
        m_connectionCallback(false);
}

bool TcpTransport::isOpen() const
{
    return m_server.isListening();
}

QString TcpTransport::clientAddress() const
{
    if (!m_client)
        return {};
    QHostAddress peer = m_client->peerAddress();
    bool ok = false;
    const QHostAddress v4(peer.toIPv4Address(&ok));
    return QString("%1:%2").arg(ok ? v4.toString() : peer.toString()).arg(m_client->peerPort());
}

void TcpTransport::write(const QByteArray& data)
{
    if (m_client && m_client->state() == QAbstractSocket::ConnectedState)
        m_client->write(data);
}

void TcpTransport::handleNewConnection()
{
    while (QTcpSocket* socket = m_server.nextPendingConnection()) {
        if (m_client) {
            // адаптер занят: второго клиента не обслуживаем
            qDebug() << "TCP: второй клиент отклонён" << socket->peerAddress();
            socket->disconnectFromHost();
            socket->deleteLater();
            continue;
        }

        m_client = socket;
        ++m_session;
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            const QByteArray data = socket->readAll();
            if (m_client == socket && m_dataCallback)
                m_dataCallback(data);
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
            if (m_client == socket) {
                m_client = nullptr;
                qDebug() << "TCP: клиент отключился";
                emit clientChanged(QString());
            }
            socket->deleteLater();
        });
        qDebug() << "TCP: клиент подключился" << clientAddress();
        emit clientChanged(clientAddress());
    }
}

void TcpTransport::dropClient()
{
    if (!m_client)
        return;
    QTcpSocket* socket = m_client;
    m_client = nullptr;
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();
    emit clientChanged(QString());
}
