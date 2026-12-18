// Тесты ядра эмулятора: ответы ELM327 на AT/OBD-запросы и профили машин.
// Ожидаемые байты посчитаны вручную по SAE J1979 / ISO 15765-4.

#include <QDir>
#include <QFile>
#include <QtTest>

#include "src/core/pipeline/Router.h"
#include "src/core/state/VehicleProfile.h"
#include "src/core/sim/ValueSimulator.h"
#include "src/core/obd/PidTable.h"

namespace {

QByteArray send(Router& r, const QByteArray& command)
{
    return r.routeIncomingData(command + "\r");
}

/// Ответ с ATL0 и приглашением: строки через \r, в конце "\r\n>".
QByteArray reply(const QStringList& lines)
{
    return (lines.join("\r") + "\r\n>").toUtf8();
}

bool loadProfile(Router& r, const QByteArray& json)
{
    VehicleProfile p;
    QString error;
    if (!VehicleProfile::fromJson(json, p, &error)) {
        qWarning() << error;
        return false;
    }
    p.applyTo(r.getEcuState(), r.getElmConfig());
    return true;
}

/// ATZ + первый запрос, чтобы убрать SEARCHING... из остальных проверок.
void startSession(Router& r)
{
    send(r, "ATZ");
    send(r, "0100");
}

}

/// Симулятор над простым словарём значений, без таймера.
struct Values {
    QMap<int, double> v;
    ValueSimulator sim;
    explicit Values(const QList<int>& pids = {})
    {
        for (const PidDef& d : PidTable::all())
            v[d.pid] = d.defaultValue;
        sim.setTimerEnabled(false);
        sim.setSeed(3);
        sim.setAccess([this](int pid) { return v.value(pid); },
                      [this](int pid, double x) { v[pid] = x; });
        sim.setPids(pids);
    }
    void run(int ms) { for (int t = 0; t < ms; t += 50) sim.tick(50); }
};

class TestElmCore : public QObject {
    Q_OBJECT

private slots:
    void resetAndVersion()
    {
        Router r;
        QCOMPARE(send(r, "ATZ"), reply({"ELM327 v1.5"}));
        QCOMPARE(send(r, "ATI"), reply({"ELM327 v1.5"}));
        QCOMPARE(send(r, "AT D"), reply({"OK"}));
        QCOMPARE(send(r, "ATDP"), reply({"AUTO, ISO 15765-4 (CAN 11/500)"}));
        QCOMPARE(send(r, "ATDPN"), reply({"A6"}));
        QCOMPARE(send(r, "AT AL"), reply({"OK"}));
        QCOMPARE(send(r, "AT TP A0"), reply({"OK"}));
        QCOMPARE(send(r, "ATXYZ"), reply({"?"}));
    }

    void waitsForCarriageReturn()
    {
        Router r;
        startSession(r);
        r.getEcuState().values[0x0D] = 50;
        QCOMPARE(r.routeIncomingData("01"), QByteArray());
        QCOMPARE(r.routeIncomingData("0D"), QByteArray());
        QCOMPARE(r.routeIncomingData("\r"), reply({"41 0D 32"}));
    }

    void emptyLineRepeatsLastCommand()
    {
        Router r;
        startSession(r);
        r.getEcuState().values[0x0D] = 50;
        QCOMPARE(send(r, "010D"), reply({"41 0D 32"}));
        QCOMPARE(r.routeIncomingData("\r"), reply({"41 0D 32"}));
    }

    void searchingOnFirstRequest()
    {
        Router r;
        send(r, "ATZ");
        QCOMPARE(send(r, "010D"), reply({"SEARCHING...", "41 0D 00"}));
        QCOMPARE(send(r, "010D"), reply({"41 0D 00"}));
    }

    void responseCountSuffixIsIgnored()
    {
        Router r;
        startSession(r);
        r.getEcuState().values[0x0C] = 800;   // 800 * 4 = 0x0C80
        QCOMPARE(send(r, "010C1"), reply({"41 0C 0C 80"}));
    }

    void supportedPidMasks()
    {
        // Профиль по умолчанию: 01 04 05 0C 0D 11 42 (+ маски 00 20 40).
        Router r;
        startSession(r);
        QCOMPARE(send(r, "0100"), reply({"41 00 98 18 80 01"}));
        QCOMPARE(send(r, "0120"), reply({"41 20 00 00 00 01"}));
        QCOMPARE(send(r, "0140"), reply({"41 40 40 00 00 00"}));
        QCOMPARE(send(r, "0160"), reply({"NO DATA"}));
        QCOMPARE(send(r, "012F"), reply({"NO DATA"}));
    }

    void formulas()
    {
        Router r;
        startSession(r);
        auto& v = r.getEcuState().values;
        v[0x05] = 90;    // 90 + 40 = 0x82
        v[0x04] = 50;    // 50 * 255 / 100 = 127.5 -> 128 = 0x80
        v[0x11] = 100;   // 0xFF
        r.getElmConfig().voltage = 14.2;  // 14200 = 0x3778
        QCOMPARE(send(r, "0105"), reply({"41 05 82"}));
        QCOMPARE(send(r, "0104"), reply({"41 04 80"}));
        QCOMPARE(send(r, "0111"), reply({"41 11 FF"}));
        QCOMPARE(send(r, "0142"), reply({"41 42 37 78"}));
        QCOMPARE(send(r, "ATRV"), reply({"14.2V"}));
    }

    void monitorStatusReflectsCodes()
    {
        Router r;
        startSession(r);   // по умолчанию один код P0133: MIL горит, 1 код
        QCOMPARE(send(r, "0101"), reply({"41 01 81 07 65 00"}));
        QCOMPARE(send(r, "04"), reply({"44"}));
        QCOMPARE(send(r, "0101"), reply({"41 01 00 07 65 00"}));
    }

    void multiplePidsInOneRequest()
    {
        Router r;
        startSession(r);
        r.getEcuState().values[0x0C] = 800;
        r.getEcuState().values[0x0D] = 50;
        QCOMPARE(send(r, "010C0D"), reply({"41 0C 0C 80 0D 32"}));
    }

    void storedCodesCan()
    {
        Router r;
        startSession(r);
        QCOMPARE(send(r, "03"), reply({"43 01 01 33"}));
        QCOMPARE(send(r, "07"), reply({"47 00"}));
    }

    void pendingCodes()
    {
        Router r;
        startSession(r);
        QVERIFY(r.getEcuState().storedCodes.addPending("p0300"));
        QVERIFY(!r.getEcuState().storedCodes.addPending("P0300"));
        QVERIFY(!r.getEcuState().storedCodes.addPending("X1234"));
        QCOMPARE(send(r, "07"), reply({"47 01 03 00"}));
        // ожидающие коды не зажигают MIL: в 0101 только сохранённые
        QCOMPARE(send(r, "0101"), reply({"41 01 81 07 65 00"}));

        QCOMPARE(send(r, "04"), reply({"44"}));
        QCOMPARE(send(r, "03"), reply({"43 00"}));
        QCOMPARE(send(r, "07"), reply({"47 00"}));

        QVERIFY(loadProfile(r, R"({"protocol":3,"dtcs":[],"pendingDtcs":["P0171","P0174"],
                                    "ecus":[{"pids":["01"]}]})"));
        send(r, "0100");   // SEARCHING... после смены протокола
        QCOMPARE(send(r, "07"), reply({"47 01 71 01 74 00 00"}));
        QCOMPARE(send(r, "03"), reply({"43 00 00 00 00 00 00"}));
    }

    void vinWithoutHeaders()
    {
        // VIN 1HGBH41JXMN109186: 20 байт -> длина 014 и три кадра.
        Router r;
        startSession(r);
        QCOMPARE(send(r, "0902"), reply({
            "014",
            "0: 49 02 01 31 48 47",
            "1: 42 48 34 31 4A 58 4D",
            "2: 4E 31 30 39 31 38 36"}));
    }

    void vinWithHeaders()
    {
        Router r;
        startSession(r);
        send(r, "ATH1");
        QCOMPARE(send(r, "0902"), reply({
            "7E8 10 14 49 02 01 31 48 47",
            "7E8 21 42 48 34 31 4A 58 4D",
            "7E8 22 4E 31 30 39 31 38 36"}));
    }

    void headersAndNoSpaces()
    {
        Router r;
        startSession(r);
        r.getEcuState().values[0x0D] = 50;
        send(r, "ATH1");
        QCOMPARE(send(r, "010D"), reply({"7E8 03 41 0D 32"}));
        send(r, "ATS0");
        QCOMPARE(send(r, "010D"), reply({"7E803410D32"}));
    }

    void ecuNameMode09()
    {
        Router r;
        startSession(r);
        // поддержаны 02 (VIN), 04 (калибровка), 0A (имя блока)
        QCOMPARE(send(r, "0900"), reply({"49 00 50 40 00 00"}));
        // "ECM-EngineControl" (17) + 3 нулевых байта = 20 байт
        QCOMPARE(send(r, "090A"), reply({
            "017",
            "0: 49 0A 01 45 43 4D",
            "1: 2D 45 6E 67 69 6E 65",
            "2: 43 6F 6E 74 72 6F 6C",
            "3: 00 00 00"}));
    }

    void multipleEcus()
    {
        Router r;
        QVERIFY(loadProfile(r, R"({
            "name": "Two ECUs", "protocol": 6,
            "ecus": [
                {"name": "ECM", "header": "7E8", "pids": ["rpm", "0D"]},
                {"name": "TCM", "header": "7E9", "pids": ["0D"]}
            ],
            "values": {"speed": 60, "rpm": 2000}
        })"));
        startSession(r);
        send(r, "ATH1");
        QCOMPARE(send(r, "010D"), reply({"7E8 03 41 0D 3C", "7E9 03 41 0D 3C"}));
        QCOMPARE(send(r, "010C"), reply({"7E8 04 41 0C 1F 40"}));
        // 03: оба блока отвечают, коды только у первого (в профиле их нет)
        QCOMPARE(send(r, "03"), reply({"7E8 02 43 00", "7E9 02 43 00"}));
    }

    void canExtendedHeaders()
    {
        Router r;
        QVERIFY(loadProfile(r, R"({
            "name": "CAN 29", "protocol": 7,
            "ecus": [{"pids": ["0D"]}]
        })"));
        startSession(r);
        send(r, "ATH1");
        QCOMPARE(send(r, "010D"), reply({"18 DA F1 10 03 41 0D 00"}));
    }

    void masksFromRealCar()
    {
        Router r;
        QVERIFY(loadProfile(r, R"({
            "name": "From log", "protocol": 6,
            "ecus": [{"masks": {"00": "BE3FA813", "20": "90058001"}}]
        })"));
        startSession(r);
        QCOMPARE(send(r, "0100"), reply({"41 00 BE 3F A8 13"}));
        QCOMPARE(send(r, "0120"), reply({"41 20 90 05 80 01"}));
        // 03 (fuel system status) поддержан, формулы нет: нули нужной длины
        QCOMPARE(send(r, "0103"), reply({"41 03 00 00"}));
    }

    void rawBytesOverride()
    {
        Router r;
        QVERIFY(loadProfile(r, R"({
            "name": "Raw", "protocol": 6,
            "ecus": [{"pids": ["03"]}],
            "raw": {"03": "0200"}
        })"));
        startSession(r);
        QCOMPARE(send(r, "0103"), reply({"41 03 02 00"}));
    }

    void legacyProtocolCodes()
    {
        Router r;
        QVERIFY(loadProfile(r, R"({
            "name": "ISO 9141", "protocol": 3,
            "dtcs": ["P0133"],
            "ecus": [{"pids": ["0D"]}]
        })"));
        startSession(r);
        QCOMPARE(send(r, "ATDPN"), reply({"A3"}));
        QCOMPARE(send(r, "03"), reply({"43 01 33 00 00 00 00"}));
        send(r, "ATH1");
        // 48 6B 10 + данные + сумма байт: 0x13A -> 3A
        QCOMPARE(send(r, "03"), reply({"48 6B 10 43 01 33 00 00 00 00 3A"}));
    }

    void legacyVin()
    {
        Router r;
        QVERIFY(loadProfile(r, R"({
            "name": "ISO 9141", "protocol": 3, "vin": "1HGBH41JXMN109186",
            "ecus": [{"pids": ["0D"]}]
        })"));
        startSession(r);
        QCOMPARE(send(r, "0902"), reply({
            "49 02 01 00 00 00 31",
            "49 02 02 48 47 42 48",
            "49 02 03 34 31 4A 58",
            "49 02 04 4D 4E 31 30",
            "49 02 05 39 31 38 36"}));
    }

    void wrongManualProtocol()
    {
        Router r;
        startSession(r);
        QCOMPARE(send(r, "ATSP3"), reply({"OK"}));
        QCOMPARE(send(r, "0100"), reply({"BUS INIT: ...ERROR"}));
        QCOMPARE(send(r, "ATSP8"), reply({"OK"}));
        QCOMPARE(send(r, "0100"), reply({"CAN ERROR"}));
        QCOMPARE(send(r, "ATSP6"), reply({"OK"}));
        QCOMPARE(send(r, "010D"), reply({"41 0D 00"}));
    }

    void profileErrors()
    {
        VehicleProfile p;
        QString error;
        QVERIFY(!VehicleProfile::fromJson("{", p, &error));
        QVERIFY(!VehicleProfile::fromJson(R"({"protocol": 12, "ecus": [{}]})", p, &error));
        QVERIFY(error.contains("protocol"));
        QVERIFY(!VehicleProfile::fromJson(R"({"ecus": []})", p, &error));
        QVERIFY(!VehicleProfile::fromJson(R"({"ecus": [{"pids": ["nope"]}]})", p, &error));
        QVERIFY(error.contains("nope"));
        QVERIFY(!VehicleProfile::fromJson(R"({"dtcs": ["X1234"], "ecus": [{}]})", p, &error));
        QVERIFY(!VehicleProfile::fromJson(R"({"vin": "123456789012345678", "ecus": [{}]})", p, &error));
    }

    /// Лог из profiles/README.md (шаг 5): профиль, собранный из него,
    /// должен воспроизводить ответы машины байт в байт.
    void readmeWalkthrough()
    {
        QFile file(QStringLiteral(ELM_PROFILES_DIR "/example-from-car-log.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        Router r;
        QVERIFY(loadProfile(r, file.readAll()));

        QCOMPARE(send(r, "ATZ"), reply({"ELM327 v1.5"}));
        QCOMPARE(send(r, "ATRV"), reply({"14.1V"}));
        send(r, "ATSP0");
        send(r, "0100");
        QCOMPARE(send(r, "ATDPN"), reply({"A6"}));
        QCOMPARE(send(r, "ATH1"), reply({"OK"}));
        QCOMPARE(send(r, "0100"), reply({"7E8 06 41 00 BE 3F A8 13", "7E9 06 41 00 98 18 00 01"}));
        QCOMPARE(send(r, "0120"), reply({"7E8 06 41 20 90 05 80 01", "7E9 06 41 20 00 00 00 00"}));
        QCOMPARE(send(r, "0140"), reply({"7E8 06 41 40 40 80 00 00"}));
        QCOMPARE(send(r, "0160"), reply({"NO DATA"}));
        QCOMPARE(send(r, "0902"), reply({
            "7E8 10 14 49 02 01 31 48 47",
            "7E8 21 42 48 34 31 4A 58 4D",
            "7E8 22 4E 31 30 39 31 38 36"}));
        QCOMPARE(send(r, "03"), reply({"7E8 04 43 01 01 71", "7E9 02 43 00"}));
    }

    void bundledProfilesLoad_data()
    {
        QTest::addColumn<QString>("path");
        const QDir dir(QStringLiteral(ELM_PROFILES_DIR));
        const QStringList files = dir.entryList({"*.json"}, QDir::Files);
        QVERIFY(!files.isEmpty());
        for (const QString& f : files)
            QTest::newRow(qPrintable(f)) << dir.filePath(f);
    }

    void bundledProfilesLoad()
    {
        QFETCH(QString, path);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        VehicleProfile p;
        QString error;
        QVERIFY2(VehicleProfile::fromJson(file.readAll(), p, &error), qPrintable(error));
    }

    /// Профиль Note E12 (CVT): маски PID двух модулей посчитаны вручную
    /// из списка "pids" в файле.
    void noteE12Profile()
    {
        QFile file(QStringLiteral(ELM_PROFILES_DIR "/nissan-note-e12-hr12ddr-cvt.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        Router r;
        QVERIFY(loadProfile(r, file.readAll()));
        startSession(r);
        QCOMPARE(send(r, "ATDPN"), reply({"A6"}));
        send(r, "ATH1");
        QCOMPARE(send(r, "0100"), reply({"7E8 06 41 00 9E 3F 80 13", "7E9 06 41 00 80 08 00 00"}));
        QCOMPARE(send(r, "0120"), reply({"7E8 06 41 20 80 02 A0 01"}));
        QCOMPARE(send(r, "0140"), reply({"7E8 06 41 40 44 00 00 00"}));
        QCOMPARE(send(r, "0160"), reply({"NO DATA"}));
    }

    /// Granta на K-line: протокол 5, без CAN-заголовков.
    void grantaKwpProfile()
    {
        QFile file(QStringLiteral(ELM_PROFILES_DIR "/lada-granta-kwp.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        Router r;
        QVERIFY(loadProfile(r, file.readAll()));
        startSession(r);
        QCOMPARE(send(r, "ATDPN"), reply({"A5"}));
        QCOMPARE(send(r, "0142"), reply({"NO DATA"}));
        QCOMPARE(send(r, "010C"), reply({"41 0C 0D 48"}));
    }

    // ── имитация сбоев (FaultSimulator) ──

    void faultsOffByDefault()
    {
        Router r;
        startSession(r);
        r.faults().setNoDataPercent(100);   // без enabled ничего не меняется
        QCOMPARE(send(r, "010D"), reply({"41 0D 00"}));
        QCOMPARE(r.takeActions().extraDelayMs, 0);
    }

    void faultNoDataAndBusError()
    {
        Router r;
        r.faults().setSeed(1);
        r.faults().setEnabled(true);
        r.faults().setNoDataPercent(100);
        send(r, "ATZ");
        // при автопоиске сначала SEARCHING..., протокол считается найденным
        QCOMPARE(send(r, "0100"), reply({"SEARCHING...", "NO DATA"}));
        QCOMPARE(send(r, "010D"), reply({"NO DATA"}));
        // AT-команды сбои не трогают
        QCOMPARE(send(r, "ATRV"), reply({"13.7V"}));
        // неверный запрос остаётся "?"
        QCOMPARE(send(r, "01ZZ"), reply({"?"}));

        r.faults().setNoDataPercent(0);
        r.faults().setBusErrorPercent(100);
        const QStringList can = {"CAN ERROR", "BUFFER FULL", "DATA ERROR", "<RX ERROR"};
        for (int i = 0; i < 20; ++i) {
            const QByteArray out = send(r, "010C");
            QVERIFY2(out.endsWith("\r\n>"), out.constData());
            QVERIFY2(can.contains(QString::fromLatin1(out.chopped(3))), out.constData());
        }
        QCOMPARE(r.faults().counters().value("busError").toInt(), 20);
        QCOMPARE(r.faults().counters().value("noData").toInt(), 2);
    }

    void faultUnableToConnectKeepsSearching()
    {
        Router r;
        r.faults().setEnabled(true);
        r.faults().setUnableToConnectPercent(100);
        send(r, "ATZ");
        QCOMPARE(send(r, "0100"), reply({"SEARCHING...", "UNABLE TO CONNECT"}));
        QCOMPARE(send(r, "0100"), reply({"SEARCHING...", "UNABLE TO CONNECT"}));
        r.faults().setEnabled(false);
        QCOMPARE(send(r, "0100"), reply({"SEARCHING...", "41 00 98 18 80 01"}));
    }

    void faultNoResponseAndDisconnect()
    {
        Router r;
        startSession(r);
        r.faults().setEnabled(true);
        r.faults().setNoResponsePercent(100);
        QCOMPARE(send(r, "010C"), QByteArray());
        QVERIFY(!r.takeActions().disconnect);
        QCOMPARE(send(r, "ATI"), reply({"ELM327 v1.5"}));

        r.faults().setNoResponsePercent(0);
        r.faults().setDisconnectPercent(100);
        QCOMPARE(send(r, "010C"), QByteArray());
        QVERIFY(r.takeActions().disconnect);
        QVERIFY(!r.takeActions().disconnect);   // забрали — сбросилось
    }

    void faultDelay()
    {
        Router r;
        startSession(r);
        r.faults().setEnabled(true);
        r.faults().setDelayPercent(100);
        r.faults().setDelayMs(1500);
        QCOMPARE(send(r, "010D"), reply({"41 0D 00"}));
        QCOMPARE(r.takeActions().extraDelayMs, 1500);
        QCOMPARE(r.takeActions().extraDelayMs, 0);
        send(r, "ATI");
        QCOMPARE(r.takeActions().extraDelayMs, 0);
    }

    void faultTruncatedAndMalformed()
    {
        Router r;
        startSession(r);
        send(r, "ATE1");
        const QByteArray normal = send(r, "0902");
        r.faults().setSeed(7);
        r.faults().setEnabled(true);

        r.faults().setTruncatedPercent(100);
        for (int i = 0; i < 30; ++i) {
            const QByteArray out = send(r, "0902");
            QVERIFY(!out.isEmpty());
            QVERIFY(!out.contains('>'));
            QVERIFY2(normal.startsWith(out), out.constData());
            QVERIFY(out.size() < normal.size());
        }

        r.faults().setTruncatedPercent(0);
        r.faults().setMalformedPercent(100);
        for (int i = 0; i < 30; ++i) {
            const QByteArray out = send(r, "0902");
            QCOMPARE(out.size(), normal.size());
            QVERIFY(out.startsWith("0902\r"));   // эхо целое
            QVERIFY(out.endsWith("\r\n>"));
            int diff = 0;
            for (int j = 0; j < out.size(); ++j)
                diff += out.at(j) != normal.at(j);
            QCOMPARE(diff, 1);
        }
    }

    void faultedClearKeepsCodes()
    {
        Router r;
        startSession(r);
        r.faults().setEnabled(true);
        r.faults().setNoDataPercent(100);
        QCOMPARE(send(r, "04"), reply({"NO DATA"}));
        QCOMPARE(r.getEcuState().storedCodes.codes(), QStringList({"P0133"}));
    }

    void faultProbability()
    {
        Router r;
        startSession(r);
        r.faults().setSeed(42);
        r.faults().setEnabled(true);
        r.faults().setNoDataPercent(30);
        r.faults().setBusErrorPercent(20);
        int noData = 0, busError = 0, ok = 0;
        for (int i = 0; i < 2000; ++i) {
            const QByteArray out = send(r, "010D");
            if (out == reply({"NO DATA"})) ++noData;
            else if (out == reply({"41 0D 00"})) ++ok;
            else ++busError;
        }
        QVERIFY2(noData > 520 && noData < 680, qPrintable(QString::number(noData)));
        QVERIFY2(busError > 330 && busError < 470, qPrintable(QString::number(busError)));
        QCOMPARE(noData + busError + ok, 2000);
        QCOMPARE(r.faults().totalPercent(), 50);
        r.faults().clearAll();
        QCOMPARE(r.faults().totalPercent(), 0);
        r.faults().resetCounters();
        QVERIFY(r.faults().counters().isEmpty());
    }

    // ── режимы значений (ValueSimulator) ──

    void valueGlide()
    {
        Values s;
        s.sim.setTransitionMs(1000);
        s.sim.glideTo({{"speed", 100}, {"coolantTemp", 300}, {"0C", 3000}, {"nonsense", 5}});
        QVERIFY(s.sim.gliding());
        s.run(500);
        QVERIFY2(qAbs(s.v[0x0D] - 50) < 1, qPrintable(QString::number(s.v[0x0D])));
        s.run(600);
        QCOMPARE(s.v[0x0D], 100.0);
        QCOMPARE(s.v[0x05], 215.0);   // зажато в диапазон SAE
        QCOMPARE(s.v[0x0C], 3000.0);
        QVERIFY(!s.sim.gliding());

        // ручное движение отменяет переход
        s.sim.glideTo({{"speed", 0}});
        s.run(200);
        s.sim.cancelGlide(0x0D);
        const double held = s.v[0x0D];
        s.run(2000);
        QCOMPARE(s.v[0x0D], held);

        s.sim.setTransitionMs(0);   // без перехода — сразу
        s.sim.glideTo({{"rpm", 1234}});
        QCOMPARE(s.v[0x0C], 1234.0);
    }

    void valueRanges()
    {
        Values s;
        s.v[0x0D] = 150;
        s.sim.setRange(0x0D, 120, 20);   // перевёрнутые пределы
        QCOMPARE(s.sim.range(0x0D).value("min").toDouble(), 20.0);
        QCOMPARE(s.sim.range(0x0D).value("max").toDouble(), 120.0);
        QVERIFY(s.sim.range(0x0D).value("custom").toBool());
        QCOMPARE(s.v[0x0D], 120.0);      // значение вошло в пределы
        QVERIFY(s.sim.hasCustomRanges());

        s.sim.setRange(0x05, -100, 500); // шире SAE — значит, своих пределов нет
        QVERIFY(!s.sim.range(0x05).value("custom").toBool());

        const QVariantMap saved = s.sim.customRanges();
        QCOMPARE(saved.keys(), QStringList({"0D"}));
        s.sim.resetRanges();
        QVERIFY(!s.sim.hasCustomRanges());
        s.sim.setCustomRanges(saved);
        QCOMPARE(s.sim.rangeMax(0x0D), 120.0);
        s.sim.resetRange(0x0D);
        QCOMPARE(s.sim.rangeMax(0x0D), 255.0);
    }

    void valueRandomMode()
    {
        Values s({0x05, 0x0C, 0x0D, 0x2F, 0x51});
        s.sim.setTransitionMs(500);
        s.sim.setRange(0x0D, 30, 60);
        s.sim.setRange(0x0C, 700, 900);
        s.sim.setMode(ValueSimulator::Random);
        QSet<int> speeds;
        for (int i = 0; i < 400; ++i) {
            s.run(100);
            QVERIFY(s.v[0x0D] >= 30 && s.v[0x0D] <= 60);
            QVERIFY(s.v[0x0C] >= 700 && s.v[0x0C] <= 900);
            speeds.insert(qRound(s.v[0x0D]));
        }
        QVERIFY2(speeds.size() > 10, "speed should wander");
        QCOMPARE(s.v[0x51], 1.0);   // тип топлива не случайный
        s.sim.setMode(ValueSimulator::Manual);
        const double held = s.v[0x0D];
        s.run(5000);
        QVERIFY(qAbs(s.v[0x0D] - held) < 1e-9 || !s.sim.gliding());
    }

    void valueDriveMode()
    {
        Values s({0x04, 0x0C, 0x0D, 0x10, 0x11, 0x1F, 0x31});
        s.v[0x31] = 1200;
        s.sim.setMode(ValueSimulator::Drive);
        double maxSpeed = 0;
        for (int i = 0; i < 120; ++i) {
            s.run(1000);
            maxSpeed = qMax(maxSpeed, s.v[0x0D]);
            QVERIFY(s.v[0x0C] >= 700);
            QVERIFY(s.v[0x10] > 0);
            QVERIFY(s.v[0x11] >= 0 && s.v[0x11] <= 100);
        }
        QVERIFY2(maxSpeed > 60, qPrintable(QString::number(maxSpeed)));
        QCOMPARE(s.v[0x1F], 120.0);   // время работы мотора, с
        QVERIFY(s.v[0x31] > 1200);    // пробег растёт

        // пределы ограничивают поездку
        s.sim.setRange(0x0D, 0, 50);
        for (int i = 0; i < 60; ++i) {
            s.run(1000);
            QVERIFY(s.v[0x0D] <= 50);
        }
    }
};

QTEST_GUILESS_MAIN(TestElmCore)
#include "tst_elmcore.moc"
