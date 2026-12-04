#include "backend.h"
#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtConcurrent>
#include <algorithm>
#include <chrono>
#include <cmath>
#include "pantry/planner.hpp"
#include "pantry/recipe_matcher.hpp"
#include "pantry/util.hpp"

namespace {
QString q(const std::string& s) { return QString::fromStdString(s); }
std::string s(const QString& v) { return v.toStdString(); }
std::string lower_key(std::string v) {
    std::ranges::transform(v, v.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return v;
}
double baht(std::int64_t satang) { return static_cast<double>(satang) / 100.0; }

int days_between(const std::string& from, const std::string& to) {
    auto parse = [](const std::string& v) {
        return std::chrono::sys_days{std::chrono::year_month_day{
            std::chrono::year{std::stoi(v.substr(0, 4))},
            std::chrono::month{static_cast<unsigned>(std::stoi(v.substr(5, 2)))},
            std::chrono::day{static_cast<unsigned>(std::stoi(v.substr(8, 2)))}}};
    };
    return static_cast<int>((parse(to) - parse(from)).count());
}

QString default_db_path() {
    if (const QByteArray env = qgetenv("PANTRY_DB"); !env.isEmpty()) return QString::fromLocal8Bit(env);
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/pantry.db";
}

// qrc อ่านผ่าน std::ifstream ไม่ได้ จึงคัดลอกออกเป็นไฟล์จริงก่อนนำเข้า
QString extract_seed(const QString& dbPath) {
    const QString dir = QFileInfo(dbPath).absolutePath() + "/seed";
    QDir().mkpath(dir);
    for (const char* name : {"recipes.json", "prices.json"}) {
        const QString target = dir + "/" + name;
        QFile::remove(target);
        if (!QFile::copy(QString(":/seed/") + name, target)) throw std::runtime_error(std::string("cannot extract seed ") + name);
        QFile::setPermissions(target, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    }
    return dir;
}
}  // namespace

PantryBackend::PantryBackend(QObject* parent) : QObject(parent) {
    connect(&watcher_, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        planning_ = false;
        emit planningChanged();
        const QVariantMap result = watcher_.result();
        if (result.contains("error")) emit errorOccurred(result["error"].toString());
        else emit planFinished(result);
    });
}

void PantryBackend::open(const QString& dbPath, const QString& seedDir) {
    dbPath_ = dbPath.isEmpty() ? default_db_path() : dbPath;
    settings_ = std::make_unique<QSettings>(QFileInfo(dbPath_).absolutePath() + "/settings.ini", QSettings::IniFormat);
    const std::string db = s(dbPath_);
    inventoryDb_ = std::make_unique<pantry::Inventory>(db);
    priceDb_ = std::make_unique<pantry::PriceBook>(db);
    recipeDb_ = std::make_unique<pantry::RecipeRepository>(db);
    try {
        const QString dir = seedDir.isEmpty() ? extract_seed(dbPath_) : seedDir;
        recipeDb_->import_seed(s(dir + "/recipes.json"));
        pantry::load_price_seed(s(dir + "/prices.json"), *priceDb_);
    } catch (const std::exception& e) {
        emit errorOccurred(QString("โหลดข้อมูลตัวอย่างไม่สำเร็จ: ") + e.what());
    }
    refresh();
}

QString PantryBackend::sheetUrl() const { return settings_ ? settings_->value("sheetUrl").toString() : QString(); }

void PantryBackend::setSheetUrl(const QString& url) {
    if (!settings_) return;
    settings_->setValue("sheetUrl", url.trimmed());
    settings_->sync();
    emit sheetUrlChanged();
}

bool PantryBackend::cpsatAvailable() const { return pantry::cp_sat_available(); }
QString PantryBackend::today() const { return q(pantry::local_today()); }

void PantryBackend::refresh() {
    const std::string now = pantry::local_today();
    const auto stock = inventoryDb_->by_expiry();
    inventory_.clear();
    for (const auto& it : stock) {
        const int left = days_between(now, it.expires_on);
        inventory_.push_back(QVariantMap{{"name", q(it.name)}, {"quantity", qlonglong(it.quantity)},
                                         {"expiresOn", q(it.expires_on)}, {"unit", q(it.unit)},
                                         {"daysLeft", left}, {"expired", left < 0}});
    }
    auto prices = priceDb_->all();
    std::ranges::sort(prices, {}, &pantry::Price::name);
    prices_.clear();
    for (const auto& p : prices)
        prices_.push_back(QVariantMap{{"name", q(p.name)}, {"packSize", qlonglong(p.pack_size)},
                                      {"baht", baht(p.satang_per_pack)}, {"updatedOn", q(p.updated_on)},
                                      {"confirmed", p.confirmed}, {"unit", q(recipeDb_->unit_of(p.name))}});
    recipes_.clear();
    for (const auto& r : recipeDb_->all()) {
        QVariantList ingredients;
        QStringList text, edit;
        for (const auto& i : r.ingredients) {
            const QString unit = q(recipeDb_->unit_of(i.name));
            ingredients.push_back(QVariantMap{{"name", q(i.name)}, {"quantity", qlonglong(i.quantity)}, {"unit", unit}});
            text << QString("%1 %2%3").arg(q(i.name)).arg(i.quantity).arg(unit);
            edit << QString("%1=%2").arg(q(i.name)).arg(i.quantity);
        }
        recipes_.push_back(QVariantMap{{"name", q(r.name)}, {"ingredients", ingredients}, {"text", text.join(", ")}, {"editText", edit.join(", ")},
                                       {"available", pantry::missing_for(r, stock).empty()}});
    }
    emit changed();
}

bool PantryBackend::guarded(const char* what, const std::function<void()>& action) {
    try {
        action();
    } catch (const std::exception& e) {
        emit errorOccurred(QString("%1: %2").arg(what, e.what()));
        return false;
    }
    refresh();
    return true;
}

bool PantryBackend::addItem(const QString& name, qlonglong quantity, const QString& expiresOn, const QString& unit) {
    return guarded("เพิ่มของไม่สำเร็จ", [&] {
        std::string u = pantry::trim(s(unit));
        if (u.empty()) u = recipeDb_->unit_of(pantry::trim(s(name)));
        inventoryDb_->upsert({pantry::trim(s(name)), quantity, s(expiresOn), u});
    });
}

bool PantryBackend::removeItem(const QString& name, const QString& expiresOn) {
    return guarded("ลบของไม่สำเร็จ", [&] {
        if (expiresOn.isEmpty()) inventoryDb_->remove(s(name));
        else inventoryDb_->remove_lot(s(name), s(expiresOn));
    });
}

bool PantryBackend::setPrice(const QString& name, qlonglong packSize, double bahtValue) {
    return guarded("บันทึกราคาไม่สำเร็จ", [&] {
        if (!std::isfinite(bahtValue) || bahtValue < 0 || bahtValue > 1e9) throw std::invalid_argument("ราคาไม่ถูกต้อง");
        if (!priceDb_->set_user_price({pantry::trim(s(name)), packSize, std::llround(bahtValue * 100), pantry::local_today(), true}))
            throw std::invalid_argument("ชื่อต้องไม่ว่าง และขนาดแพ็กต้องมากกว่า 0");
    });
}

bool PantryBackend::saveRecipe(const QString& name, const QString& ingredientsText) {
    return guarded("บันทึกสูตรไม่สำเร็จ", [&] {
        pantry::Recipe recipe{pantry::trim(s(name)), {}};
        std::map<std::string, std::string> units;
        for (const QString& raw : ingredientsText.split(QRegularExpression("[,;\\n]"), Qt::SkipEmptyParts)) {
            const std::string token = pantry::trim(s(raw));
            if (token.empty()) continue;
            const auto eq = token.find('=');
            if (eq == std::string::npos) throw std::invalid_argument("รูปแบบต้องเป็น ชื่อ=ปริมาณ เช่น egg=2, oil=10:ml");
            const std::string ingredient = pantry::trim(token.substr(0, eq));
            std::string amount = pantry::trim(token.substr(eq + 1));
            if (const auto colon = amount.find(':'); colon != std::string::npos) {
                units[ingredient] = pantry::trim(amount.substr(colon + 1));
                amount = pantry::trim(amount.substr(0, colon));
            }
            bool ok = false;
            const qlonglong quantity = QString::fromStdString(amount).toLongLong(&ok);
            if (!ok) throw std::invalid_argument("ปริมาณของ " + ingredient + " ต้องเป็นจำนวนเต็ม");
            recipe.ingredients.push_back({ingredient, quantity});
        }
        recipeDb_->upsert_recipe(recipe, units);
    });
}

bool PantryBackend::cookRecipe(const QString& name) {
    try {
        const auto all = recipeDb_->all();
        const auto recipe = std::ranges::find_if(all, [&](const pantry::Recipe& r) { return QString::compare(q(r.name), name, Qt::CaseInsensitive) == 0; });
        if (recipe == all.end()) throw std::invalid_argument("ไม่พบสูตร");
        const auto missing = inventoryDb_->consume(recipe->ingredients, pantry::local_today());
        if (!missing.empty()) {
            QStringList names;
            for (const auto& m : missing) names << q(m);
            emit errorOccurred(QString("ของไม่พอสำหรับ %1: %2").arg(name, names.join(", ")));
            return false;
        }
    } catch (const std::exception& e) {
        emit errorOccurred(QString("ทำสูตรไม่สำเร็จ: ") + e.what());
        return false;
    }
    refresh();
    emit notice(QString("หักของสำหรับ %1 แล้ว").arg(name));
    return true;
}

bool PantryBackend::buyPacks(const QString& name, qlonglong packs, qlonglong packSize, const QString& expiresOn) {
    const bool ok = guarded("บันทึกการซื้อไม่สำเร็จ", [&] {
        if (packs <= 0 || packSize <= 0 || packs > 1'000'000 || packSize > 1'000'000'000)
            throw std::invalid_argument("จำนวนแพ็กหรือขนาดแพ็กไม่ถูกต้อง");
        const std::string ingredient = pantry::trim(s(name));
        inventoryDb_->upsert({ingredient, packs * packSize, s(expiresOn), recipeDb_->unit_of(ingredient)});
    });
    if (ok) emit notice(QString("เพิ่ม %1 เข้าสต็อกแล้ว").arg(name));
    return ok;
}

QString PantryBackend::dateAfter(int days) const { return q(pantry::date_after(pantry::local_today(), days)); }

QString PantryBackend::planToTsv(const QVariantMap& plan) const {
    QStringList lines;
    lines << QString("PantryPilot\tเริ่ม %1\t%2").arg(plan["startDate"].toString(), plan["method"].toString());
    lines << "วัน\tเมนู";
    const QVariantList menus = plan["menus"].toList();
    for (int i = 0; i < menus.size(); ++i) lines << QString("%1\t%2").arg(i + 1).arg(menus[i].toString());
    lines << "";
    lines << "วัตถุดิบ\tแพ็ก\tขนาดแพ็ก\tหน่วย\tราคา/แพ็ก (บาท)\tรวม (บาท)";
    for (const auto& v : plan["buy"].toList()) {
        const QVariantMap b = v.toMap();
        lines << QString("%1\t%2\t%3\t%4\t%5\t%6").arg(b["name"].toString()).arg(b["packs"].toLongLong())
                     .arg(b["packSize"].toLongLong()).arg(b["unit"].toString())
                     .arg(b["packBaht"].toDouble(), 0, 'f', 2).arg(b["packs"].toLongLong() * b["packBaht"].toDouble(), 0, 'f', 2);
    }
    lines << QString("รวม\t\t\t\t\t%1").arg(plan["costBaht"].toDouble(), 0, 'f', 2);
    lines << QString("งบ\t\t\t\t\t%1").arg(plan["budgetBaht"].toDouble(), 0, 'f', 2);
    return lines.join('\n') + '\n';
}

void PantryBackend::copyText(const QString& text) {
    if (auto* clipboard = QGuiApplication::clipboard()) clipboard->setText(text);
    emit notice("คัดลอกแล้ว วางลง Google Sheets ได้เลย");
}

void PantryBackend::syncToSheet(const QVariantMap& plan) {
    const QUrl url(sheetUrl());
    const bool local = url.host() == "127.0.0.1" || url.host() == "localhost";  // http เฉพาะเครื่องตัวเอง (ใช้ทดสอบ)
    if (!url.isValid() || (url.scheme() != "https" && !(url.scheme() == "http" && local)))
        return emit errorOccurred("ยังไม่ได้ตั้งลิงก์ Google Sheet (ต้องเป็น https://script.google.com/...)");
    if (!plan.value("feasible").toBool()) return emit errorOccurred("ยังไม่มีแผนที่ส่งได้");
    QJsonObject body = QJsonObject::fromVariantMap(plan);
    body["total"] = plan["costBaht"].toDouble();
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(20000);
    QNetworkReply* reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError)
            emit errorOccurred("ส่งไป Google Sheet ไม่สำเร็จ: " + reply->errorString());
        else if (!answer.value("ok").toBool())
            emit errorOccurred("Google Sheet ตอบกลับไม่ถูกต้อง ตรวจว่า deploy Apps Script เป็น 'Anyone' และคัดลอกลิงก์ถูกต้อง");
        else
            emit notice("ส่งแผนไป Google Sheet แล้ว");
    });
}

bool PantryBackend::removeRecipe(const QString& name) {
    return guarded("ลบสูตรไม่สำเร็จ", [&] { recipeDb_->remove_recipe(s(name)); });
}

void PantryBackend::runPlan(const QString& method, int days, double budgetBaht, const QString& startDate) {
    if (planning_) return;
    if (days < 3 || days > 7) return emit errorOccurred("จำนวนวันต้องอยู่ระหว่าง 3-7");
    if (!std::isfinite(budgetBaht) || budgetBaht < 0 || budgetBaht > 1e9) return emit errorOccurred("งบไม่ถูกต้อง");
    if (!pantry::valid_date(s(startDate))) return emit errorOccurred("วันเริ่มต้องเป็น YYYY-MM-DD ที่มีจริง");
    const pantry::PlanRequest request{days, std::llround(budgetBaht * 100), s(startDate)};
    // ถ่ายสำเนาข้อมูลไปให้ thread ทำงาน (ห้ามใช้ connection SQLite ข้าม thread)
    auto stock = inventoryDb_->by_expiry();
    auto recipes = recipeDb_->all();
    const std::string db = s(dbPath_);
    const bool cpsat = method == "cpsat";
    std::map<std::string, std::string> units;  // หน่วยฐานของแต่ละวัตถุดิบ (อ่านที่นี่ เพราะ thread อื่นใช้ connection นี้ไม่ได้)
    for (const auto& r : recipes) for (const auto& i : r.ingredients) units[lower_key(i.name)] = recipeDb_->unit_of(i.name);
    planning_ = true;
    emit planningChanged();
    watcher_.setFuture(QtConcurrent::run([=]() -> QVariantMap {
        try {
            pantry::PriceBook book(db);
            const pantry::Plan plan = cpsat ? pantry::CpSatPlanner().plan(request, stock, recipes, book)
                                            : pantry::GreedyPlanner().plan(request, stock, recipes, book);
            QVariantList menus, buy, unpriced;
            for (const auto& m : plan.menus) menus << q(m);
            for (const auto& b : plan.packs_to_buy) {
                const auto price = book.find(b.name);
                buy.push_back(QVariantMap{{"name", q(b.name)}, {"packs", qlonglong(b.quantity)},
                                          {"packSize", qlonglong(price ? price->pack_size : 0)},
                                          {"unit", q(units.contains(lower_key(b.name)) ? units.at(lower_key(b.name)) : std::string())},
                                          {"packBaht", baht(price ? price->satang_per_pack : 0)}});
            }
            for (const auto& n : plan.unpriced_items) unpriced << q(n);
            return {{"feasible", plan.feasible}, {"menus", menus}, {"buy", buy}, {"unpriced", unpriced},
                    {"costBaht", baht(plan.cost_satang)}, {"wasteBaht", baht(plan.waste_value_satang)},
                    {"method", QString(cpsat ? "cpsat" : "greedy")}, {"startDate", q(request.start_date)}, {"budgetBaht", baht(request.budget_satang)}};
        } catch (const std::exception& e) {
            return {{"error", QString("วางแผนไม่สำเร็จ: ") + e.what()}};
        }
    }));
}
