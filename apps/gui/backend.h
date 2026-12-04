#pragma once
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <memory>
#include "pantry/inventory.hpp"
#include "pantry/price_book.hpp"
#include "pantry/recipe_repository.hpp"

// สะพานระหว่าง core C++ กับ QML ข้อมูลส่งเป็น QVariantList/QVariantMap เพื่อให้ QML ใช้ตรง ๆ
// ฐานข้อมูลเป็นแหล่งข้อมูลหลัก หลังแก้ไขทุกครั้งจะอ่านใหม่แล้วส่งสัญญาณ changed
class PantryBackend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList inventory READ inventory NOTIFY changed)
    Q_PROPERTY(QVariantList prices READ prices NOTIFY changed)
    Q_PROPERTY(QVariantList recipes READ recipes NOTIFY changed)
    Q_PROPERTY(bool planning READ planning NOTIFY planningChanged)
    Q_PROPERTY(bool cpsatAvailable READ cpsatAvailable CONSTANT)
    Q_PROPERTY(QString today READ today CONSTANT)
    Q_PROPERTY(QString sheetUrl READ sheetUrl WRITE setSheetUrl NOTIFY sheetUrlChanged)
public:
    // seedDir ว่าง = ใช้ seed ที่ฝังไว้ใน qrc, dbPath ว่าง = ไฟล์ในโฟลเดอร์ข้อมูลแอป (หรือ $PANTRY_DB)
    explicit PantryBackend(QObject* parent = nullptr);
    void open(const QString& dbPath = {}, const QString& seedDir = {});

    QVariantList inventory() const { return inventory_; }
    QVariantList prices() const { return prices_; }
    QVariantList recipes() const { return recipes_; }
    bool planning() const { return planning_; }
    QString sheetUrl() const;
    void setSheetUrl(const QString& url);
    bool cpsatAvailable() const;
    QString today() const;

    Q_INVOKABLE bool addItem(const QString& name, qlonglong quantity, const QString& expiresOn, const QString& unit);
    // ลบล็อตเดียว (ชื่อ + วันหมดอายุ); expiresOn ว่าง = ลบทุกล็อตของชื่อนี้
    Q_INVOKABLE bool removeItem(const QString& name, const QString& expiresOn = {});
    Q_INVOKABLE bool setPrice(const QString& name, qlonglong packSize, double baht);
    // ingredientsText: "egg=2, oil=10:ml" (หน่วยใส่เฉพาะวัตถุดิบที่ยังไม่เคยมีหน่วย)
    Q_INVOKABLE bool saveRecipe(const QString& name, const QString& ingredientsText);
    Q_INVOKABLE bool removeRecipe(const QString& name);
    // ทำสูตรนี้วันนี้: หักวัตถุดิบจากสต็อก (ล็อตที่หมดก่อนก่อน) ถ้าของไม่พอจะไม่หักอะไรเลย
    Q_INVOKABLE bool cookRecipe(const QString& name);
    // ซื้อของตามรายการ: เพิ่มเป็นล็อตใหม่ จำนวน = packs × packSize
    Q_INVOKABLE bool buyPacks(const QString& name, qlonglong packs, qlonglong packSize, const QString& expiresOn);
    Q_INVOKABLE QString dateAfter(int days) const;
    // แผน + รายการซื้อเป็นตารางคั่นด้วยแท็บ (วางลง Google Sheets ได้ตรง ๆ)
    Q_INVOKABLE QString planToTsv(const QVariantMap& plan) const;
    Q_INVOKABLE void copyText(const QString& text);
    // ส่งแผนไป Google Sheet ผ่าน Apps Script web app (ดู apps/sheets/Code.gs) ที่ตั้งไว้ใน sheetUrl
    Q_INVOKABLE void syncToSheet(const QVariantMap& plan);
    Q_INVOKABLE void runPlan(const QString& method, int days, double budgetBaht, const QString& startDate);

signals:
    void changed();
    void planningChanged();
    void sheetUrlChanged();
    void errorOccurred(const QString& message);
    void notice(const QString& message);
    void planFinished(const QVariantMap& result);

private:
    void refresh();
    bool guarded(const char* what, const std::function<void()>& action);

    QString dbPath_;
    std::unique_ptr<QSettings> settings_;
    QNetworkAccessManager network_;
    std::unique_ptr<pantry::Inventory> inventoryDb_;
    std::unique_ptr<pantry::PriceBook> priceDb_;
    std::unique_ptr<pantry::RecipeRepository> recipeDb_;
    QVariantList inventory_, prices_, recipes_;
    bool planning_ = false;
    QFutureWatcher<QVariantMap> watcher_;
};
