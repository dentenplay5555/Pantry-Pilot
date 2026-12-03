#pragma once
#include <QFutureWatcher>
#include <QObject>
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
public:
    // seedDir ว่าง = ใช้ seed ที่ฝังไว้ใน qrc, dbPath ว่าง = ไฟล์ในโฟลเดอร์ข้อมูลแอป (หรือ $PANTRY_DB)
    explicit PantryBackend(QObject* parent = nullptr);
    void open(const QString& dbPath = {}, const QString& seedDir = {});

    QVariantList inventory() const { return inventory_; }
    QVariantList prices() const { return prices_; }
    QVariantList recipes() const { return recipes_; }
    bool planning() const { return planning_; }
    bool cpsatAvailable() const;
    QString today() const;

    Q_INVOKABLE bool addItem(const QString& name, qlonglong quantity, const QString& expiresOn, const QString& unit);
    // ลบล็อตเดียว (ชื่อ + วันหมดอายุ); expiresOn ว่าง = ลบทุกล็อตของชื่อนี้
    Q_INVOKABLE bool removeItem(const QString& name, const QString& expiresOn = {});
    Q_INVOKABLE bool setPrice(const QString& name, qlonglong packSize, double baht);
    // ingredientsText: "egg=2, oil=10:ml" (หน่วยใส่เฉพาะวัตถุดิบที่ยังไม่เคยมีหน่วย)
    Q_INVOKABLE bool saveRecipe(const QString& name, const QString& ingredientsText);
    Q_INVOKABLE bool removeRecipe(const QString& name);
    Q_INVOKABLE void runPlan(const QString& method, int days, double budgetBaht, const QString& startDate);

signals:
    void changed();
    void planningChanged();
    void errorOccurred(const QString& message);
    void planFinished(const QVariantMap& result);

private:
    void refresh();
    bool guarded(const char* what, const std::function<void()>& action);

    QString dbPath_;
    std::unique_ptr<pantry::Inventory> inventoryDb_;
    std::unique_ptr<pantry::PriceBook> priceDb_;
    std::unique_ptr<pantry::RecipeRepository> recipeDb_;
    QVariantList inventory_, prices_, recipes_;
    bool planning_ = false;
    QFutureWatcher<QVariantMap> watcher_;
};
