#include "StoredCodes.h"
#include <QRegularExpression>
#include <QRandomGenerator>

bool StoredCodes::add(const QString& input)
{
    static const QRegularExpression pattern("^[PCBU][0-3][0-9A-F]{3}$");
    const QString code = input.trimmed().toUpper();
    if (!pattern.match(code).hasMatch() || m_codes.contains(code) || m_codes.size() >= maxCodes)
        return false;

    m_codes.append(code);
    emit codesChanged();
    return true;
}

bool StoredCodes::addRandom()
{
    if (m_codes.size() >= maxCodes)
        return false;

    const QString systems = "PCBU";
    auto* random = QRandomGenerator::global();
    QString code;
    do {
        const QChar system = systems.at(random->bounded(4));
        const int digits = random->bounded(0x4000);
        code = system + QString("%1").arg(digits, 4, 16, QChar('0')).toUpper();
    } while (code == "P0000" || m_codes.contains(code));

    return add(code);
}

void StoredCodes::remove(const QString& code)
{
    if (m_codes.removeOne(code))
        emit codesChanged();
}

void StoredCodes::setProtocol(int protocol)
{
    if (protocol < 1 || protocol > 9 || protocol == m_protocol)
        return;

    m_protocol = protocol;
    emit protocolChanged();
}

void StoredCodes::clear()
{
    if (m_codes.isEmpty())
        return;

    m_codes.clear();
    emit codesChanged();
}
