#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include "src/core/ElmCore.h"
#include "src/core/EcuModel.h"
#include "src/core/ConnectionManager.h"
#include "src/core/LogManager.h"
#include "src/core/DelayManager.h"
#include "src/core/sim/ValueSimulator.h"
#include "src/core/AppSettings.h"
#include "src/app/SelfTest.h"
#include <memory>

int main(int argc, char *argv[])
{
    // --self-test [ru]: проверка всего приложения на временных настройках (ctest)
    const bool selfTest = argc > 1 && QByteArray(argv[1]) == "--self-test";
    QGuiApplication app(argc, argv);

    QCoreApplication::setOrganizationName("OpenSource.foundation");
    QCoreApplication::setOrganizationDomain("github-iUnreallx.com");
    QCoreApplication::setApplicationName("Elm327-Emulator");
    QCoreApplication::setApplicationVersion(ELM_APP_VERSION);
    if (selfTest)
        SelfTest::prepare(argc > 2 ? QString::fromLatin1(argv[2]) : QString("en"));

    // язык: из настроек (страница Settings) или системный; применяется при запуске
    QString language = AppSettings::savedLanguage();
    if (language.isEmpty())
        language = QLocale::system().name().startsWith("ru") ? "ru" : "en";
    QTranslator appTranslator, qtTranslator;
    if (language != "en" && appTranslator.load(":/i18n/elm327-emulator_" + language + ".qm")) {
        app.installTranslator(&appTranslator);
        if (qtTranslator.load("qtbase_" + language, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
            app.installTranslator(&qtTranslator);
    } else {
        language = "en";
    }

    std::unique_ptr<SelfTest> test;
    int exitCode = 0;
    {   // всё приложение; при выходе из блока удаляется в обратном порядке
    auto core = std::make_shared<ElmCore>();
    auto ecuModel = std::make_shared<EcuModel>(
        &core->getEcuState(),
        &core->getElmConfig()
    );

    // профиль машины, выбранный в прошлый раз (страница Vehicle)
    ecuModel->restoreLastProfile();

    // режимы значений: вручную / случайно / поездка, пределы, плавные переходы
    auto valueSim = std::make_shared<ValueSimulator>();
    valueSim->setAccess(
        [model = ecuModel.get()](int pid) { return model->pidValue(pid); },
        [model = ecuModel.get()](int pid, double v) { model->setPidValue(pid, v); });
    valueSim->setPids(ecuModel->editablePids());
    QObject::connect(ecuModel.get(), &EcuModel::profileChanged, valueSim.get(),
                     [model = ecuModel.get(), sim = valueSim.get()]() { sim->setPids(model->editablePids()); });

    auto logManager = std::make_shared<LogManager>(core);
    auto connectionManager = std::make_shared<ConnectionManager>(core);

    auto delayManager = std::make_shared<DelayManager>();
    core->setDelayManager(delayManager);

    // задержки, сбои, режимы значений, скорость порта — между запусками
    auto appSettings = std::make_shared<AppSettings>(
        delayManager.get(), &core->faults(), valueSim.get(), connectionManager.get());
    appSettings->restore();
    appSettings->setActiveLanguage(language);

    // Движок объявлен после всех объектов, которые он видит: локальные
    // переменные удаляются в обратном порядке, и QML уходит первым. Иначе при
    // выходе привязки пересчитываются на уже удалённых объектах (TypeError … of null).
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("delayManager", delayManager.get());
    engine.rootContext()->setContextProperty("storedDtcs", &core->getEcuState().storedCodes);
    engine.rootContext()->setContextProperty("faultSim", &core->faults());
    engine.rootContext()->setContextProperty("valueSim", valueSim.get());
    engine.rootContext()->setContextProperty("appSettings", appSettings.get());
    engine.rootContext()->setContextProperty("ecuModel", ecuModel.get());
    engine.rootContext()->setContextProperty("connManager", connectionManager.get());
    engine.rootContext()->setContextProperty("logManager", logManager.get());

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection
        );
    engine.loadFromModule("Elm327-Emulator", "Main");

    if (selfTest) {
        test.reset(new SelfTest({&engine, connectionManager.get(), ecuModel.get(),
                                 logManager.get(), appSettings.get(), valueSim.get(),
                                 &core->faults()}));
        test->start();
    }
    exitCode = app.exec();
    }

    // самопроверка подводит итог, когда QML и все объекты уже удалены:
    // так видны и ошибки при закрытии приложения
    return test ? test->finish() : exitCode;
}
