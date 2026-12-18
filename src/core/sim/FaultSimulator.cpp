#include "FaultSimulator.h"
#include <QVariantMap>

FaultSimulator::FaultSimulator(QObject* parent)
    : QObject(parent)
{
}

QString FaultSimulator::kindName(Kind kind)
{
    switch (kind) {
    case Kind::None: return "none";
    case Kind::NoResponse: return "noResponse";
    case Kind::Disconnect: return "disconnect";
    case Kind::UnableToConnect: return "unableToConnect";
    case Kind::NoData: return "noData";
    case Kind::BusError: return "busError";
    case Kind::Truncated: return "truncated";
    case Kind::Malformed: return "malformed";
    }
    return "none";
}

FaultSimulator::Decision FaultSimulator::decide()
{
    Decision d;
    if (!m_enabled)
        return d;

    if (m_delayPercent > 0 && int(m_random.bounded(100)) < m_delayPercent) {
        d.extraDelayMs = m_delayMs;
        m_counters["delay"] += 1;
    }

    const std::pair<Kind, int> bands[] = {
        {Kind::NoResponse, m_noResponse},
        {Kind::Disconnect, m_disconnect},
        {Kind::UnableToConnect, m_unableToConnect},
        {Kind::NoData, m_noData},
        {Kind::BusError, m_busError},
        {Kind::Truncated, m_truncated},
        {Kind::Malformed, m_malformed},
    };
    const int roll = int(m_random.bounded(100));
    int edge = 0;
    for (const auto& [kind, percent] : bands) {
        edge += percent;
        if (roll < edge) {
            d.kind = kind;
            break;
        }
    }

    if (d.kind != Kind::None) {
        m_counters[kindName(d.kind)] += 1;
        emit faultInjected(kindName(d.kind));
    }
    if (d.kind != Kind::None || d.extraDelayMs > 0)
        emit countersChanged();
    return d;
}

QString FaultSimulator::busErrorText(int protocol)
{
    static const QStringList can = {"CAN ERROR", "BUFFER FULL", "DATA ERROR", "<RX ERROR"};
    static const QStringList legacy = {"BUS ERROR", "BUS BUSY", "DATA ERROR", "FB ERROR"};
    const QStringList& list = protocol >= 6 ? can : legacy;
    return list.at(int(m_random.bounded(list.size())));
}

QByteArray FaultSimulator::truncate(const QByteArray& response)
{
    QByteArray body = response;
    if (body.endsWith('>'))
        body.chop(1);
    while (body.endsWith('\r') || body.endsWith('\n'))
        body.chop(1);
    if (body.size() <= 1)
        return body;
    // хотя бы один символ остаётся, хотя бы один пропадает
    return body.left(1 + int(m_random.bounded(body.size() - 1)));
}

QByteArray FaultSimulator::corrupt(const QByteArray& response, int skipPrefix)
{
    QList<int> positions;
    for (int i = qMax(0, skipPrefix); i < response.size(); ++i) {
        const char c = response.at(i);
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))
            positions.append(i);
    }
    if (positions.isEmpty())
        return response;

    static const QByteArray junk = "0123456789ABCDEFGXZ?#";
    QByteArray out = response;
    const int pos = positions.at(int(m_random.bounded(positions.size())));
    char c;
    do {
        c = junk.at(int(m_random.bounded(junk.size())));
    } while (c == out.at(pos));
    out[pos] = c;
    return out;
}

void FaultSimulator::resetCounters()
{
    if (m_counters.isEmpty())
        return;
    m_counters.clear();
    emit countersChanged();
}

void FaultSimulator::clearAll()
{
    m_delayPercent = m_noResponse = m_disconnect = m_unableToConnect = 0;
    m_noData = m_busError = m_truncated = m_malformed = 0;
    emit changed();
}

int FaultSimulator::totalPercent() const
{
    return m_noResponse + m_disconnect + m_unableToConnect + m_noData
           + m_busError + m_truncated + m_malformed;
}

QVariantMap FaultSimulator::counters() const
{
    QVariantMap map;
    for (auto it = m_counters.begin(); it != m_counters.end(); ++it)
        map.insert(it.key(), it.value());
    return map;
}

void FaultSimulator::setInt(int& field, int value, int min, int max)
{
    value = qBound(min, value, max);
    if (field == value)
        return;
    field = value;
    emit changed();
}

void FaultSimulator::setEnabled(bool v)
{
    if (m_enabled == v)
        return;
    m_enabled = v;
    emit changed();
}

void FaultSimulator::setDelayPercent(int v) { setInt(m_delayPercent, v, 0, 100); }
void FaultSimulator::setDelayMs(int v) { setInt(m_delayMs, v, 0, 60000); }
void FaultSimulator::setNoResponsePercent(int v) { setInt(m_noResponse, v, 0, 100); }
void FaultSimulator::setDisconnectPercent(int v) { setInt(m_disconnect, v, 0, 100); }
void FaultSimulator::setOutageMs(int v) { setInt(m_outageMs, v, 0, 60000); }
void FaultSimulator::setUnableToConnectPercent(int v) { setInt(m_unableToConnect, v, 0, 100); }
void FaultSimulator::setNoDataPercent(int v) { setInt(m_noData, v, 0, 100); }
void FaultSimulator::setBusErrorPercent(int v) { setInt(m_busError, v, 0, 100); }
void FaultSimulator::setTruncatedPercent(int v) { setInt(m_truncated, v, 0, 100); }
void FaultSimulator::setMalformedPercent(int v) { setInt(m_malformed, v, 0, 100); }
