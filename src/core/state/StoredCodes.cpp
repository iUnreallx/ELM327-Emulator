#include "StoredCodes.h"
#include <QRegularExpression>
#include <QRandomGenerator>

namespace {
bool addTo(QStringList& list, const QString& input, int limit)
{
    const QString code = StoredCodes::normalize(input);
    if (code.isEmpty() || list.contains(code) || list.size() >= limit)
        return false;
    list.append(code);
    return true;
}

QStringList validList(const QStringList& codes, int limit)
{
    QStringList out;
    for (const QString& code : codes)
        addTo(out, code, limit);
    return out;
}
}

QString StoredCodes::normalize(const QString& input)
{
    static const QRegularExpression pattern("^[PCBU][0-3][0-9A-F]{3}$");
    const QString code = input.trimmed().toUpper();
    return pattern.match(code).hasMatch() ? code : QString();
}

bool StoredCodes::add(const QString& input)
{
    if (!addTo(m_codes, input, maxCodes))
        return false;
    emit codesChanged();
    return true;
}

bool StoredCodes::addRandom(bool pending)
{
    const QStringList& list = pending ? m_pending : m_codes;
    if (list.size() >= maxCodes)
        return false;

    const QString systems = "PCBU";
    auto* random = QRandomGenerator::global();
    QString code;
    do {
        const QChar system = systems.at(random->bounded(4));
        const int digits = random->bounded(0x4000);
        code = system + QString("%1").arg(digits, 4, 16, QChar('0')).toUpper();
    } while (code == "P0000" || list.contains(code));

    return pending ? addPending(code) : add(code);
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

void StoredCodes::setCodes(const QStringList& codes)
{
    const QStringList next = validList(codes, maxCodes);
    if (next == m_codes)
        return;
    m_codes = next;
    emit codesChanged();
}

void StoredCodes::clear()
{
    if (m_codes.isEmpty())
        return;

    m_codes.clear();
    emit codesChanged();
}

bool StoredCodes::addPending(const QString& input)
{
    if (!addTo(m_pending, input, maxCodes))
        return false;
    emit pendingChanged();
    return true;
}

void StoredCodes::removePending(const QString& code)
{
    if (m_pending.removeOne(code))
        emit pendingChanged();
}

void StoredCodes::setPending(const QStringList& codes)
{
    const QStringList next = validList(codes, maxCodes);
    if (next == m_pending)
        return;
    m_pending = next;
    emit pendingChanged();
}

void StoredCodes::clearAll()
{
    clear();
    if (!m_pending.isEmpty()) {
        m_pending.clear();
        emit pendingChanged();
    }
}
