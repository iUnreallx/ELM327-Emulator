#pragma once

#include <QMap>
#include <QObject>
#include <QRandomGenerator>
#include <QVariantMap>

/// Имитация сбоев адаптера и машины для OBD-запросов (AT-команды не трогаем).
///
/// Для каждого OBD-запроса бросается кубик: вероятности (в процентах)
/// складываются по порядку — молчание, обрыв связи, UNABLE TO CONNECT,
/// NO DATA, ошибка шины, обрезанный ответ, испорченный ответ; если сумма
/// больше 100, хвост списка не выпадет никогда. Отдельно бросается кубик
/// на задержку: ответ (каким бы он ни был) уходит позже на delayMs.
class FaultSimulator : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(int delayPercent READ delayPercent WRITE setDelayPercent NOTIFY changed)
    Q_PROPERTY(int delayMs READ delayMs WRITE setDelayMs NOTIFY changed)
    Q_PROPERTY(int noResponsePercent READ noResponsePercent WRITE setNoResponsePercent NOTIFY changed)
    Q_PROPERTY(int disconnectPercent READ disconnectPercent WRITE setDisconnectPercent NOTIFY changed)
    Q_PROPERTY(int outageMs READ outageMs WRITE setOutageMs NOTIFY changed)
    Q_PROPERTY(int unableToConnectPercent READ unableToConnectPercent WRITE setUnableToConnectPercent NOTIFY changed)
    Q_PROPERTY(int noDataPercent READ noDataPercent WRITE setNoDataPercent NOTIFY changed)
    Q_PROPERTY(int busErrorPercent READ busErrorPercent WRITE setBusErrorPercent NOTIFY changed)
    Q_PROPERTY(int truncatedPercent READ truncatedPercent WRITE setTruncatedPercent NOTIFY changed)
    Q_PROPERTY(int malformedPercent READ malformedPercent WRITE setMalformedPercent NOTIFY changed)
    /// Сумма вероятностей сбоев без задержки: больше 100 — часть не выпадет.
    Q_PROPERTY(int totalPercent READ totalPercent NOTIFY changed)
    /// Сколько сбоев каждого вида случилось с последнего resetCounters().
    Q_PROPERTY(QVariantMap counters READ counters NOTIFY countersChanged)

public:
    enum class Kind {
        None,
        NoResponse,      ///< адаптер молчит: ни ответа, ни '>'
        Disconnect,      ///< транспорт закрывается на outageMs
        UnableToConnect, ///< "UNABLE TO CONNECT" (при автопоиске после SEARCHING...)
        NoData,          ///< "NO DATA"
        BusError,        ///< CAN ERROR / BUFFER FULL / BUS ERROR ...
        Truncated,       ///< ответ обрывается, '>' не приходит
        Malformed,       ///< в ответе испорчен один символ
    };

    struct Decision {
        Kind kind = Kind::None;
        int extraDelayMs = 0;
    };

    explicit FaultSimulator(QObject* parent = nullptr);

    /// Сбой для очередного OBD-запроса. Учитывает enabled и считает сбои.
    Decision decide();

    /// Текст ошибки шины для протокола (1–9), выбирается случайно.
    QString busErrorText(int protocol);
    /// Обрезать готовый ответ: остаётся непустое начало без '>'.
    QByteArray truncate(const QByteArray& response);
    /// Испортить один символ данных в ответе; первые skipPrefix байт (эхо) не трогаем.
    QByteArray corrupt(const QByteArray& response, int skipPrefix);

    /// Для тестов: повторяемая последовательность.
    void setSeed(quint32 seed) { m_random.seed(seed); }

    Q_INVOKABLE void resetCounters();
    /// Все вероятности в ноль (enabled не меняется).
    Q_INVOKABLE void clearAll();

    static QString kindName(Kind kind);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool v);
    int delayPercent() const { return m_delayPercent; }
    void setDelayPercent(int v);
    int delayMs() const { return m_delayMs; }
    void setDelayMs(int v);
    int noResponsePercent() const { return m_noResponse; }
    void setNoResponsePercent(int v);
    int disconnectPercent() const { return m_disconnect; }
    void setDisconnectPercent(int v);
    int outageMs() const { return m_outageMs; }
    void setOutageMs(int v);
    int unableToConnectPercent() const { return m_unableToConnect; }
    void setUnableToConnectPercent(int v);
    int noDataPercent() const { return m_noData; }
    void setNoDataPercent(int v);
    int busErrorPercent() const { return m_busError; }
    void setBusErrorPercent(int v);
    int truncatedPercent() const { return m_truncated; }
    void setTruncatedPercent(int v);
    int malformedPercent() const { return m_malformed; }
    void setMalformedPercent(int v);
    int totalPercent() const;
    QVariantMap counters() const;

signals:
    void changed();
    void countersChanged();
    void faultInjected(const QString& kind);

private:
    void setInt(int& field, int value, int min, int max);

    QRandomGenerator m_random{QRandomGenerator::securelySeeded()};
    bool m_enabled = false;
    int m_delayPercent = 0;
    int m_delayMs = 2000;
    int m_noResponse = 0;
    int m_disconnect = 0;
    int m_outageMs = 3000;
    int m_unableToConnect = 0;
    int m_noData = 0;
    int m_busError = 0;
    int m_truncated = 0;
    int m_malformed = 0;
    QMap<QString, int> m_counters;
};
