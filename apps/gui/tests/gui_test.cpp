#include <QSignalSpy>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QRegularExpression>
#include <QtTest>
#include "backend.h"

class GuiTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    PantryBackend* backend = nullptr;

    static QVariantMap find(const QVariantList& list, const QString& name) {
        for (const auto& v : list) if (v.toMap()["name"].toString() == name) return v.toMap();
        return {};
    }
private slots:
    void init() {
        QVERIFY(dir.isValid());
        delete backend;
        QFile::remove(dir.filePath("t.db"));
        backend = new PantryBackend;
        backend->open(dir.filePath("t.db"), PANTRY_TEST_DATA_DIR);
    }
    void cleanup() { delete backend; backend = nullptr; }

    void seedsLoaded() {
        QVERIFY(backend->recipes().size() >= 20);
        QVERIFY(!backend->prices().isEmpty());
        QVERIFY(!find(backend->prices(), "egg").isEmpty());
        QVERIFY(backend->inventory().isEmpty());
    }
    void itemCrudAndValidation() {
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        QVERIFY(backend->addItem("egg", 6, backend->today(), ""));   // หน่วยมาจากสูตรที่รู้จัก
        QCOMPARE(find(backend->inventory(), "egg")["unit"].toString(), QString("piece"));
        QVERIFY(!backend->addItem("milk", 1, "not-a-date", "ml"));
        QCOMPARE(errors.count(), 1);
        QVERIFY(backend->removeItem("egg"));
        QVERIFY(backend->inventory().isEmpty());
    }
    void userPriceMarkedConfirmed() {
        QVERIFY(!find(backend->prices(), "egg")["confirmed"].toBool());
        QVERIFY(backend->setPrice("egg", 12, 99.5));
        const auto egg = find(backend->prices(), "egg");
        QVERIFY(egg["confirmed"].toBool());
        QCOMPARE(egg["packSize"].toLongLong(), 12);
        QCOMPARE(egg["baht"].toDouble(), 99.5);
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        QVERIFY(!backend->setPrice("egg", 0, 10));
        QVERIFY(!backend->setPrice("egg", 10, -1));
        QCOMPARE(errors.count(), 2);
    }
    void recipeEditing() {
        QVERIFY(backend->saveRecipe("ไข่ทดสอบ", "egg=3, salt=2:g"));
        const auto r = find(backend->recipes(), "ไข่ทดสอบ");
        QCOMPARE(r["ingredients"].toList().size(), 2);
        QCOMPARE(r["editText"].toString(), QString("egg=3, salt=2"));
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        QVERIFY(!backend->saveRecipe("แย่", "egg"));          // ไม่มี =
        QVERIFY(!backend->saveRecipe("แย่", "egg=abc"));      // ปริมาณไม่ใช่เลข
        QVERIFY(!backend->saveRecipe("แย่", "ghost=1"));      // ไม่มีหน่วย
        QCOMPARE(errors.count(), 3);
        QVERIFY(backend->removeRecipe("ไข่ทดสอบ"));
        QVERIFY(find(backend->recipes(), "ไข่ทดสอบ").isEmpty());
    }
    void lotsAreSeparateAndRemovedIndividually() {
        QVERIFY(backend->addItem("egg", 6, "2999-01-01", ""));
        QVERIFY(backend->addItem("egg", 4, "2999-01-05", ""));
        QVERIFY(backend->addItem("egg", 2, "2999-01-01", ""));  // ล็อตเดิม บวกปริมาณ
        QCOMPARE(backend->inventory().size(), 2);
        QCOMPARE(backend->inventory()[0].toMap()["quantity"].toLongLong(), 8);
        QVERIFY(backend->removeItem("egg", "2999-01-01"));
        QCOMPARE(backend->inventory().size(), 1);
        QVERIFY(backend->removeItem("egg"));
        QVERIFY(backend->inventory().isEmpty());
    }
    void cookingDeductsStockAndRefusesShortage() {
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        QVERIFY(!backend->cookRecipe("ไข่ต้ม"));  // ยังไม่มีของ
        QCOMPARE(errors.count(), 1);
        QVERIFY(backend->addItem("egg", 10, "2999-01-01", ""));
        QVERIFY(backend->cookRecipe("ไข่ต้ม"));
        const auto left = find(backend->inventory(), "egg")["quantity"].toLongLong();
        QVERIFY(left < 10 && left >= 0);
        QVERIFY(!backend->cookRecipe("เมนูที่ไม่มีจริง"));
    }
    void buyingAddsLot() {
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        QVERIFY(backend->buyPacks("egg", 2, 10, "2999-02-01"));
        QCOMPARE(find(backend->inventory(), "egg")["quantity"].toLongLong(), 20);
        QCOMPARE(find(backend->inventory(), "egg")["unit"].toString(), QString("piece"));
        QVERIFY(!backend->buyPacks("egg", 0, 10, "2999-02-01"));
        QVERIFY(!backend->buyPacks("egg", 1, 10, "not-a-date"));
        QCOMPARE(errors.count(), 2);
        QCOMPARE(backend->dateAfter(0), backend->today());
    }
    void planTsvIsPasteableIntoSheets() {
        QVariantMap plan{{"startDate", "2026-12-03"}, {"method", "greedy"}, {"menus", QVariantList{"ไข่ต้ม", "ผัดผัก"}},
                         {"buy", QVariantList{QVariantMap{{"name", "egg"}, {"packs", 2}, {"packSize", 10}, {"unit", "piece"}, {"packBaht", 72.0}}}},
                         {"costBaht", 144.0}, {"budgetBaht", 300.0}};
        const QStringList lines = backend->planToTsv(plan).split('\n');
        QVERIFY(lines.contains("1\tไข่ต้ม"));
        QVERIFY(lines.contains("egg\t2\t10\tpiece\t72.00\t144.00"));
        QVERIFY(lines.contains("รวม\t\t\t\t\t144.00"));
    }
    void sheetSyncPostsJsonAndReportsResult() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QByteArray received;
        QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [&received, socket] {
                received += socket->readAll();
                const int split = received.indexOf("\r\n\r\n");
                if (split < 0) return;
                const int length = QRegularExpression("content-length: (\\d+)", QRegularExpression::CaseInsensitiveOption)
                                       .match(QString::fromLatin1(received.left(split))).captured(1).toInt();
                if (received.size() - split - 4 < length) return;
                const QByteArray body = "{\"ok\":true}";
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QSignalSpy notices(backend, &PantryBackend::notice);
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        const QVariantMap plan{{"feasible", true}, {"startDate", "2026-12-03"}, {"method", "greedy"},
                               {"menus", QVariantList{"ไข่ต้ม"}}, {"buy", QVariantList{}}, {"costBaht", 12.5}, {"budgetBaht", 100.0}};
        backend->syncToSheet(plan);  // ยังไม่ตั้งลิงก์
        QCOMPARE(errors.count(), 1);
        backend->setSheetUrl(QString("http://127.0.0.1:%1/exec").arg(server.serverPort()));
        backend->syncToSheet(plan);
        QTRY_COMPARE_WITH_TIMEOUT(notices.count(), 1, 10000);
        const auto doc = QJsonDocument::fromJson(received.mid(received.indexOf("\r\n\r\n") + 4)).object();
        QCOMPARE(doc["total"].toDouble(), 12.5);
        QCOMPARE(doc["menus"].toArray().first().toString(), QString("ไข่ต้ม"));
        backend->setSheetUrl("http://example.com/exec");  // http ที่ไม่ใช่เครื่องตัวเองต้องถูกปฏิเสธ
        backend->syncToSheet(plan);
        QCOMPARE(errors.count(), 2);
    }
    void availableBadge() {
        QVERIFY(backend->addItem("egg", 10, "2999-01-01", ""));
        QVERIFY(find(backend->recipes(), "ไข่ต้ม")["available"].toBool());
    }
    void planRunsAsyncAndReports() {
        QVERIFY(backend->addItem("egg", 10, "2999-01-01", ""));
        QVERIFY(backend->addItem("oil", 100, "2999-01-01", ""));
        QSignalSpy done(backend, &PantryBackend::planFinished);
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        backend->runPlan("greedy", 3, 500, "2026-12-01");
        QVERIFY(backend->planning());
        QVERIFY(done.wait(10000));
        QVERIFY(!backend->planning());
        QCOMPARE(errors.count(), 0);
        const QVariantMap r = done.first().first().toMap();
        QVERIFY(r["feasible"].toBool());
        QCOMPARE(r["menus"].toList().size(), 3);
        QVERIFY(r["costBaht"].toDouble() <= 500.0);
    }
    void planInputValidation() {
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        backend->runPlan("greedy", 2, 100, "2026-12-01");
        backend->runPlan("greedy", 3, -5, "2026-12-01");
        backend->runPlan("greedy", 3, 100, "2026-13-01");
        QCOMPARE(errors.count(), 3);
        QVERIFY(!backend->planning());
    }
    void infeasibleBudgetIsReported() {
        QSignalSpy done(backend, &PantryBackend::planFinished);
        backend->runPlan("greedy", 7, 0, "2026-12-01");
        QVERIFY(done.wait(10000));
        QVERIFY(!done.first().first().toMap()["feasible"].toBool());
    }
    void cpsatUnavailableIsReportedNotCrash() {
        if (backend->cpsatAvailable()) QSKIP("OR-Tools present");
        QSignalSpy errors(backend, &PantryBackend::errorOccurred);
        backend->runPlan("cpsat", 3, 300, "2026-12-01");
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 10000);
        QVERIFY(!backend->planning());
    }
};

QTEST_MAIN(GuiTest)
#include "gui_test.moc"
