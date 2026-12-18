#pragma once

#include <QObject>
#include <QStringList>

class StoredCodes : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList codes READ codes NOTIFY codesChanged)
    /// Ожидающие коды (режим 07): ошибка замечена, но ещё не подтверждена.
    /// MIL они не зажигают; режим 04 стирает их вместе с сохранёнными.
    Q_PROPERTY(QStringList pending READ pending NOTIFY pendingChanged)
    /// Протокол машины (1–9, как в ATDPN). От него зависят ответ на ATDPN
    /// и формат ответа на 03: CAN (6–9) с числом кодов, старые (1–5) без него.
    Q_PROPERTY(int protocol READ protocol WRITE setProtocol NOTIFY protocolChanged)

public:
    const QStringList& codes() const { return m_codes; }
    Q_INVOKABLE bool add(const QString& input);
    /// Случайный код в сохранённые или (pending = true) в ожидающие.
    Q_INVOKABLE bool addRandom(bool pending = false);
    Q_INVOKABLE void remove(const QString& code);
    void clear();
    /// Заменить список целиком (загрузка профиля). Неверные коды пропускаются.
    void setCodes(const QStringList& codes);

    const QStringList& pending() const { return m_pending; }
    Q_INVOKABLE bool addPending(const QString& input);
    Q_INVOKABLE void removePending(const QString& code);
    void setPending(const QStringList& codes);

    /// Режим 04: сохранённые и ожидающие коды.
    void clearAll();

    /// "p0133 " -> "P0133"; пустая строка, если код неверный.
    static QString normalize(const QString& input);

    int protocol() const { return m_protocol; }
    void setProtocol(int protocol);

signals:
    void codesChanged();
    void pendingChanged();
    void protocolChanged();

private:
    static constexpr int maxCodes = 255;
    QStringList m_codes = {"P0133"};
    QStringList m_pending;
    int m_protocol = 6;
};
