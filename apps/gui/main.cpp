#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QDir>
#include "backend.h"

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("PantryPilot");
    app.setOrganizationName("PantryPilot");
    QQuickStyle::setStyle("Material");

    PantryBackend backend;
    backend.open();
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/PantryPilot/qml/Main.qml")));
    // ตัวช่วยตรวจ UI แบบไม่มีจอ: PANTRY_SCREENSHOT_DIR=<โฟลเดอร์> จะบันทึกภาพทุกแท็บแล้วปิดโปรแกรม
    if (const QString shots = qEnvironmentVariable("PANTRY_SCREENSHOT_DIR"); !shots.isEmpty() && !engine.rootObjects().isEmpty()) {
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QDir().mkpath(shots);
        auto* step = new int(0);
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [window, shots, step, b = &backend, &app] {
            if (*step > 0) window->grabWindow().save(QString("%1/tab%2.png").arg(shots).arg(*step - 1));
            if (*step >= 4) return app.quit();
            if (auto* tabs = window->findChild<QObject*>("tabs")) tabs->setProperty("currentIndex", *step);
            if (*step == 3) b->runPlan("greedy", 3, 300, b->today());
            ++*step;
        });
        timer->start(1200);
    }
    return app.exec();
}
