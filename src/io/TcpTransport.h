#pragma once

#include "src/core/interfaces/ITransport.h"
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>

/// Wi-Fi ELM327: TCP-сервер (обычно 192.168.0.10:35000), один клиент за раз.
///
/// open() начинает слушать порт, close() закрывает сервер и клиента.
/// Отключение клиента — не потеря связи: сервер ждёт следующего, а ядро
/// узнаёт об этом только через clientChanged(). Второй клиент, пока
/// подключён первый, сразу отключается (так делают настоящие адаптеры).
class TcpTransport : public QObject, public ITransport
{
    Q_OBJECT

public:
    TcpTransport();
    ~TcpTransport() override;

    /// Адрес, на котором слушать: "0.0.0.0" (все), "127.0.0.1" или IP этой машины.
    void setListenAddress(const QString& address);
    void setPort(quint16 port);

    QString transportName() const override;
    quint64 session() const override { return m_session; }

    void setDataCallback(DataReceivedCallback callback) override;
    void setConnectionCallback(ConnectionChangedCallback callback) override;
    void write(const QByteArray& data) override;

    bool open() override;
    void close() override;
    bool isOpen() const override;

    QString errorString() const { return m_error; }
    /// "192.168.1.5:51234" или "" — кто подключён сейчас.
    QString clientAddress() const;
    quint16 serverPort() const { return m_server.serverPort(); }

signals:
    void clientChanged(const QString& address);

private:
    void handleNewConnection();
    void dropClient();

    QTcpServer m_server;
    QPointer<QTcpSocket> m_client;
    quint64 m_session = 0;
    QHostAddress m_address = QHostAddress(QHostAddress::Any);
    quint16 m_port = 35000;
    QString m_error;

    DataReceivedCallback m_dataCallback;
    ConnectionChangedCallback m_connectionCallback;
};
