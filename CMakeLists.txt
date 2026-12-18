cmake_minimum_required(VERSION 3.16)

project(Elm327-Emulator VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick SerialPort Network)
# Bluetooth LE (режим «BLE» на странице Connection) — если модуль есть
find_package(Qt6 COMPONENTS Bluetooth)

qt_standard_project_setup(REQUIRES 6.5)

# Ядро эмулятора без GUI: протокол ELM327, OBD, профили машин.
# Отдельной библиотекой, чтобы его можно было тестировать (tests/).
add_library(elmcore STATIC
    src/core/state/ElmConfig.h
    src/core/state/EcuState.h
    src/core/state/StoredCodes.h
    src/core/state/StoredCodes.cpp
    src/core/state/VehicleProfile.h
    src/core/state/VehicleProfile.cpp

    src/core/obd/PidTable.h
    src/core/obd/PidTable.cpp

    src/core/commands/AtCommandHandler.cpp
    src/core/commands/AtCommandHandler.h
    src/core/commands/ObdCommandHandler.cpp
    src/core/commands/ObdCommandHandler.h

    src/core/pipeline/Preprocessor.cpp
    src/core/pipeline/Preprocessor.h
    src/core/pipeline/Router.cpp
    src/core/pipeline/Router.h
    src/core/pipeline/Formatter.cpp
    src/core/pipeline/Formatter.h

    src/core/sim/FaultSimulator.cpp
    src/core/sim/FaultSimulator.h
    src/core/sim/ValueSimulator.cpp
    src/core/sim/ValueSimulator.h
)
target_include_directories(elmcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(elmcore PUBLIC Qt6::Core)

qt_add_executable(Elm327-Emulator
    main.cpp
)

set_source_files_properties(
    qml/components/Theme.qml
    qml/components/ParamDefs.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(Elm327-Emulator
    URI Elm327-Emulator
    VERSION 1.0
    # Keep the module dir away from the executable: by default it is
    # <build>/<URI>, which clashes with the binary on macOS/Linux.
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/Elm327-Emulator

    QML_FILES
        qml/Main.qml
        qml/AppState.qml

        qml/components/AppButton.qml
        qml/components/AppSlider.qml
        qml/components/CommandPalette.qml
        qml/components/Confetti.qml
        qml/components/FloatField.qml
        qml/components/MiniChip.qml
        qml/components/Odo.qml
        qml/components/ScenarioChip.qml
        qml/components/SlideConfirm.qml
        qml/components/ToastStack.qml
        qml/components/VerticalTile.qml
        qml/components/ValueModeBar.qml
        qml/components/AppearancePopup.qml
        qml/components/Badge.qml
        qml/components/Caption.qml
        qml/components/Cell.qml
        qml/components/ConfirmAlert.qml
        qml/components/Dock.qml
        qml/components/EditSheet.qml
        qml/components/Gauge.qml
        qml/components/Group.qml
        qml/components/Icon.qml
        qml/components/IosSwitch.qml
        qml/components/Island.qml
        qml/components/LogView.qml
        qml/components/PageBase.qml
        qml/components/PageHeader.qml
        qml/components/Panel.qml
        qml/components/ParamControl.qml
        qml/components/ParamDefs.qml
        qml/components/PortSheet.qml
        qml/components/RoundButton.qml
        qml/components/SearchField.qml
        qml/components/Segmented.qml
        qml/components/StatCard.qml
        qml/components/StatusIcon.qml
        qml/components/Stepper.qml
        qml/components/Theme.qml
        qml/components/ThemedScrollBar.qml

        qml/pages/OverviewPage.qml
        qml/pages/AtPage.qml
        qml/pages/ConnectionPage.qml
        qml/pages/CardsPage.qml
        qml/pages/LogsPage.qml
        qml/pages/DelayPage.qml
        qml/pages/DtcPage.qml
        qml/pages/VehiclePage.qml
        qml/pages/SimulationPage.qml
        qml/pages/SettingsPage.qml

    SOURCES
        src/core/ElmCore.cpp
        src/core/ElmCore.h

        src/core/EcuModel.cpp
        src/core/EcuModel.h

        src/core/ConnectionManager.cpp
        src/core/ConnectionManager.h

        src/core/LogManager.cpp
        src/core/LogManager.h

        src/core/DelayManager.cpp
        src/core/DelayManager.h

        src/core/interfaces/ITransport.h

        src/io/SerialTransport.cpp
        src/io/SerialTransport.h
        src/core/AppSettings.cpp
        src/core/AppSettings.h
        src/io/TcpTransport.cpp
        src/io/TcpTransport.h

    RESOURCES
        qml/components/qmldir
        qml/assets/fonts/Inter-Regular.ttf
        qml/assets/fonts/Inter-Medium.ttf
        qml/assets/fonts/Inter-SemiBold.ttf
        qml/assets/fonts/Inter-Bold.ttf
        qml/assets/fonts/Inter-ExtraBold.ttf

        qml/assets/icons/alert.svg
        qml/assets/icons/arrowUp.svg
        qml/assets/icons/bolt.svg
        qml/assets/icons/brand.svg
        qml/assets/icons/bt.svg
        qml/assets/icons/car.svg
        qml/assets/icons/check.svg
        qml/assets/icons/chevD.svg
        qml/assets/icons/chevR.svg
        qml/assets/icons/copy.svg
        qml/assets/icons/doc.svg
        qml/assets/icons/download.svg
        qml/assets/icons/flame.svg
        qml/assets/icons/gauge.svg
        qml/assets/icons/hourglass.svg
        qml/assets/icons/load.svg
        qml/assets/icons/minus.svg
        qml/assets/icons/moon.svg
        qml/assets/icons/overview.svg
        qml/assets/icons/palette.svg
        qml/assets/icons/pause.svg
        qml/assets/icons/pin.svg
        qml/assets/icons/play.svg
        qml/assets/icons/plug.svg
        qml/assets/icons/plus.svg
        qml/assets/icons/power.svg
        qml/assets/icons/reset.svg
        qml/assets/icons/sc-city.svg
        qml/assets/icons/sc-highway.svg
        qml/assets/icons/sc-idle.svg
        qml/assets/icons/sc-overheat.svg
        qml/assets/icons/sc-redline.svg
        qml/assets/icons/search.svg
        qml/assets/icons/sliders.svg
        qml/assets/icons/gear.svg
        qml/assets/icons/sparkle.svg
        qml/assets/icons/stop.svg
        qml/assets/icons/sun.svg
        qml/assets/icons/temp.svg
        qml/assets/icons/terminal.svg
        qml/assets/icons/throttle.svg
        qml/assets/icons/trash.svg
        qml/assets/icons/usb.svg
        qml/assets/icons/wifi.svg
        qml/assets/icons/winMax.svg
        qml/assets/icons/winMin.svg
        qml/assets/icons/winRestore.svg
        qml/assets/icons/x.svg

        readme.md
        .gitignore
)

set_target_properties(Elm327-Emulator PROPERTIES
    WIN32_EXECUTABLE TRUE
    # macOS: бандл .app — без Info.plist с описанием доступа система
    # не даёт приложению Bluetooth
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER com.github.iunreallx.elm327-emulator
    MACOSX_BUNDLE_BUNDLE_NAME "ELM327 Emulator"
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
)

if(Qt6Bluetooth_FOUND)
    target_sources(Elm327-Emulator PRIVATE src/io/BleTransport.cpp src/io/BleTransport.h)
    target_compile_definitions(Elm327-Emulator PRIVATE ELM_HAVE_BLE)
    target_link_libraries(Elm327-Emulator PRIVATE Qt6::Bluetooth)
endif()

target_compile_definitions(Elm327-Emulator PRIVATE ELM_APP_VERSION="${PROJECT_VERSION}"
                                                   ELM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# Самопроверка всего приложения (--self-test): интерфейс, TCP, порт, сбои
find_package(Qt6 REQUIRED COMPONENTS Test)
target_sources(Elm327-Emulator PRIVATE src/app/SelfTest.cpp src/app/SelfTest.h)
target_link_libraries(Elm327-Emulator PRIVATE Qt6::Test)

# Переводы интерфейса: i18n/*.ts -> .qm в ресурсах (:/i18n/...).
# Обновить строки после правок QML/C++: cmake --build build --target update_translations
find_package(Qt6 COMPONENTS LinguistTools)
if(Qt6LinguistTools_FOUND)
    qt_add_translations(TARGETS Elm327-Emulator
        TS_FILES i18n/elm327-emulator_ru.ts
        RESOURCE_PREFIX /i18n
        LUPDATE_OPTIONS -no-obsolete -locations none)
else()
    message(WARNING "Qt LinguistTools not found: the app builds in English only")
endif()

target_link_libraries(Elm327-Emulator
    PRIVATE elmcore Qt6::Quick Qt6::SerialPort Qt6::Network
)

# Тесты ядра: cmake --build build && ctest --test-dir build
option(ELM_BUILD_TESTS "Build core unit tests" ON)
if(ELM_BUILD_TESTS)
    find_package(Qt6 COMPONENTS Test)
    if(Qt6Test_FOUND)
        enable_testing()
        add_executable(tst_elmcore tests/tst_elmcore.cpp)
        target_link_libraries(tst_elmcore PRIVATE elmcore Qt6::Test)
        target_compile_definitions(tst_elmcore PRIVATE
            ELM_PROFILES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/profiles")
        add_test(NAME elmcore COMMAND tst_elmcore)

        # ядро за TCP-сервером (Wi-Fi): обмен, один клиент, обрыв связи
        add_executable(tst_transport
            tests/tst_transport.cpp
            src/core/ElmCore.cpp
            src/core/ElmCore.h
            src/core/DelayManager.cpp
            src/core/DelayManager.h
            src/io/TcpTransport.cpp
            src/io/TcpTransport.h
        )
        target_link_libraries(tst_transport PRIVATE elmcore Qt6::Network Qt6::Test)
        add_test(NAME transport COMMAND tst_transport)

        # что сохраняется между запусками (QSettings во временной папке)
        add_executable(tst_settings
            tests/tst_settings.cpp
            src/core/AppSettings.cpp
            src/core/AppSettings.h
            src/core/ConnectionManager.cpp
            src/core/ConnectionManager.h
            src/core/ElmCore.cpp
            src/core/ElmCore.h
            src/core/DelayManager.cpp
            src/core/DelayManager.h
            src/io/SerialTransport.cpp
            src/io/SerialTransport.h
            src/io/TcpTransport.cpp
            src/io/TcpTransport.h
        )
        target_link_libraries(tst_settings PRIVATE elmcore Qt6::SerialPort Qt6::Network Qt6::Test)
        if(Qt6Bluetooth_FOUND)
            target_sources(tst_settings PRIVATE src/io/BleTransport.cpp src/io/BleTransport.h)
            target_compile_definitions(tst_settings PRIVATE ELM_HAVE_BLE)
            target_link_libraries(tst_settings PRIVATE Qt6::Bluetooth)
        endif()
        add_test(NAME settings COMMAND tst_settings)
        # всё приложение без окна: страницы, Wi-Fi, порт, сбои, выход без ошибок QML
        add_test(NAME selftest COMMAND Elm327-Emulator --self-test)
        add_test(NAME selftest-ru COMMAND Elm327-Emulator --self-test ru)
        set_tests_properties(selftest selftest-ru PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
            TIMEOUT 180)
    endif()

    # tools/log2profile.py (лог терминала -> профиль машины)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        enable_testing()
        add_test(NAME log2profile
            COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_log2profile.py)
    endif()
endif()
