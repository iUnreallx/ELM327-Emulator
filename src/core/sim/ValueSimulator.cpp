#include "ValueSimulator.h"
#include "src/core/obd/PidTable.h"
#include <QtMath>

namespace {
constexpr int tickMs = 50;

// PID, которые в режиме Random не трогаем: это не измерения, а сведения
// о машине или счётчики (в режиме Drive счётчики растут сами).
const QSet<int> steadyPids = {0x1C, 0x51, 0x1F, 0x21, 0x31};

/// Плавное начало и конец перехода.
double ease(double x)
{
    x = qBound(0.0, x, 1.0);
    return x < 0.5 ? 4 * x * x * x : 1 - qPow(-2 * x + 2, 3) / 2;
}
}

ValueSimulator::ValueSimulator(QObject* parent)
    : QObject(parent)
{
    m_timer.setInterval(tickMs);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        const int ms = m_clock.isValid() ? int(qMin<qint64>(m_clock.restart(), 500)) : tickMs;
        if (!m_clock.isValid())
            m_clock.start();
        tick(ms);
    });
}

void ValueSimulator::setAccess(Getter getter, Setter setter)
{
    m_get = std::move(getter);
    m_set = std::move(setter);
}

void ValueSimulator::setPids(const QList<int>& pids)
{
    m_pids = pids;
    // цели для PID, которых у машины больше нет, не нужны
    for (auto it = m_glides.begin(); it != m_glides.end();) {
        if (!m_pids.contains(it.key()) && !animated(it.key()))
            it = m_glides.erase(it);
        else
            ++it;
    }
    m_nextRandom.clear();
}

void ValueSimulator::setMode(int mode)
{
    mode = qBound(int(Manual), mode, int(Drive));
    if (m_mode == mode)
        return;
    m_mode = mode;
    m_nextRandom.clear();
    if (m_mode == Drive) {
        m_runTime = get(0x1F);
        m_distance = get(0x31);
    }
    updateTimer();
    emit modeChanged();
}

void ValueSimulator::setTransitionMs(int ms)
{
    ms = qBound(0, ms, 10000);
    if (m_transitionMs == ms)
        return;
    m_transitionMs = ms;
    emit transitionMsChanged();
}

// ── пределы ──

double ValueSimulator::rangeMin(int pid) const
{
    if (m_ranges.contains(pid))
        return m_ranges.value(pid).first;
    const PidDef* def = PidTable::find(pid);
    return def ? def->min : 0;
}

double ValueSimulator::rangeMax(int pid) const
{
    if (m_ranges.contains(pid))
        return m_ranges.value(pid).second;
    const PidDef* def = PidTable::find(pid);
    return def ? def->max : 0;
}

QVariantMap ValueSimulator::range(int pid) const
{
    const PidDef* def = PidTable::find(pid);
    return {
        {"min", rangeMin(pid)},
        {"max", rangeMax(pid)},
        {"sae_min", def ? def->min : 0},
        {"sae_max", def ? def->max : 0},
        {"custom", m_ranges.contains(pid)},
    };
}

void ValueSimulator::setRange(int pid, double min, double max)
{
    const PidDef* def = PidTable::find(pid);
    if (!def)
        return;
    min = qBound(def->min, min, def->max);
    max = qBound(def->min, max, def->max);
    if (min > max)
        std::swap(min, max);

    if (qFuzzyCompare(min + 1, def->min + 1) && qFuzzyCompare(max + 1, def->max + 1)) {
        resetRange(pid);
        return;
    }
    const auto next = qMakePair(min, max);
    if (m_ranges.value(pid, qMakePair(def->min, def->max)) == next)
        return;
    m_ranges.insert(pid, next);

    // текущее значение и цель — внутрь новых пределов
    if (m_glides.contains(pid))
        m_glides[pid].to = qBound(min, m_glides[pid].to, max);
    const double v = get(pid);
    if (v < min || v > max)
        set(pid, qBound(min, v, max));
    m_nextRandom.remove(pid);
    emit rangesChanged();
}

void ValueSimulator::resetRange(int pid)
{
    if (m_ranges.remove(pid) > 0) {
        m_nextRandom.remove(pid);
        emit rangesChanged();
    }
}

void ValueSimulator::resetRanges()
{
    if (m_ranges.isEmpty())
        return;
    m_ranges.clear();
    m_nextRandom.clear();
    emit rangesChanged();
}

QVariantMap ValueSimulator::customRanges() const
{
    QVariantMap map;
    for (auto it = m_ranges.begin(); it != m_ranges.end(); ++it)
        map.insert(QString("%1").arg(it.key(), 2, 16, QChar('0')).toUpper(),
                   QVariantList{it.value().first, it.value().second});
    return map;
}

void ValueSimulator::setCustomRanges(const QVariantMap& ranges)
{
    for (auto it = ranges.begin(); it != ranges.end(); ++it) {
        const QVariantList pair = it.value().toList();
        const int pid = pidFromKey(it.key());
        if (pid >= 0 && pair.size() == 2)
            setRange(pid, pair.at(0).toDouble(), pair.at(1).toDouble());
    }
}

// ── переходы ──

int ValueSimulator::pidFromKey(const QVariant& key)
{
    if (key.typeId() == QMetaType::Int || key.typeId() == QMetaType::Double
        || key.typeId() == QMetaType::LongLong)
        return key.toInt();

    static const QHash<QString, int> legacy = {
        {"coolantTemp", 0x05}, {"engineLoad", 0x04}, {"throttlePosition", 0x11},
    };
    const QString text = key.toString();
    if (legacy.contains(text))
        return legacy.value(text);
    return PidTable::parsePid(text);
}

void ValueSimulator::glideTo(const QVariantMap& targets)
{
    for (auto it = targets.begin(); it != targets.end(); ++it) {
        const int pid = pidFromKey(it.key());
        if (pid < 0 || !PidTable::find(pid))
            continue;
        startGlide(pid, it.value().toDouble(), m_transitionMs);
    }
    updateTimer();
}

void ValueSimulator::cancelGlide(int pid)
{
    m_glides.remove(pid);
    m_nextRandom.remove(pid);
    updateTimer();
}

void ValueSimulator::startGlide(int pid, double target, int duration)
{
    target = qBound(rangeMin(pid), target, rangeMax(pid));
    if (duration <= 0) {
        m_glides.remove(pid);
        set(pid, target);
        return;
    }
    m_glides.insert(pid, Glide{get(pid), target, 0, duration});
}

// ── шаг ──

void ValueSimulator::tick(int ms)
{
    if (ms <= 0)
        return;
    if (m_mode == Random)
        stepRandom(ms);
    if (m_mode == Drive)
        stepDrive(ms);
    stepGlides(ms);
    updateTimer();
}

void ValueSimulator::stepGlides(int ms)
{
    for (auto it = m_glides.begin(); it != m_glides.end();) {
        Glide& g = it.value();
        g.elapsed += ms;
        const double k = ease(double(g.elapsed) / g.duration);
        set(it.key(), g.from + (g.to - g.from) * k);
        if (g.elapsed >= g.duration)
            it = m_glides.erase(it);
        else
            ++it;
    }
}

bool ValueSimulator::animated(int pid) const
{
    // шесть основных параметров есть на карточках всегда
    static const QSet<int> cards = {0x04, 0x05, 0x0C, 0x0D, 0x11, 0x42};
    return m_pids.contains(pid) || cards.contains(pid);
}

void ValueSimulator::stepRandom(int ms)
{
    QList<int> pids = m_pids;
    for (int pid : {0x04, 0x05, 0x0C, 0x0D, 0x11, 0x42})
        if (!pids.contains(pid))
            pids.append(pid);

    const int base = qMax(m_transitionMs, 300);
    for (int pid : pids) {
        if (steadyPids.contains(pid) || !PidTable::find(pid))
            continue;
        int& left = m_nextRandom[pid];
        if (!m_nextRandom.contains(pid) || left == 0)
            left = int(m_random.bounded(base * 2));   // не все сразу
        left -= ms;
        if (left > 0 || m_glides.contains(pid))
            continue;

        const double lo = rangeMin(pid), hi = rangeMax(pid);
        const double target = lo + m_random.generateDouble() * (hi - lo);
        const int duration = base + int(m_random.bounded(base * 2));
        startGlide(pid, target, duration);
        left = duration + int(m_random.bounded(base * 3));
    }
}

void ValueSimulator::stepDrive(int ms)
{
    const double dt = ms / 1000.0;
    m_driveT += dt;
    const double t = m_driveT;

    // интенсивность поездки 0…1: разгоны, круиз, торможения
    const double f = qBound(0.0, 0.32 + 0.27 * qSin(t * 0.33) + 0.09 * qSin(t * 1.02)
                                     + 0.04 * qSin(t * 2.4), 1.0);

    auto put = [this](int pid, double v) {
        if (m_glides.contains(pid))
            return;   // ведём к сценарию — не мешаем
        set(pid, qBound(rangeMin(pid), v, rangeMax(pid)));
    };

    const double sLo = rangeMin(0x0D), sHi = qMin(rangeMax(0x0D), 200.0);
    const double speed = sLo + f * qMax(0.0, sHi - sLo);
    put(0x0D, qRound(speed));

    // передача по скорости, обороты внутри передачи
    const double gearSpeed[] = {0, 20, 40, 65, 95, 130, 1e9};
    int gear = 1;
    while (gear < 6 && speed > gearSpeed[gear])
        ++gear;
    const double inGear = (speed - gearSpeed[gear - 1]) / (qMin(gearSpeed[gear], 200.0) - gearSpeed[gear - 1]);
    const double rpm = speed < 2 ? 800 + 40 * qSin(t * 3)
                                 : 1300 + 1900 * qBound(0.0, inGear, 1.0) + 150 * qSin(t * 4);
    put(0x0C, qRound(rpm / 10) * 10);

    const double throttle = qBound(0.0, 8 + 55 * f + 10 * qSin(t * 2.1), 100.0);
    const double load = qBound(0.0, 18 + 0.55 * throttle + 6 * qSin(t * 1.7), 100.0);
    put(0x11, qRound(throttle));
    put(0x04, qRound(load));

    const double maf = rpm * load * 0.00022;              // г/с, двигатель ~2 л
    put(0x10, qRound(maf * 100) / 100.0);
    put(0x0B, qRound(28 + load * 0.72));                  // кПа
    put(0x0E, qRound((24 - load * 0.12 + rpm * 0.0015) * 2) / 2.0);
    put(0x5E, qRound(maf * 0.331 * 20) / 20.0);           // л/ч: MAF / 14.7 / 740 * 3600
    put(0x06, qRound(2.5 * qSin(t * 0.9) * 128 / 100) * 100 / 128.0);

    // медленные: прогрев, генератор, воздух на впуске, масло
    auto approach = [&](int pid, double target, double rate) {
        const double v = get(pid);
        put(pid, v + (target - v) * qMin(1.0, rate * dt));
    };
    approach(0x05, 90 + 4 * qSin(t * 0.07) + 6 * f, 0.08);
    approach(0x5C, 95 + 10 * f, 0.03);
    approach(0x0F, 28 + 8 * (1 - f), 0.05);
    put(0x42, qRound((13.9 + 0.25 * qSin(t * 0.9)) * 100) / 100.0);

    // счётчики: время работы мотора и пробег после сброса кодов
    m_runTime += dt;
    put(0x1F, qFloor(m_runTime + 1e-6));
    m_distance += speed * dt / 3600.0;
    put(0x31, qFloor(m_distance + 1e-6));
    // топливо: литр на ~10 км при баке 50 л
    const double fuel = get(0x2F) - speed * dt / 3600.0 * 0.2;
    put(0x2F, fuel < rangeMin(0x2F) + 1 ? rangeMax(0x2F) : fuel);
}

double ValueSimulator::get(int pid) const
{
    return m_get ? m_get(pid) : 0;
}

void ValueSimulator::set(int pid, double value)
{
    if (m_set)
        m_set(pid, value);
}

void ValueSimulator::setTimerEnabled(bool on)
{
    m_timerEnabled = on;
    updateTimer();
}

void ValueSimulator::updateTimer()
{
    const bool need = m_timerEnabled && (m_mode != Manual || !m_glides.isEmpty());
    if (need && !m_timer.isActive()) {
        m_clock.restart();
        m_timer.start();
    } else if (!need && m_timer.isActive()) {
        m_timer.stop();
        m_clock.invalidate();
    }
}
