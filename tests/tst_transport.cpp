// Ядро эмулятора за TCP-сервером (Wi-Fi ELM327): обмен, один клиент,
// переподключение, сбои и имитация обрыва связи.

#include <QSignalSpy>
#include <QTcpSocket>
#include <QtTest>

#include "src/core/ElmCore.h"
#include "src/io/TcpTransport.h"

namespace {

/// Подождать, пуская цикл событий (сервер работает в этом же потоке).
void spin(int ms)
{
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

/// Отправить команду и дождаться '>' (или таймаута).
QByteArray ask(QTcpSocket& socket, const QByteArray& command, int timeoutMs = 2000)
{
    socket.write(command + "\r");
    QByteArray got;
    QElapsedTimer clock;
    clock.start();
    while (!got.contains('>') && clock.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        socket.waitForReadyRead(20);
        got += socket.readAll();
    }
    return got;
}

bool connectTo(QTcpSocket& socket, quint16 port)
{
    socket.connectToHost(QHostAddress::LocalHost, port);
    const bool ok = socket.waitForConnected(2000);
    spin(30);   // сервер принимает соединение в цикле событий
    return ok;
}

}

class TestTransport : public QObject {
    Q_OBJECT

    ElmCore core;
    std::shared_ptr<TcpTransport> tcp;

private slots:
    void init()
    {
        tcp = std::make_shared<TcpTransport>();
        tcp->setListenAddress("127.0.0.1");
        tcp->setPort(0);   // любой свободный порт
        core.setTransport(tcp);
        QVERIFY(tcp->open());
        QVERIFY(tcp->serverPort() > 0);
    }

    void cleanup()
    {
        core.setTransport(nullptr);
        tcp.reset();
    }

    void exchange()
    {
        QTcpSocket client;
        QVERIFY(connectTo(client, tcp->serverPort()));
        QCOMPARE(ask(client, "ATZ"), QByteArray("ELM327 v1.5\r\n>"));
        QCOMPARE(ask(client, "0100"), QByteArray("SEARCHING...\r41 00 98 18 80 01\r\n>"));
        // команда кусками, как из медленного канала
        client.write("01");
        spin(30);
        QCOMPARE(ask(client, "0D"), QByteArray("41 0D 00\r\n>"));
    }

    void oneClientAtATime()
    {
        QSignalSpy clients(tcp.get(), &TcpTransport::clientChanged);
        QTcpSocket first, second;
        QVERIFY(connectTo(first, tcp->serverPort()));
        QVERIFY(!tcp->clientAddress().isEmpty());

        connectTo(second, tcp->serverPort());
        QVERIFY(second.state() == QAbstractSocket::UnconnectedState
                || second.waitForDisconnected(2000));
        QCOMPARE(ask(first, "ATI"), QByteArray("ELM327 v1.5\r\n>"));

        // первый ушёл — сервер ждёт следующего, ядро продолжает сессию
        first.disconnectFromHost();
        spin(150);
        QVERIFY(tcp->isOpen());
        QVERIFY(tcp->clientAddress().isEmpty());

        QTcpSocket third;
        QVERIFY(connectTo(third, tcp->serverPort()));
        QCOMPARE(ask(third, "ATRV"), QByteArray("13.7V\r\n>"));
        QVERIFY(clients.count() >= 3);   // first +, first -, third +
    }

    // клиент ушёл, пока ответ ждал задержку: следующему этот ответ не достаётся
    void lateReplyStaysWithItsClient()
    {
        core.faults().setEnabled(true);
        core.faults().setDelayPercent(100);
        core.faults().setDelayMs(400);
        {
            QTcpSocket first;
            QVERIFY(connectTo(first, tcp->serverPort()));
            first.write("010C\r");
            spin(50);
            first.abort();
            spin(50);
        }
        core.faults().clearAll();
        core.faults().setEnabled(false);

        QTcpSocket second;
        QVERIFY(connectTo(second, tcp->serverPort()));
        spin(600);
        QCOMPARE(second.readAll(), QByteArray());
        QCOMPARE(ask(second, "ATI"), QByteArray("ELM327 v1.5\r\n>"));
    }

    // недописанная команда ушедшего клиента не склеивается с командой нового
    void halfCommandIsDropped()
    {
        {
            QTcpSocket first;
            QVERIFY(connectTo(first, tcp->serverPort()));
            first.write("01");
            spin(50);
            first.abort();
            spin(50);
        }
        QTcpSocket second;
        QVERIFY(connectTo(second, tcp->serverPort()));
        // без сброса получилось бы "010D" -> "41 0D 00"
        QCOMPARE(ask(second, "ATI"), QByteArray("ELM327 v1.5\r\n>"));
        QVERIFY(!ask(second, "0D").contains("41 0D"));
        // и пустая строка не повторяет команду прошлого клиента
        QTcpSocket third;
        second.abort();
        spin(50);
        QVERIFY(connectTo(third, tcp->serverPort()));
        QVERIFY(!ask(third, "").contains("ELM327"));
    }

    void faultsOverTcp()
    {
        QTcpSocket client;
        QVERIFY(connectTo(client, tcp->serverPort()));
        ask(client, "ATZ");
        ask(client, "0100");
        core.faults().setEnabled(true);
        core.faults().setNoResponsePercent(100);
        QCOMPARE(ask(client, "010D", 400), QByteArray());   // молчит
        core.faults().setNoResponsePercent(0);
        core.faults().setNoDataPercent(100);
        QCOMPARE(ask(client, "010D"), QByteArray("NO DATA\r\n>"));
        core.faults().setEnabled(false);
        core.faults().clearAll();
    }

    void interruptAndRestore()
    {
        bool lost = false;
        QList<bool> events;
        core.setConnectionLostCallback([&]() { lost = true; });
        core.setInterruptCallback([&](bool down) { events << down; });

        QTcpSocket client;
        QVERIFY(connectTo(client, tcp->serverPort()));

        core.interruptConnection(300);
        QVERIFY(!tcp->isOpen());
        QVERIFY(client.state() == QAbstractSocket::UnconnectedState || client.waitForDisconnected(1000));

        spin(450);
        QVERIFY(tcp->isOpen());
        QCOMPARE(events, QList<bool>({true, false}));
        QVERIFY(!lost);

        // порт 0: после повторного open() сервер слушает новый свободный порт
        QTcpSocket again;
        QVERIFY(connectTo(again, tcp->serverPort()));
        QCOMPARE(ask(again, "ATI"), QByteArray("ELM327 v1.5\r\n>"));
        core.setConnectionLostCallback(nullptr);
        core.setInterruptCallback(nullptr);
    }

    void badAddress()
    {
        TcpTransport t;
        t.setListenAddress("not-an-ip");
        QVERIFY(!t.open());
        QVERIFY(!t.errorString().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestTransport)
#include "tst_transport.moc"
