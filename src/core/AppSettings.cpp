#include "AppSettings.h"
#include "ConnectionManager.h"
#include "DelayManager.h"
#include "sim/FaultSimulator.h"
#include "sim/ValueSimulator.h"
#include <QCoreApplication>
#include <QProcess>
#include <QSettings>

namespace {
// поля FaultSimulator, которые сохраняем (кроме enabled)
const char* const faultFields[] = {
    "delayPercent", "delayMs", "noResponsePercent", "disconnectPercent", "outageMs",
    "unableToConnectPercent", "noDataPercent", "busErrorPercent", "truncatedPercent",
    "malformedPercent",
};
}

AppSettings::AppSettings(DelayManager* delay, FaultSimulator* faults, ValueSimulator* values,
                         ConnectionManager* connection, QObject* parent)
    : QObject(parent), m_delay(delay), m_faults(faults), m_values(values), m_connection(connection)
{
}

QString AppSettings::savedLanguage()
{
    return QSettings().value("app/language").toString();
}

QString AppSettings::filePath() const
{
    return QSettings().fileName();
}

void AppSettings::restore()
{
    m_loading = true;
    QSettings s;

    m_autoStart = s.value("app/autoStart", false).toBool();
    m_language = s.value("app/language").toString();

    if (m_delay) {
        m_delay->setAtDelay(s.value("delay/at", m_delay->atDelay()).toInt());
        m_delay->setObdDelay(s.value("delay/obd", m_delay->obdDelay()).toInt());
        m_delay->setJitter(s.value("delay/jitter", m_delay->jitter()).toInt());
    }
    if (m_faults) {
        for (const char* field : faultFields) {
            const QString key = QString("faults/") + field;
            if (s.contains(key))
                m_faults->setProperty(field, s.value(key).toInt());
        }
    }
    if (m_values) {
        m_values->setTransitionMs(s.value("values/transitionMs", m_values->transitionMs()).toInt());
        m_values->setCustomRanges(s.value("values/ranges").toMap());
        m_values->setMode(s.value("values/mode", 0).toInt());
    }
    if (m_connection) {
        m_connection->setBaudRate(s.value("connection/baudRate", 38400).toInt());
        m_connection->setBleName(s.value("connection/bleName", "OBDII").toString());
        m_connection->setBleLayout(s.value("connection/bleLayout", 0).toInt());
    }

    m_loading = false;
    connectSaving();
}

void AppSettings::connectSaving()
{
    if (m_delay) {
        connect(m_delay, &DelayManager::atDelayChanged, this, &AppSettings::saveDelay, Qt::UniqueConnection);
        connect(m_delay, &DelayManager::obdDelayChanged, this, &AppSettings::saveDelay, Qt::UniqueConnection);
        connect(m_delay, &DelayManager::jitterChanged, this, &AppSettings::saveDelay, Qt::UniqueConnection);
    }
    if (m_faults)
        connect(m_faults, &FaultSimulator::changed, this, &AppSettings::saveFaults, Qt::UniqueConnection);
    if (m_values) {
        connect(m_values, &ValueSimulator::modeChanged, this, &AppSettings::saveValues, Qt::UniqueConnection);
        connect(m_values, &ValueSimulator::transitionMsChanged, this, &AppSettings::saveValues, Qt::UniqueConnection);
        connect(m_values, &ValueSimulator::rangesChanged, this, &AppSettings::saveValues, Qt::UniqueConnection);
    }
    if (m_connection) {
        connect(m_connection, &ConnectionManager::baudRateChanged, this, &AppSettings::saveConnection, Qt::UniqueConnection);
        connect(m_connection, &ConnectionManager::bleChanged, this, &AppSettings::saveConnection, Qt::UniqueConnection);
    }
}

void AppSettings::saveDelay()
{
    if (m_loading || !m_delay)
        return;
    QSettings s;
    s.setValue("delay/at", m_delay->atDelay());
    s.setValue("delay/obd", m_delay->obdDelay());
    s.setValue("delay/jitter", m_delay->jitter());
}

void AppSettings::saveFaults()
{
    if (m_loading || !m_faults)
        return;
    QSettings s;
    for (const char* field : faultFields)
        s.setValue(QString("faults/") + field, m_faults->property(field));
}

void AppSettings::saveValues()
{
    if (m_loading || !m_values)
        return;
    QSettings s;
    s.setValue("values/mode", m_values->mode());
    s.setValue("values/transitionMs", m_values->transitionMs());
    s.setValue("values/ranges", m_values->customRanges());
}

void AppSettings::saveConnection()
{
    if (m_loading || !m_connection)
        return;
    QSettings s;
    s.setValue("connection/baudRate", m_connection->baudRate());
    s.setValue("connection/bleName", m_connection->bleName());
    s.setValue("connection/bleLayout", m_connection->bleLayout());
}

void AppSettings::setAutoStart(bool on)
{
    if (m_autoStart == on)
        return;
    m_autoStart = on;
    QSettings().setValue("app/autoStart", on);
    emit autoStartChanged();
}

void AppSettings::setLanguage(const QString& language)
{
    if (m_language == language)
        return;
    m_language = language;
    QSettings().setValue("app/language", language);
    emit languageChanged();
}

void AppSettings::resetAll()
{
    m_loading = true;
    if (m_delay) {
        m_delay->setAtDelay(500);
        m_delay->setObdDelay(50);
        m_delay->setJitter(0);
    }
    if (m_faults) {
        m_faults->setEnabled(false);
        m_faults->clearAll();
        m_faults->setDelayMs(2000);
        m_faults->setOutageMs(3000);
        m_faults->resetCounters();
    }
    if (m_values) {
        m_values->setMode(0);
        m_values->setTransitionMs(1200);
        m_values->resetRanges();
    }
    if (m_connection) {
        m_connection->setBaudRate(38400);
        m_connection->setBleName("OBDII");
        m_connection->setBleLayout(0);
    }
    m_loading = false;

    QSettings s;
    for (const char* group : {"delay", "faults", "values", "connection"})
        s.remove(group);
    setAutoStart(false);
    setLanguage(QString());
}

void AppSettings::restartApp()
{
    const QStringList args = QCoreApplication::arguments().mid(1);
    if (QProcess::startDetached(QCoreApplication::applicationFilePath(), args))
        QCoreApplication::quit();
}
