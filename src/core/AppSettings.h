#pragma once

#include <QObject>
#include <QString>

class DelayManager;
class FaultSimulator;
class ValueSimulator;
class ConnectionManager;

/// Настройки эмулятора между запусками (QSettings): задержки, сбои, режим
/// и пределы значений, скорость порта, автозапуск, язык.
///
/// Включённая имитация сбоев не сохраняется: после перезапуска сбои
/// выключены, чтобы не искать потом, «почему адаптер врёт».
/// Состояние подключения (режим, адрес, порт) хранит QML (AppState.qml),
/// тему — Main.qml, профиль машины — EcuModel.
class AppSettings : public QObject {
    Q_OBJECT
    /// Запускать сервер при старте приложения (с последними настройками подключения).
    Q_PROPERTY(bool autoStart READ autoStart WRITE setAutoStart NOTIFY autoStartChanged)
    /// "" — язык системы, "en", "ru". Применяется после перезапуска.
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    /// Язык, с которым приложение запущено сейчас.
    Q_PROPERTY(QString activeLanguage READ activeLanguage CONSTANT)
    Q_PROPERTY(QString filePath READ filePath CONSTANT)

public:
    AppSettings(DelayManager* delay, FaultSimulator* faults, ValueSimulator* values,
                ConnectionManager* connection, QObject* parent = nullptr);

    /// Прочитать сохранённое и применить; дальше всё сохраняется само.
    void restore();

    /// Язык из настроек — до создания интерфейса (для QTranslator).
    static QString savedLanguage();

    bool autoStart() const { return m_autoStart; }
    void setAutoStart(bool on);
    QString language() const { return m_language; }
    void setLanguage(const QString& language);
    QString activeLanguage() const { return m_activeLanguage; }
    void setActiveLanguage(const QString& language) { m_activeLanguage = language; }
    QString filePath() const;

    /// Всё по умолчанию: задержки, сбои, режимы, пределы, скорость порта,
    /// автозапуск, язык. QML сбрасывает своё сам (AppState.resetDefaults).
    Q_INVOKABLE void resetAll();

    /// Перезапустить приложение (чтобы применить язык).
    Q_INVOKABLE void restartApp();

signals:
    void autoStartChanged();
    void languageChanged();

private:
    void connectSaving();
    void saveDelay();
    void saveFaults();
    void saveValues();
    void saveConnection();

    DelayManager* m_delay;
    FaultSimulator* m_faults;
    ValueSimulator* m_values;
    ConnectionManager* m_connection;
    bool m_autoStart = false;
    QString m_language;
    QString m_activeLanguage = "en";
    bool m_loading = false;
};
