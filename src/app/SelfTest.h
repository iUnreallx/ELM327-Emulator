#pragma once

#include <QObject>
#include <QStringList>
#include <functional>

class QQmlApplicationEngine;
class ConnectionManager;
class EcuModel;
class LogManager;
class AppSettings;
class ValueSimulator;
class FaultSimulator;

/// Самопроверка всего приложения: `Elm327-Emulator --self-test [ru]`.
///
/// Запускает настоящий интерфейс (обычно с QT_QPA_PLATFORM=offscreen) на
/// временных настройках и проходит сценарии: все страницы и всплывающие
/// окна, режимы значений, сбои, профили, логи, Wi-Fi-сервер с настоящим
/// TCP-клиентом, последовательный порт через псевдотерминал, ошибки
/// подключения. Любое предупреждение QML — провал. Код выхода: 0 — всё
/// прошло, 1 — есть провалы. Его запускает ctest (тест `selftest`).
class SelfTest : public QObject
{
    Q_OBJECT

public:
    struct Parts {
        QQmlApplicationEngine* engine = nullptr;
        ConnectionManager* connection = nullptr;
        EcuModel* ecu = nullptr;
        LogManager* logs = nullptr;
        AppSettings* settings = nullptr;
        ValueSimulator* values = nullptr;
        FaultSimulator* faults = nullptr;
    };

    /// Перехват сообщений Qt и временные настройки. Вызывать до всего остального.
    static void prepare(const QString& language);
    /// Предупреждения QML, собранные с запуска (и при выходе).
    static QStringList qmlWarnings();

    explicit SelfTest(const Parts& parts, QObject* parent = nullptr);

    /// Пройти сценарии и выйти из приложения.
    void start();
    /// Итог после выхода, когда движок QML уже удалён. 0 — успех.
    int finish();

private:
    void run();
    void check(bool ok, const QString& what, const QString& details = {});
    void wait(int ms);
    bool waitFor(const std::function<bool()>& condition, int timeoutMs);

    void testPages();
    void testHover();
    void testOverlays();
    void testValues();
    void testProfiles();
    void testLogs();
    void testTcp();
    void testTcpErrors();
    void testFaultsOverTcp();
    void testSerial();
    void testRobustness();
    void testSettings();

    Parts m_p;
    int m_checks = 0;
    QStringList m_failures;
    QString m_lastError;
    QObject* m_root = nullptr;
    QObject* m_app = nullptr;
};
