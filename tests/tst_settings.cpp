// AppSettings: что сохраняется между запусками и что нет.
// QSettings пишет во временный ini-файл, настройки пользователя не трогаются.

#include <QTemporaryDir>
#include <QtTest>

#include "src/core/AppSettings.h"
#include "src/core/ConnectionManager.h"
#include "src/core/DelayManager.h"
#include "src/core/sim/FaultSimulator.h"
#include "src/core/sim/ValueSimulator.h"

/// Набор объектов, как в main.cpp, — «один запуск приложения».
struct Launch {
    std::shared_ptr<ElmCore> core = std::make_shared<ElmCore>();
    DelayManager delay;
    ValueSimulator values;
    ConnectionManager connection{core};
    AppSettings settings{&delay, &core->faults(), &values, &connection};

    Launch()
    {
        values.setTimerEnabled(false);
        settings.restore();
    }
};

class TestSettings : public QObject {
    Q_OBJECT
    QTemporaryDir dir;

private slots:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
        QCoreApplication::setOrganizationName("elm-test");
        QCoreApplication::setApplicationName("tst_settings");
    }

    void defaultsOnFirstLaunch()
    {
        Launch a;
        QCOMPARE(a.delay.atDelay(), 500);
        QCOMPARE(a.values.mode(), 0);
        QCOMPARE(a.connection.baudRate(), 38400);
        QVERIFY(!a.settings.autoStart());
        QVERIFY(a.settings.filePath().startsWith(dir.path()));
    }

    void savedAndRestored()
    {
        {
            Launch a;
            a.delay.setAtDelay(120);
            a.delay.setJitter(30);
            a.core->faults().setEnabled(true);
            a.core->faults().setNoDataPercent(25);
            a.core->faults().setOutageMs(4500);
            a.values.setMode(ValueSimulator::Drive);
            a.values.setTransitionMs(2500);
            a.values.setRange(0x0D, 0, 90);
            a.connection.setBaudRate(115200);
            a.settings.setAutoStart(true);
            a.settings.setLanguage("ru");
        }
        Launch b;
        QCOMPARE(b.delay.atDelay(), 120);
        QCOMPARE(b.delay.jitter(), 30);
        QCOMPARE(b.core->faults().noDataPercent(), 25);
        QCOMPARE(b.core->faults().outageMs(), 4500);
        QVERIFY(!b.core->faults().enabled());   // сбои после перезапуска выключены
        QCOMPARE(b.values.mode(), int(ValueSimulator::Drive));
        QCOMPARE(b.values.transitionMs(), 2500);
        QCOMPARE(b.values.rangeMax(0x0D), 90.0);
        QCOMPARE(b.connection.baudRate(), 115200);
        QVERIFY(b.settings.autoStart());
        QCOMPARE(AppSettings::savedLanguage(), QString("ru"));
    }

    // повреждённый файл настроек: ничего не падает, значения в разумных пределах
    void garbageSettings()
    {
        {
            QSettings s;
            s.setValue("delay/at", -500);
            s.setValue("delay/obd", "abc");
            s.setValue("delay/jitter", 999999999);
            s.setValue("faults/noDataPercent", 400);
            s.setValue("faults/outageMs", -1);
            s.setValue("values/mode", 42);
            s.setValue("values/transitionMs", -10);
            s.setValue("values/ranges", QVariantMap{{"0D", QVariantList{300, -50}},
                                                    {"ZZ", QVariantList{1, 2}},
                                                    {"0C", QString("junk")}});
            s.setValue("connection/baudRate", -9600);
            s.setValue("connection/bleName", "");
            s.setValue("connection/bleLayout", 7);
        }
        Launch a;
        QCOMPARE(a.delay.atDelay(), 0);
        QCOMPARE(a.delay.obdDelay(), 0);
        QVERIFY(a.delay.jitter() <= 60000);
        QCOMPARE(a.core->faults().noDataPercent(), 100);
        QVERIFY(a.core->faults().outageMs() >= 0);
        QVERIFY(a.values.mode() >= 0 && a.values.mode() <= 2);
        QVERIFY(a.values.transitionMs() >= 0);
        const QVariantMap range = a.values.range(0x0D);
        QVERIFY(range.value("min").toDouble() >= 0);
        QVERIFY(range.value("max").toDouble() <= 255);
        QVERIFY(range.value("min").toDouble() <= range.value("max").toDouble());
        QVERIFY(a.connection.baudRate() > 0);
        QCOMPARE(a.connection.bleName(), QString("OBDII"));
        QVERIFY(a.connection.bleLayout() == 0 || a.connection.bleLayout() == 1);
        a.settings.resetAll();
    }

    void resetAll()
    {
        {
            Launch a;
            a.settings.resetAll();
            QCOMPARE(a.delay.atDelay(), 500);
            QCOMPARE(a.core->faults().noDataPercent(), 0);
            QVERIFY(!a.values.hasCustomRanges());
        }
        Launch b;
        QCOMPARE(b.delay.atDelay(), 500);
        QCOMPARE(b.delay.jitter(), 0);
        QCOMPARE(b.core->faults().outageMs(), 3000);
        QCOMPARE(b.values.mode(), 0);
        QCOMPARE(b.values.rangeMax(0x0D), 255.0);
        QCOMPARE(b.connection.baudRate(), 38400);
        QVERIFY(!b.settings.autoStart());
        QCOMPARE(AppSettings::savedLanguage(), QString());
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
