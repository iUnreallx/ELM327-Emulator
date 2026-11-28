#pragma once

#include <QObject>
#include <QStringList>

class StoredCodes : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList codes READ codes NOTIFY codesChanged)
    /// Протокол машины (1–9, как в ATDPN). От него зависят ответ на ATDPN
    /// и формат ответа на 03: CAN (6–9) с числом кодов, старые (1–5) без него.
    Q_PROPERTY(int protocol READ protocol WRITE setProtocol NOTIFY protocolChanged)

public:
    const QStringList& codes() const { return m_codes; }
    Q_INVOKABLE bool add(const QString& input);
    Q_INVOKABLE bool addRandom();
    Q_INVOKABLE void remove(const QString& code);
    void clear();

    int protocol() const { return m_protocol; }
    void setProtocol(int protocol);

signals:
    void codesChanged();
    void protocolChanged();

private:
    static constexpr int maxCodes = 255;
    QStringList m_codes = {"P0133"};
    int m_protocol = 6;
};
