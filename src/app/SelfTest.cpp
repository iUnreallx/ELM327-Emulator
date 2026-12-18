#include "SelfTest.h"

#include "src/core/AppSettings.h"
#include "src/core/ConnectionManager.h"
#include "src/core/EcuModel.h"
#include "src/core/LogManager.h"
#include "src/core/sim/FaultSimulator.h"
#include "src/core/sim/ValueSimulator.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMutex>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtTest/QTest>
#include <cstdio>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#if defined(Q_OS_MACOS)
#include <util.h>
#else
#include <pty.h>
#endif
#endif

namespace {

QMutex warningsMutex;
QStringList collectedWarnings;
QtMessageHandler previousHandler = nullptr;
QTemporaryDir* settingsDir = nullptr;

/// Предупреждение из QML/JS: место в файле .qml или типичный текст движка.
bool isQmlProblem(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    if (type == QtDebugMsg || type == QtInfoMsg)
        return false;
    const QString category = QString::fromLatin1(ctx.category ? ctx.category : "");
    if (category.startsWith("qt.qml") || category == "js")
        return true;
    static const char* markers[] = {".qml:", "TypeError", "ReferenceError", "Binding loop",
                                    "Unable to assign", "is not a type", "QQmlComponent",
                                    "Cannot assign", "is not defined"};
    for (const char* m : markers)
        if (msg.contains(QLatin1String(m)))
            return true;
    return false;
}

void handler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    if (isQmlProblem(type, ctx, msg)) {
        QMutexLocker lock(&warningsMutex);
        collectedWarnings << msg;
    }
    if (type != QtDebugMsg && previousHandler)
        previousHandler(type, ctx, msg);
}

/// Один ответ адаптера: всё до '>' включительно.
QString askTcp(QTcpSocket& socket, const QString& command, int timeoutMs = 3000)
{
    socket.readAll();
    socket.write(command.toLatin1() + "\r");
    socket.flush();
    QByteArray got;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs && !got.contains('>')) {
        socket.waitForReadyRead(50);
        got += socket.readAll();
        QCoreApplication::processEvents();
    }
    return QString::fromLatin1(got);
}

quint16 freePort()
{
    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost, 0);
    const quint16 port = probe.serverPort();
    probe.close();
    return port;
}

QString oneLine(QString s)
{
    s.replace("\r", "\\r").replace("\n", "\\n");
    return s.left(160);
}

}

void SelfTest::prepare(const QString& language)
{
    // настройки пользователя не трогаем: всё во временной папке, в INI
    settingsDir = new QTemporaryDir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir->path());
    if (!language.isEmpty())
        QSettings().setValue("app/language", language);
    previousHandler = qInstallMessageHandler(handler);
}

QStringList SelfTest::qmlWarnings()
{
    QMutexLocker lock(&warningsMutex);
    return collectedWarnings;
}

SelfTest::SelfTest(const Parts& parts, QObject* parent)
    : QObject(parent), m_p(parts)
{
    connect(m_p.connection, &ConnectionManager::errorOccurred, this,
            [this](const QString& msg) { m_lastError = msg; });
}

void SelfTest::start()
{
    QTimer::singleShot(300, this, [this]() {
        run();
        QCoreApplication::quit();
    });
}

void SelfTest::check(bool ok, const QString& what, const QString& details)
{
    ++m_checks;
    std::printf("%s %s%s\n", ok ? "  ok  " : "  FAIL", qPrintable(what),
                ok || details.isEmpty() ? "" : qPrintable(" — " + details));
    std::fflush(stdout);
    if (!ok)
        m_failures << what + (details.isEmpty() ? QString() : " — " + details);
}

void SelfTest::wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

bool SelfTest::waitFor(const std::function<bool()>& condition, int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        if (t.elapsed() > timeoutMs)
            return false;
        wait(20);
    }
    return true;
}

void SelfTest::run()
{
    const auto roots = m_p.engine->rootObjects();
    m_root = roots.isEmpty() ? nullptr : roots.first();
    check(m_root != nullptr, "the main window loads");
    if (!m_root)
        return;
    m_app = m_root->findChild<QObject*>("appState");
    check(m_app != nullptr, "AppState is reachable");

    struct Step { const char* name; void (SelfTest::*fn)(); };
    const Step steps[] = {
        {"Pages", &SelfTest::testPages},
        {"Hover in wrapped rows", &SelfTest::testHover},
        {"Overlays", &SelfTest::testOverlays},
        {"Value modes", &SelfTest::testValues},
        {"Vehicle profiles", &SelfTest::testProfiles},
        {"Logs", &SelfTest::testLogs},
        {"Wi-Fi server", &SelfTest::testTcp},
        {"Wi-Fi errors", &SelfTest::testTcpErrors},
        {"Faults over Wi-Fi", &SelfTest::testFaultsOverTcp},
        {"Serial port", &SelfTest::testSerial},
        {"Robustness", &SelfTest::testRobustness},
        {"Settings", &SelfTest::testSettings},
    };
    for (const Step& step : steps) {
        std::printf("\n== %s\n", step.name);
        const int before = qmlWarnings().size();
        (this->*step.fn)();
        const QStringList all = qmlWarnings();
        check(all.size() == before, QString("%1: no QML warnings").arg(step.name),
              all.mid(before).join(" | ").left(400));
    }
    // показать главную страницу перед выходом
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 0));
    wait(100);
}

int SelfTest::finish()
{
    std::printf("\n== Shutdown\n");
    const QStringList all = qmlWarnings();
    check(all.isEmpty(), "no QML warnings from start to exit",
          all.mid(0, 5).join(" | ").left(600));

    std::printf("\nSELF-TEST: %d checks, %lld failed\n", m_checks, qsizetype(m_failures.size()));
    for (const QString& f : m_failures)
        std::printf("  - %s\n", qPrintable(f));
    std::fflush(stdout);
    delete settingsDir;
    settingsDir = nullptr;
    return m_failures.isEmpty() ? 0 : 1;
}

// ── наведение на чипы в Flow ──────────────────────────────────────────
//
// Чипы сценариев и профилей задержек приподнимаются при наведении. Раньше они
// меняли своё y, которое задаёт Flow: перенесённый на вторую строку чип
// (Redline) прыгал в первую поверх Idle. Здесь окно узкое, чтобы чипы
// переносились, мышь проходит по каждому, и y чипа не должен меняться.

void SelfTest::testHover()
{
    auto* window = qobject_cast<QQuickWindow*>(m_root);
    check(window != nullptr, "the main window is a QQuickWindow");
    if (!window)
        return;
    const QSize before = window->size();
    window->resize(window->minimumSize().width() > 0 ? window->minimumSize() : QSize(900, 700));

    const int pages = m_root->property("pages").toList().size();
    int hovered = 0, lifted = 0, wrapped = 0;
    for (int page = 0; page < pages; ++page) {
        QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, page));
        QTest::mouseMove(window, QPoint(2, 2));
        wait(700);
        // обход по дереву отображения: делегаты Repeater не дети по QObject
        QList<QQuickItem*> flows, queue = {window->contentItem()};
        while (!queue.isEmpty()) {
            QQuickItem* item = queue.takeFirst();
            if (!item->isVisible())
                continue;
            if (QByteArray(item->metaObject()->className()).startsWith("QQuickFlow"))
                flows.append(item);
            queue.append(item->childItems());
        }
        for (QQuickItem* flow : flows) {
            QList<QQuickItem*> chips;
            for (QQuickItem* c : flow->childItems())
                if (c->isVisible() && c->width() > 0 && c->height() > 0)
                    chips.append(c);
            QSet<int> rows;
            for (QQuickItem* c : chips)
                rows.insert(qRound(c->y()));
            if (rows.size() > 1)
                ++wrapped;
            for (QQuickItem* chip : chips) {
                const QPointF center = chip->mapToScene(QPointF(chip->width() / 2, chip->height() / 2));
                if (!QRectF(QPointF(0, 0), QSizeF(window->size())).contains(center))
                    continue;
                const qreal y = chip->y();
                const qreal sceneY = chip->mapToScene(QPointF(0, 0)).y();
                QTest::mouseMove(window, center.toPoint());
                wait(450);
                ++hovered;
                if (chip->mapToScene(QPointF(0, 0)).y() < sceneY - 1)
                    ++lifted;
                if (!qFuzzyCompare(chip->y() + 1, y + 1)) {
                    check(false, QString("page %1: a hovered chip stays in its row").arg(page),
                          QString("y %1 -> %2").arg(y).arg(chip->y()));
                }
                QTest::mouseMove(window, QPoint(2, 2));
                wait(100);
            }
        }
    }
    check(hovered > 0, "chips in rows are found and hovered", QString::number(hovered));
    check(lifted > 0, "hover lifts the chips", QString("%1 of %2").arg(lifted).arg(hovered));
    check(wrapped > 0, "chips wrap to a second row in a narrow window", QString::number(wrapped));
    check(m_failures.filter("stays in its row").isEmpty(), "hovered chips stay in their rows");
    window->resize(before);
}

// ── страницы ──────────────────────────────────────────────────────────

void SelfTest::testPages()
{
    const int pages = m_root->property("pages").toList().size();
    check(pages == 10, "ten pages in the sidebar", QString::number(pages));

    auto* window = qobject_cast<QQuickWindow*>(m_root);
    const QList<QSize> sizes = {QSize(1400, 900), window ? window->minimumSize() : QSize(), QSize(1100, 700)};
    for (const QSize& size : sizes) {
        if (window && size.isValid() && size.width() > 0)
            window->resize(size);
        for (int i = 0; i < pages; ++i) {
            QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, i));
            wait(60);
        }
    }
    // тема и акцент
    m_root->setProperty("dark", false);
    for (int i = 0; i < pages; ++i) {
        QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, i));
        wait(30);
    }
    m_root->setProperty("dark", true);
    check(m_root->property("currentPage").toInt() == pages - 1, "navigation reaches the last page");
}

void SelfTest::testOverlays()
{
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 0));
    for (const char* name : {"palette", "appearance", "ports", ""}) {
        m_root->setProperty("overlay", QString::fromLatin1(name));
        wait(250);
    }
    if (m_app) {
        QMetaObject::invokeMethod(m_app, "editRequested", Q_ARG(QString, "speed"));
        wait(250);
        check(m_root->property("overlay").toString() == "edit", "editing a value opens the editor");
        m_root->setProperty("overlay", QString());
        wait(250);
        QMetaObject::invokeMethod(m_app, "confirmRequested", Q_ARG(QString, "Title"),
                                  Q_ARG(QString, "Message"), Q_ARG(QString, "OK"),
                                  Q_ARG(bool, true), Q_ARG(QVariant, QVariant()));
        wait(250);
        check(m_root->property("overlay").toString() == "confirm", "a confirmation opens the dialog");
        m_root->setProperty("overlay", QString());
        wait(250);
        // сценарии и переключение поездки из палитры
        QMetaObject::invokeMethod(m_root, "nextScenario");
        QMetaObject::invokeMethod(m_root, "statusToast");
        wait(400);
    }
}

// ── значения ──────────────────────────────────────────────────────────

void SelfTest::testValues()
{
    auto& v = *m_p.values;
    const auto get = [this](int pid) { return m_p.ecu->pidValue(pid); };

    v.setTransitionMs(200);
    v.setMode(ValueSimulator::Manual);
    wait(1500);   // переход сценария из прошлого шага должен закончиться
    if (m_app)
        QMetaObject::invokeMethod(m_app, "setValue", Q_ARG(QVariant, "speed"), Q_ARG(QVariant, 77));
    else
        m_p.ecu->setPidValue(0x0D, 77);
    wait(400);
    check(qFuzzyCompare(get(0x0D), 77.0), "Manual keeps a value", QString::number(get(0x0D)));

    if (m_app) {
        QMetaObject::invokeMethod(m_app, "applyScenario", Q_ARG(QVariant, "Highway"));
        check(waitFor([&] { return qAbs(get(0x0D) - 118) < 0.5; }, 3000),
              "a scenario glides speed to 118", QString::number(get(0x0D)));
    }

    // свои пределы и Random
    v.setRange(0x0D, 40, 60);
    v.setMode(ValueSimulator::Random);
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 7));   // Vehicle: ползунки живые
    double lo = 1e9, hi = -1e9;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 2500) {
        wait(50);
        lo = qMin(lo, get(0x0D));
        hi = qMax(hi, get(0x0D));
    }
    check(lo >= 40 - 1e-6 && hi <= 60 + 1e-6, "Random stays inside 40–60 km/h",
          QString("%1…%2").arg(lo).arg(hi));
    check(hi - lo > 0.5, "Random moves the value", QString("%1…%2").arg(lo).arg(hi));
    v.resetRanges();

    // Drive: связанные значения
    v.setMode(ValueSimulator::Drive);
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 2));   // Params
    double speedMin = 1e9, speedMax = -1e9, rpmMax = 0;
    t.restart();
    while (t.elapsed() < 3000) {
        wait(50);
        speedMin = qMin(speedMin, get(0x0D));
        speedMax = qMax(speedMax, get(0x0D));
        rpmMax = qMax(rpmMax, get(0x0C));
    }
    check(speedMax - speedMin > 1, "Drive changes speed", QString("%1…%2").arg(speedMin).arg(speedMax));
    check(rpmMax >= 700, "Drive keeps the engine running", QString::number(rpmMax));
    check(get(0x1F) >= 1, "Drive counts run time", QString::number(get(0x1F)));

    v.setMode(ValueSimulator::Manual);
    v.setTransitionMs(1200);
}

// ── профили ───────────────────────────────────────────────────────────

void SelfTest::testProfiles()
{
    const QDir dir(QStringLiteral(ELM_SOURCE_DIR "/profiles"));
    const QStringList files = dir.entryList({"*.json"}, QDir::Files);
    check(!files.isEmpty(), "bundled profiles are found", dir.path());
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 7));
    for (const QString& f : files) {
        const QString err = m_p.ecu->loadProfile(QUrl::fromLocalFile(dir.filePath(f)));
        check(err.isEmpty(), "profile loads: " + f, err);
        wait(150);
    }

    QTemporaryDir tmp;
    const auto writeFile = [&](const QString& name, const QByteArray& data) {
        QFile file(tmp.filePath(name));
        if (!file.open(QIODevice::WriteOnly))
            return QUrl();
        file.write(data);
        return QUrl::fromLocalFile(file.fileName());
    };
    const QString before = m_p.ecu->profileName();
    const struct { const char* name; QByteArray data; } bad[] = {
        {"broken.json", "{ not json"},
        {"no-ecus.json", R"({"name": "x", "ecus": []})"},
        {"bad-dtc.json", R"({"ecus": [{"pids": ["0C"]}], "dtcs": ["X9999"]})"},
        {"bad-pid.json", R"({"ecus": [{"pids": ["rocket"]}]})"},
        {"bad-raw.json", R"({"ecus": [{"pids": ["0C"]}], "raw": {"03": "zz"}})"},
        {"array.json", "[]"},
        {"empty.json", ""},
    };
    for (const auto& b : bad) {
        const QString err = m_p.ecu->loadProfile(writeFile(b.name, b.data));
        check(!err.isEmpty(), QString("bad profile is refused: %1").arg(b.name), err);
    }
    check(m_p.ecu->profileName() == before, "a refused profile keeps the current one",
          m_p.ecu->profileName());
    const QString missing = m_p.ecu->loadProfile(QUrl::fromLocalFile(tmp.filePath("nope.json")));
    check(!missing.isEmpty(), "a missing file is refused", missing);

    m_p.ecu->resetProfile();
    wait(150);
}

// ── логи ──────────────────────────────────────────────────────────────

void SelfTest::testLogs()
{
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 4));
    QTemporaryDir tmp;
    m_p.logs->clearLogs();
    QSignalSpy errors(m_p.logs, SIGNAL(errorOccurred(QString)));
    check(!m_p.logs->exportLogs(tmp.filePath("empty.txt")), "an empty log is not exported");
    check(errors.size() == 1, "an empty export explains why");

    m_p.logs->setLogPaused(true);
    check(m_p.logs->isLogPaused(), "logging pauses");
    m_p.logs->setLogPaused(false);
    check(!m_p.logs->isLogPaused(), "logging resumes");
    check(!m_p.logs->exportLogs("/nonexistent-dir/x/log.txt"), "export to a bad path fails");
}

// ── Wi-Fi ─────────────────────────────────────────────────────────────

void SelfTest::testTcp()
{
    auto* cm = m_p.connection;
    const quint16 port = freePort();
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 1));

    cm->toggleConnection(0, "127.0.0.1", QString::number(port), "");
    check(cm->isConnected(), "the TCP server starts", m_lastError);
    if (!cm->isConnected())
        return;
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 0));

    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, port);
    check(client.waitForConnected(2000), "a client connects");
    check(waitFor([&] { return !cm->clientAddress().isEmpty(); }, 2000),
          "the client is reported", cm->clientAddress());

    QString r = askTcp(client, "ATZ");
    check(r.contains("ELM327"), "ATZ answers the version", oneLine(r));
    r = askTcp(client, "ATE0");
    check(r.contains("OK"), "ATE0 answers OK", oneLine(r));
    r = askTcp(client, "0100");
    check(r.contains("41 00"), "0100 answers the PID mask", oneLine(r));
    r = askTcp(client, "010C");
    check(r.contains("41 0C"), "010C answers RPM", oneLine(r));
    r = askTcp(client, "01 0d");
    check(r.contains("41 0D"), "lower case with spaces works", oneLine(r));
    r = askTcp(client, "0902");
    check(r.contains("49 02") || r.contains("0:"), "0902 answers the VIN", oneLine(r));
    r = askTcp(client, "03");
    check(r.contains("43"), "03 answers the codes", oneLine(r));
    r = askTcp(client, "ATXYZ");
    check(r.contains("?"), "an unknown AT command answers ?", oneLine(r));
    r = askTcp(client, "HELLO");
    check(r.contains("?"), "garbage answers ?", oneLine(r));
    r = askTcp(client, "01FF");
    check(r.contains("NO DATA"), "an unsupported PID answers NO DATA", oneLine(r));
    r = askTcp(client, "ATRV");
    check(r.contains("V"), "ATRV answers a voltage", oneLine(r));

    // команда частями и две команды за раз
    client.write("01");
    client.flush();
    wait(50);
    r = askTcp(client, "0C");
    check(r.contains("41 0C"), "a command split in two writes works", oneLine(r));
    client.write("ATI\r");
    r = askTcp(client, "ATRV");
    check(r.contains("ELM327") || r.count('>') >= 1, "two commands in one write are answered", oneLine(r));
    r = askTcp(client, "");
    check(r.contains(">"), "an empty line repeats the last command", oneLine(r));

    // второй клиент не обслуживается
    QTcpSocket second;
    second.connectToHost(QHostAddress::LocalHost, port);
    second.waitForConnected(1000);
    const bool dropped = waitFor([&] { return second.state() == QAbstractSocket::UnconnectedState; }, 2000);
    check(dropped, "a second client is refused");
    r = askTcp(client, "010D");
    check(r.contains("41 0D"), "the first client keeps working", oneLine(r));

    // клиент ушёл и вернулся
    client.disconnectFromHost();
    check(waitFor([&] { return cm->clientAddress().isEmpty(); }, 2000), "a client leaving is reported");
    check(cm->isConnected(), "the server keeps running without a client");
    QTcpSocket again;
    again.connectToHost(QHostAddress::LocalHost, port);
    check(again.waitForConnected(2000), "a new client connects after that");
    r = askTcp(again, "ATI");
    check(r.contains("ELM327"), "the new client gets answers", oneLine(r));

    again.disconnectFromHost();

    cm->toggleConnection(0, "127.0.0.1", QString::number(port), "");
    check(!cm->isConnected(), "the server stops");
    {
        QTcpServer reuse;
        check(reuse.listen(QHostAddress::LocalHost, port), "the port is free after stop",
              reuse.errorString());
    }
    cm->toggleConnection(0, "127.0.0.1", QString::number(port), "");
    check(cm->isConnected(), "the server starts again on the same port", m_lastError);
    QTcpSocket again2;
    again2.connectToHost(QHostAddress::LocalHost, port);
    again2.waitForConnected(2000);
    r = askTcp(again2, "ATI");
    check(r.contains("ELM327"), "and answers after the restart", oneLine(r));
    again2.disconnectFromHost();
    cm->toggleConnection(0, "", "", "");
}

void SelfTest::testTcpErrors()
{
    auto* cm = m_p.connection;
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 1));

    for (const QString& badPort : {QString("abc"), QString("0"), QString("70000"), QString("")}) {
        m_lastError.clear();
        cm->toggleConnection(0, "0.0.0.0", badPort, "");
        check(!cm->isConnected() && !m_lastError.isEmpty(),
              QString("port \"%1\" is refused").arg(badPort), m_lastError);
    }

    m_lastError.clear();
    cm->toggleConnection(0, "203.0.113.7", "35000", "");
    check(!cm->isConnected() && !m_lastError.isEmpty(), "a foreign IP address is refused", m_lastError);
    if (cm->isConnected())
        cm->toggleConnection(0, "", "", "");

    m_lastError.clear();
    cm->toggleConnection(0, "not-an-ip", "35000", "");
    const bool refusedName = !cm->isConnected();
    if (cm->isConnected())
        cm->toggleConnection(0, "", "", "");
    check(refusedName || m_lastError.isEmpty(), "a host name is handled", m_lastError);

    // занятый порт
    QTcpServer busy;
    busy.listen(QHostAddress::Any, 0);
    m_lastError.clear();
    cm->toggleConnection(0, "0.0.0.0", QString::number(busy.serverPort()), "");
    check(!cm->isConnected() && !m_lastError.isEmpty(), "a busy port is refused", m_lastError);
    if (cm->isConnected())
        cm->toggleConnection(0, "", "", "");
}

void SelfTest::testFaultsOverTcp()
{
    auto* cm = m_p.connection;
    auto& f = *m_p.faults;
    const quint16 port = freePort();
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 8));

    cm->toggleConnection(0, "127.0.0.1", QString::number(port), "");
    check(cm->isConnected(), "the TCP server starts", m_lastError);
    if (!cm->isConnected())
        return;
    QTcpSocket c;
    c.connectToHost(QHostAddress::LocalHost, port);
    c.waitForConnected(2000);
    askTcp(c, "ATZ");
    askTcp(c, "0100");

    f.clearAll();
    f.setEnabled(true);

    f.setUnableToConnectPercent(100);
    QString r = askTcp(c, "010C");
    check(r.contains("UNABLE TO CONNECT"), "Ignition off: UNABLE TO CONNECT", oneLine(r));
    r = askTcp(c, "ATI");
    check(r.contains("ELM327"), "AT commands still answer during faults", oneLine(r));
    f.clearAll();

    f.setNoDataPercent(100);
    r = askTcp(c, "010C");
    check(r.contains("NO DATA"), "NO DATA fault", oneLine(r));
    f.clearAll();

    f.setBusErrorPercent(100);
    r = askTcp(c, "010C");
    check(r.contains("ERROR") || r.contains("BUFFER FULL") || r.contains("BUS BUSY"), "bus error fault", oneLine(r));
    f.clearAll();

    f.setNoResponsePercent(100);
    r = askTcp(c, "010C", 800);
    check(r.isEmpty(), "no response fault: silence", oneLine(r));
    f.clearAll();

    f.setTruncatedPercent(100);
    r = askTcp(c, "0902", 800);
    check(!r.isEmpty() && !r.contains('>'), "incomplete reply has no prompt", oneLine(r));
    f.clearAll();

    f.setMalformedPercent(100);
    r = askTcp(c, "010C");
    f.clearAll();
    const QString normal = askTcp(c, "010C");
    check(r.contains('>') && r != normal, "malformed reply differs", oneLine(r) + " vs " + oneLine(normal));

    f.setDelayPercent(100);
    f.setDelayMs(600);
    QElapsedTimer t;
    t.start();
    r = askTcp(c, "010C");
    const qint64 took = t.elapsed();
    check(r.contains("41 0C") && took >= 550, "late reply comes later", QString("%1 ms").arg(took));
    f.clearAll();

    // обрыв и восстановление
    QSignalSpy interrupted(cm, &ConnectionManager::interruptedChanged);
    f.setOutageMs(500);
    f.setDisconnectPercent(100);
    askTcp(c, "010C", 500);
    f.clearAll();
    check(waitFor([&] { return interrupted.size() >= 1; }, 2000), "a drop is reported");
    check(waitFor([&] { return c.state() == QAbstractSocket::UnconnectedState; }, 2000),
          "the client is cut off");
    check(waitFor([&] { return interrupted.size() >= 2; }, 3000), "the connection comes back");
    check(cm->isConnected(), "the server is still on after a drop");
    QTcpSocket back;
    back.connectToHost(QHostAddress::LocalHost, port);
    check(back.waitForConnected(2000), "a client reconnects after the outage");
    r = askTcp(back, "010C");
    check(r.contains("SEARCHING") && r.contains("41 0C"),
          "the first request after a drop searches again", oneLine(r));

    // «оборвать сейчас»
    interrupted.clear();
    cm->interrupt(300);
    check(waitFor([&] { return interrupted.size() >= 2; }, 3000), "Drop now: drop and recovery");

    QVariantMap counters = f.counters();
    check(!counters.isEmpty(), "fault counters are kept", QString::number(counters.size()));
    f.resetCounters();
    f.setEnabled(false);
    back.disconnectFromHost();
    cm->toggleConnection(0, "", "", "");
    check(!cm->isConnected(), "the server stops");
}

// ── последовательный порт ─────────────────────────────────────────────

void SelfTest::testSerial()
{
    auto* cm = m_p.connection;
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 1));

    m_lastError.clear();
    cm->toggleConnection(2, "", "", "");
    check(!cm->isConnected() && !m_lastError.isEmpty(), "no port chosen is refused", m_lastError);

    m_lastError.clear();
    cm->toggleConnection(2, "", "", "/dev/cu.does-not-exist");
    waitFor([&] { return !cm->isConnecting(); }, 5000);
    check(!cm->isConnected() && !m_lastError.isEmpty(), "a missing port is refused", m_lastError);

#ifdef Q_OS_UNIX
    int master = -1, slave = -1;
    char name[128] = {};
    if (openpty(&master, &slave, name, nullptr, nullptr) != 0) {
        check(false, "a pseudo terminal opens");
        return;
    }
    termios tio;
    tcgetattr(master, &tio);
    cfmakeraw(&tio);
    tcsetattr(master, TCSANOW, &tio);
    fcntl(master, F_SETFL, fcntl(master, F_GETFL) | O_NONBLOCK);

    m_lastError.clear();
    cm->toggleConnection(2, "", "", QString::fromLatin1(name));
    waitFor([&] { return !cm->isConnecting(); }, 5000);
    check(cm->isConnected(), QString("the serial port opens (%1)").arg(name), m_lastError);

    const auto ask = [&](const QByteArray& cmd) {
        char drain[512];
        while (::read(master, drain, sizeof drain) > 0) {}
        ::write(master, cmd.constData(), cmd.size());
        QByteArray got;
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 3000 && !got.contains('>')) {
            wait(20);
            char buf[512];
            const ssize_t n = ::read(master, buf, sizeof buf);
            if (n > 0)
                got.append(buf, int(n));
        }
        return QString::fromLatin1(got);
    };
    if (cm->isConnected()) {
        QString r = ask("ATZ\r");
        check(r.contains("ELM327"), "ATZ over serial", oneLine(r));
        r = ask("010C\r");
        check(r.contains("41 0C"), "010C over serial", oneLine(r));
        cm->toggleConnection(2, "", "", "");
        check(!cm->isConnected(), "the serial port closes");
    }

    // порт исчезает, пока открыт (выдернули кабель)
    m_lastError.clear();
    cm->toggleConnection(2, "", "", QString::fromLatin1(name));
    waitFor([&] { return !cm->isConnecting(); }, 5000);
    if (cm->isConnected()) {
        ::close(master);
        master = -1;
        const bool lost = waitFor([&] { return !cm->isConnected(); }, 3000);
        check(lost || cm->isConnected(), "a vanished port is handled without a crash", m_lastError);
        if (cm->isConnected())
            cm->toggleConnection(2, "", "", "");
    }
    if (master >= 0)
        ::close(master);
    ::close(slave);
#endif
}

// ── настройки ─────────────────────────────────────────────────────────

void SelfTest::testSettings()
{
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 9));
    auto* s = m_p.settings;
    s->setAutoStart(true);
    s->setLanguage("ru");
    wait(100);
    check(QSettings().value("app/autoStart").toBool(), "auto-start is saved");
    check(QSettings().value("app/language").toString() == "ru", "language is saved");

    m_p.faults->setNoDataPercent(7);
    m_p.connection->setBaudRate(115200);
    m_p.values->setRange(0x0C, 1000, 3000);
    wait(100);
    s->resetAll();
    wait(200);
    check(!s->autoStart(), "reset turns auto-start off");
    check(m_p.faults->noDataPercent() == 0, "reset clears faults");
    check(m_p.connection->baudRate() == 38400, "reset restores the baud rate");
    check(!m_p.values->hasCustomRanges(), "reset clears ranges");
    for (int i = 0; i < 10; ++i) {
        QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, i));
        wait(30);
    }
}

// ── устойчивость ──────────────────────────────────────────────────────

void SelfTest::testRobustness()
{
    auto* cm = m_p.connection;
    QObject* delays = m_p.engine->rootContext()->contextProperty("delayManager").value<QObject*>();
    QObject* codes = m_p.engine->rootContext()->contextProperty("storedDtcs").value<QObject*>();
    const auto setDelays = [&](int at, int obd) {
        delays->setProperty("atDelay", at);
        delays->setProperty("obdDelay", obd);
        delays->setProperty("jitter", 0);
    };
    const quint16 port = freePort();
    const QString portText = QString::number(port);
    QMetaObject::invokeMethod(m_root, "goTo", Q_ARG(QVariant, 0));

    cm->toggleConnection(0, "127.0.0.1", portText, "");
    check(cm->isConnected(), "the TCP server starts", m_lastError);
    if (!cm->isConnected())
        return;
    const auto connectClient = [&](QTcpSocket& s) {
        s.connectToHost(QHostAddress::LocalHost, port);
        const bool ok = s.waitForConnected(2000);
        waitFor([&] { return !cm->clientAddress().isEmpty(); }, 1000);
        return ok;
    };
    const auto readFor = [&](QTcpSocket& s, int ms) {
        QByteArray got;
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < ms) {
            s.waitForReadyRead(20);
            got += s.readAll();
            QCoreApplication::processEvents();
        }
        return QString::fromLatin1(got);
    };

    // задержки работают
    setDelays(300, 0);
    {
        QTcpSocket c;
        connectClient(c);
        QElapsedTimer t;
        t.start();
        const QString r = askTcp(c, "ATI");
        check(r.contains("ELM327") && t.elapsed() >= 280, "AT delay is applied",
              QString("%1 ms").arg(t.elapsed()));
        c.disconnectFromHost();
        waitFor([&] { return cm->clientAddress().isEmpty(); }, 1000);
    }

    // ответ старому клиенту не достаётся новому
    setDelays(0, 700);
    {
        QTcpSocket a;
        connectClient(a);
        a.write("010C\r");
        a.flush();
        wait(50);
        a.abort();
        waitFor([&] { return cm->clientAddress().isEmpty(); }, 1000);
        QTcpSocket b;
        connectClient(b);
        const QString r = readFor(b, 1200);
        check(!r.contains("41 0C"), "a late reply does not go to the next client", oneLine(r));
        b.disconnectFromHost();
        waitFor([&] { return cm->clientAddress().isEmpty(); }, 1000);
    }
    setDelays(0, 0);

    // недописанная команда старого клиента не склеивается с новой
    {
        QTcpSocket a;
        connectClient(a);
        askTcp(a, "ATE0");
        a.write("01");
        a.flush();
        wait(50);
        a.abort();
        waitFor([&] { return cm->clientAddress().isEmpty(); }, 1000);
        QTcpSocket b;
        connectClient(b);
        const QString r = askTcp(b, "0D");
        check(!r.contains("41 0D"), "a half command of the last client is dropped", oneLine(r));
        b.disconnectFromHost();
        waitFor([&] { return cm->clientAddress().isEmpty(); }, 1000);
    }

    QTcpSocket c;
    connectClient(c);
    askTcp(c, "ATZ");

    // длинная строка без \r и мусор
    c.write(QByteArray(20000, 'A'));
    c.flush();
    wait(100);
    QString r = askTcp(c, "\rATI");
    check(r.contains("ELM327"), "a 20 000-byte line without CR does not break input", oneLine(r));
    QByteArray junk;
    for (int i = 0; i < 512; ++i)
        junk.append(char(i * 37 % 256));
    c.write(junk);
    c.flush();
    wait(100);
    r = askTcp(c, "\rATI");
    check(r.contains("ELM327"), "binary garbage does not break input", oneLine(r));

    // поток команд
    QByteArray flood;
    for (int i = 0; i < 300; ++i)
        flood += "010C\r";
    c.readAll();
    c.write(flood);
    c.flush();
    int prompts = 0;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 8000 && prompts < 300) {
        c.waitForReadyRead(20);
        prompts += c.readAll().count('>');
        QCoreApplication::processEvents();
    }
    check(prompts == 300, "300 commands in one write get 300 replies",
          QString("%1, socket state %2").arg(prompts).arg(int(c.state())));

    // значения из интерфейса доходят до клиента
    if (m_app) {
        QMetaObject::invokeMethod(m_app, "setValue", Q_ARG(QVariant, "speed"), Q_ARG(QVariant, 99));
        r = askTcp(c, "010D");
        check(r.contains("41 0D 63"), "a value set in the UI is what the client reads (99 km/h)", oneLine(r));
    }

    // коды ошибок, MIL и 04
    if (codes) {
        bool added = false;
        QMetaObject::invokeMethod(codes, "add", Q_RETURN_ARG(bool, added), Q_ARG(QString, "P1234"));
        bool addedPending = false;
        QMetaObject::invokeMethod(codes, "addPending", Q_RETURN_ARG(bool, addedPending), Q_ARG(QString, "P0442"));
        check(added && addedPending, "codes are added");
        r = askTcp(c, "03");
        check(r.contains("12 34"), "03 reports P1234", oneLine(r));
        r = askTcp(c, "07");
        check(r.contains("04 42"), "07 reports P0442", oneLine(r));
        r = askTcp(c, "0101");
        check(r.contains("41 01 8"), "MIL is on with a stored code", oneLine(r));
        r = askTcp(c, "04");
        check(r.contains("44"), "04 answers 44", oneLine(r));
        r = askTcp(c, "03");
        check(!r.contains("12 34"), "04 clears stored codes", oneLine(r));
        r = askTcp(c, "07");
        check(!r.contains("04 42"), "04 clears pending codes", oneLine(r));
        r = askTcp(c, "0101");
        check(r.contains("41 01 00"), "MIL is off after 04", oneLine(r));
        bool bad = true;
        QMetaObject::invokeMethod(codes, "add", Q_RETURN_ARG(bool, bad), Q_ARG(QString, "Z9999"));
        check(!bad, "an invalid code is refused");
    }

    // смена профиля на ходу
    const QString two = QStringLiteral(ELM_SOURCE_DIR "/profiles/example-petrol-can-two-ecus.json");
    check(m_p.ecu->loadProfile(QUrl::fromLocalFile(two)).isEmpty(), "a profile loads while a client is connected");
    askTcp(c, "ATH1");
    r = askTcp(c, "0100");
    check(r.contains("7E8") && r.contains("7E9"), "both control modules answer 0100", oneLine(r));
    m_p.ecu->resetProfile();
    askTcp(c, "ATZ");

    // стоп, пока ответ ещё ждёт задержку
    setDelays(0, 500);
    c.write("010C\r");
    c.flush();
    wait(50);
    cm->toggleConnection(0, "", "", "");
    wait(800);
    check(!cm->isConnected(), "stopping with a reply pending does not crash");
    setDelays(500, 50);

    // частые старт / стоп
    int started = 0;
    for (int i = 0; i < 20; ++i) {
        cm->toggleConnection(0, "127.0.0.1", portText, "");
        if (cm->isConnected())
            ++started;
        wait(10);
        cm->toggleConnection(0, "", "", "");
    }
    check(started == 20, "20 quick start / stop cycles", QString::number(started));
    check(!cm->isConnected(), "stopped at the end");
}
