#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <iomanip>
#include "pantry/inventory.hpp"
#include "pantry/price_book.hpp"
#include "pantry/recipe_matcher.hpp"
#include "pantry/planner.hpp"

namespace {
long long parse_integer(const char* value, bool positive = false) {
    long long result = 0;
    const std::string text(value);
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (error != std::errc{} || end != text.data() + text.size() || result < (positive ? 1 : 0))
        throw std::runtime_error(positive ? "value must be a positive integer" : "value must be a non-negative integer");
    return result;
}
bool valid_date(const std::string& value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') return false;
    int y=0,m=0,d=0;
    auto parse=[](const char* b,const char* e,int& n){ auto [p,ec]=std::from_chars(b,e,n); return ec==std::errc{}&&p==e; };
    if (!parse(value.data(),value.data()+4,y)||!parse(value.data()+5,value.data()+7,m)||!parse(value.data()+8,value.data()+10,d)) return false;
    return std::chrono::year_month_day{std::chrono::year{y},std::chrono::month{static_cast<unsigned>(m)},std::chrono::day{static_cast<unsigned>(d)}}.ok();
}
std::string today() {
    const auto date=std::chrono::year_month_day{std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())};
    char result[11];
    std::snprintf(result,sizeof(result),"%04d-%02u-%02u",int(date.year()),unsigned(date.month()),unsigned(date.day()));
    return result;
}
std::string date_after(const std::string& value,int offset) {
    const auto date=std::chrono::year_month_day{std::chrono::year{std::stoi(value.substr(0,4))},
        std::chrono::month{static_cast<unsigned>(std::stoi(value.substr(5,2)))},
        std::chrono::day{static_cast<unsigned>(std::stoi(value.substr(8,2)))}};
    const auto result=std::chrono::year_month_day{std::chrono::sys_days{date}+std::chrono::days{offset}};
    char out[11]; std::snprintf(out,sizeof(out),"%04d-%02u-%02u",int(result.year()),unsigned(result.month()),unsigned(result.day()));
    return out;
}
std::string database_path() { const char* p=std::getenv("PANTRY_DB"); return p ? p : "pantry.db"; }
void usage() {
    std::cerr << "Usage:\n  pantry item add <name> <quantity> <YYYY-MM-DD> [base-unit] | list | rm <name>\n"
              << "  pantry price set <name> <pack-size> <satang-per-pack>\n  pantry price list\n"
              << "  pantry recipe list | available\n"
              << "  pantry plan <greedy|cpsat> <days:3-7> <budget-satang> <start-date>\n"
              << "  pantry benchmark\n";
}
}

int main(int argc, char** argv) {
    try {
        if (argc < 3 && !(argc == 2 && std::string(argv[1]) == "benchmark")) { usage(); return 2; }
        const std::string group=argv[1], action=argc>2?argv[2]:"";
        const auto db_path=database_path();
        if (group=="item") {
            pantry::Inventory inventory(db_path);
            if (action=="add" && (argc==6 || argc==7)) {
                const std::string name=argv[3];
                if (name.find_first_not_of(" \t\r\n\f\v")==std::string::npos) throw std::runtime_error("item name must not be empty");
                const auto qty=parse_integer(argv[4]);
                if (!valid_date(argv[5])) throw std::runtime_error("expiry date must be a valid YYYY-MM-DD date");
                const auto recipes=pantry::load_recipes(PANTRY_RECIPE_SEED,db_path);
                (void)recipes;
                const std::string unit=argc==7?argv[6]:pantry::ingredient_unit(name,db_path);
                if(unit.empty()) throw std::runtime_error("base unit required for this ingredient; pass it as the final argument");
                inventory.upsert({name,qty,argv[5],unit}); std::cout<<"Saved "<<name<<' '<<qty<<' '<<unit<<'\n';
            } else if (action=="list" && argc==3) {
                (void)pantry::load_recipes(PANTRY_RECIPE_SEED,db_path);
                for (const auto& item:inventory.by_expiry()) std::cout<<item.name<<'\t'<<item.quantity<<' '<<item.unit<<'\t'<<item.expires_on<<'\n';
            } else if (action=="rm" && argc==4) {
                if (inventory.remove(argv[3])) std::cout<<"Removed "<<argv[3]<<'\n'; else std::cout<<"Not found: "<<argv[3]<<'\n';
            } else { usage(); return 2; }
        } else if (group=="price") {
            pantry::PriceBook prices(db_path);
            (void)pantry::load_recipes(PANTRY_RECIPE_SEED,db_path);
            pantry::load_price_seed(PANTRY_PRICE_SEED,prices);
            if (action=="set" && argc==6) {
                if(pantry::ingredient_unit(argv[3],db_path).empty()) throw std::runtime_error("add the ingredient with a base unit before setting its price");
                pantry::Price p{argv[3],parse_integer(argv[4],true),parse_integer(argv[5]),today(),true};
                if (!prices.set_user_price(p)) throw std::runtime_error("price must be non-negative and pack size positive");
                std::cout<<"Saved price for "<<p.name<<" ("<<p.updated_on<<")\n";
            } else if (action=="list" && argc==3) {
                for (const auto& p:prices.all()) std::cout<<p.name<<'\t'<<p.pack_size<<' '<<pantry::ingredient_unit(p.name,db_path)<<"/pack\t"<<p.satang_per_pack<<" satang\t"<<p.updated_on<<'\t'<<(p.confirmed?"user price":"unconfirmed sample")<<'\n';
            } else { usage(); return 2; }
        } else if (group=="recipe" && (action=="list" || action=="available") && argc==3) {
            pantry::Inventory inventory(database_path());
            const auto recipes=pantry::load_recipes(PANTRY_RECIPE_SEED,db_path);
            for (const auto& recipe:recipes) {
                std::cout<<recipe.name;
                if (action=="available") {
                    const auto missing=pantry::missing_for(recipe,inventory.by_expiry());
                    if (missing.empty()) std::cout<<"\tทำได้";
                    else { std::cout<<"\tขาด "; for (std::size_t i=0;i<missing.size();++i) { if(i) std::cout<<", "; const auto unit=pantry::ingredient_unit(missing[i].name,db_path); std::cout<<missing[i].name<<' '<<missing[i].quantity<<' '<<unit; } }
                }
                std::cout<<'\n';
            }
        } else if(group=="plan" && argc==6) {
            pantry::Inventory inventory(db_path);
            pantry::PriceBook prices(db_path);
            pantry::load_price_seed(PANTRY_PRICE_SEED,prices);
            const auto recipes=pantry::load_recipes(PANTRY_RECIPE_SEED,db_path);
            const auto meals=parse_integer(argv[3],true);
            if(meals>7) throw std::runtime_error("days must be between 3 and 7");
            pantry::PlanRequest request{static_cast<int>(meals),parse_integer(argv[4]),argv[5]};
            const std::string method=argv[2];
            std::unique_ptr<pantry::Planner> planner;
            if(method=="greedy") planner=std::make_unique<pantry::GreedyPlanner>();
            else if(method=="cpsat") planner=std::make_unique<pantry::CpSatPlanner>();
            else throw std::runtime_error("planner must be greedy or cpsat");
            auto plan=planner->plan(request,inventory.by_expiry(),recipes,prices);
            if(!plan.feasible) {
                std::cout<<"No feasible menu plan for this budget and stock.\n";
                for(const auto& name:plan.unpriced_items) std::cout<<"Missing price for: "<<name<<"\n";
                return 3;
            }
            std::cout<<"Plan ("<<method<<")\n";
            for(std::size_t i=0;i<plan.menus.size();++i) std::cout<<"Day "<<i+1<<": "<<plan.menus[i]<<'\n';
            std::cout<<"Buy:\n";
            if(plan.packs_to_buy.empty()) std::cout<<"  Nothing\n";
            for(const auto& p:plan.packs_to_buy) std::cout<<"  "<<p.name<<": "<<p.quantity<<" pack(s)\n";
            std::cout<<"Estimated total: "<<plan.cost_satang/100<<'.'<<std::setw(2)<<std::setfill('0')<<plan.cost_satang%100<<" baht\n"
                     <<"Value of expiring stock left unused: "<<plan.waste_value_satang/100<<'.'<<std::setw(2)<<plan.waste_value_satang%100<<" baht\n";
            for(const auto& name:plan.unpriced_items) std::cout<<"No price recorded for: "<<name<<" (not included in purchases)\n";
        } else if(group=="benchmark" && argc==2) {
            pantry::PriceBook prices(":memory:");
            pantry::load_price_seed(PANTRY_PRICE_SEED,prices);
            const auto recipes=pantry::load_recipes(PANTRY_RECIPE_SEED);
            const auto start=today();
            const std::vector<std::pair<std::string,std::vector<pantry::Item>>> cases={
                {"empty-stock",{}},
                {"near-expiry",{{"egg",4,start},{"rice",400,start}}},
                {"protein-vegetables",{{"chicken",300,start},{"vegetables",250,start},{"potato",200,date_after(start,3)}}},
                {"low-budget",{{"egg",2,start},{"rice",250,start}}},
                {"well-stocked",{{"egg",8,date_after(start,2)},{"rice",1000,date_after(start,3)},{"chicken",500,date_after(start,4)},{"oil",100,date_after(start,4)},{"potato",400,date_after(start,2)},{"vegetables",300,date_after(start,2)}}}
            };
            std::cout<<"scenario\tplanner\tfeasible\tcost_baht\twaste_baht\tZ_scaled\truntime_ms\n";
            for(std::size_t i=0;i<cases.size();++i) {
                pantry::PlanRequest req{3,i==3?1000:30000,start};
                for(const auto& method:std::vector<std::string>{"greedy","cpsat"}) {
                    if(method=="cpsat"&&!pantry::cp_sat_available()) { std::cout<<cases[i].first<<"\tcpsat\tunavailable\t-\t-\t-\t-\n"; continue; }
                    std::unique_ptr<pantry::Planner> planner=method=="greedy"?std::unique_ptr<pantry::Planner>(std::make_unique<pantry::GreedyPlanner>()):std::unique_ptr<pantry::Planner>(std::make_unique<pantry::CpSatPlanner>());
                    const auto before=std::chrono::steady_clock::now();
                    const auto plan=planner->plan(req,cases[i].second,recipes,prices);
                    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-before).count();
                    std::cout<<cases[i].first<<'\t'<<method<<'\t'<<(plan.feasible?"yes":"no")<<'\t'<<plan.cost_satang/100.0<<'\t'<<plan.waste_value_satang/100.0<<'\t'<<plan.objective_scaled<<'\t'<<ms<<'\n';
                }
            }
        } else { usage(); return 2; }
    } catch (const std::exception& error) { std::cerr<<"Error: "<<error.what()<<'\n'; return 1; }
    return 0;
}
