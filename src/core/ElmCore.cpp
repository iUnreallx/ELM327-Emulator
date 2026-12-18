#include "ElmCore.h"
#include <random>
#include <QTimer>
#include <QDebug>

ElmCore::ElmCore() {}

void ElmCore::setConnectionLostCallback(std::function<void()> callback) {
    m_onConnectionLost = callback;
}

void ElmCore::setConnectionGetCallback(std::function<void()> callback) {
    m_onConnectionGet = callback;
}

void ElmCore::setLogCallback(LogCallback callback) {
    m_logCallback = callback;
}

void ElmCore::setDelayManager(std::shared_ptr<DelayManager> manager) {
    m_delayManager = manager;
}

void ElmCore::setTransport(std::shared_ptr<ITransport> newTransport) {
    if (m_transport) {
        m_transport->setDataCallback(nullptr);
        m_transport->setConnectionCallback(nullptr);
        m_transport->close();
        m_isSessionGet = false;
    }
    m_interrupted = false;
    m_router.resetInput();
    m_lastSession = newTransport ? newTransport->session() : 0;

    QString previousTransport = "none";
    if (m_transport) {
        previousTransport = m_transport->transportName();
    }

    m_transport = newTransport;

    if (m_transport) {
        qDebug() << "новый транспорт установлен -> " << m_transport ->transportName();

        m_transport->setDataCallback([this] (const QByteArray &data) {
            if (m_logCallback) {
                /// rx
                m_logCallback(true, data);
            }

            // другой клиент: недописанная прошлым клиентом команда не его
            const quint64 session = m_transport ? m_transport->session() : 0;
            if (session != m_lastSession) {
                m_router.resetInput();
                m_lastSession = session;
            }

            const QByteArray response = m_router.routeIncomingData(data);
            const Router::Actions actions = m_router.takeActions();

            if (!response.isEmpty()) {
                if (m_onConnectionGet && !m_isSessionGet) {
                    m_onConnectionGet();
                }
                m_isSessionGet = true;

                int delayMs = 0;

                if (m_delayManager) {
                    delayMs = data.startsWith("AT") ? m_delayManager->atDelay() :
                                  m_delayManager->obdDelay();

                    int currentJitter = m_delayManager->jitter();

                    if (currentJitter > 0 && delayMs > 0) {
                        static std::mt19937 gen(std::random_device{}());
                        std::uniform_int_distribution<> dist(-currentJitter, currentJitter);

                        delayMs = std::max(0, delayMs + dist(gen));
                    }
                }

                send(response, delayMs + actions.extraDelayMs);
            }

            if (actions.disconnect) {
                // закрываем после текущего обработчика чтения порта
                const int outage = m_router.faults().outageMs();
                QTimer::singleShot(0, [this, outage]() { interruptConnection(outage); });
            }
        });

        m_transport->setConnectionCallback([this](bool isConnected) {
            if (isConnected) {
                qDebug() << "соединение установлено. эмуляция готова";

            } else if (m_interrupted) {
                qDebug() << "связь разорвана нарочно (имитация обрыва)";
            } else {
                qDebug() << "связь разорвана";
                if (m_onConnectionLost) {
                    m_onConnectionLost();
                    m_isSessionGet = false;
                }
            }
        });

    } else {
         qDebug() << "транспорт " << previousTransport << " сброшен";
    }
}

void ElmCore::send(const QByteArray& response, int delayMs)
{
    const quint64 session = m_transport ? m_transport->session() : 0;
    auto write = [this, response, transport = m_transport, session]() {
        // ответ на запрос к прошлому транспорту или прошлому клиенту не отправляем
        if (!m_transport || m_transport != transport || !m_transport->isOpen()
            || m_transport->session() != session)
            return;
        m_transport->write(response);
        if (m_logCallback) {
            /// tx
            m_logCallback(false, response);
        }
    };
    if (delayMs > 0)
        QTimer::singleShot(delayMs, write);
    else
        write();
}

void ElmCore::setInterruptCallback(std::function<void(bool)> callback)
{
    m_onInterrupt = callback;
}

void ElmCore::interruptConnection(int outageMs)
{
    if (!m_transport || m_interrupted || !m_transport->isOpen())
        return;

    m_interrupted = true;
    m_transport->close();
    m_router.getElmConfig().protocolDetected = false;
    if (m_onInterrupt)
        m_onInterrupt(true);

    QTimer::singleShot(qMax(0, outageMs), [this, transport = m_transport]() {
        if (!m_interrupted)
            return;
        m_interrupted = false;
        // транспорт сменили или отключили, пока связь лежала
        if (!m_transport || m_transport != transport)
            return;
        const bool ok = m_transport->open();
        if (!ok && m_onConnectionLost) {
            m_onConnectionLost();
            m_isSessionGet = false;
            return;
        }
        if (m_onInterrupt)
            m_onInterrupt(false);
    });
}
