#include "pantry/planner.hpp"
#include "pantry/util.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cctype>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace pantry {
namespace {
std::string lower(std::string s) { for (char& c:s) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
using Needs = std::map<std::string,std::int64_t>;
Needs aggregate(const Recipe& r) { Needs n; for (const auto& i:r.ingredients) n[lower(i.name)]+=i.quantity; return n; }
std::string add_days(const std::string& from, int offset) {
    using namespace std::chrono;
    int y=0,m=0,d=0;
    try { y=std::stoi(from.substr(0,4)); m=std::stoi(from.substr(5,2)); d=std::stoi(from.substr(8,2)); }
    catch (...) { throw std::invalid_argument("start date must be YYYY-MM-DD"); }
    const year_month_day date{year{y},month{static_cast<unsigned>(m)},day{static_cast<unsigned>(d)}};
    if (from.size()!=10 || from[4]!='-' || from[7]!='-' || !date.ok()) throw std::invalid_argument("start date must be a valid YYYY-MM-DD date");
    const year_month_day result{sys_days{date}+std::chrono::days{offset}};
    char buf[11]; std::snprintf(buf,sizeof(buf),"%04d-%02u-%02u",int(result.year()),unsigned(result.month()),unsigned(result.day()));
    return buf;
}
int day_distance(const std::string& from,const std::string& to) {
    using namespace std::chrono;
    auto parse=[](const std::string& s){
        if(s.size()!=10||s[4]!='-'||s[7]!='-')return year_month_day{};
        return year_month_day{year{std::stoi(s.substr(0,4))},
            month{static_cast<unsigned>(std::stoi(s.substr(5,2)))},
            day{static_cast<unsigned>(std::stoi(s.substr(8,2)))}};
    };
    const auto a=parse(from),b=parse(to);
    if(!a.ok()||!b.ok())return std::numeric_limits<int>::max();
    return static_cast<int>((sys_days{b}-sys_days{a}).count());
}
std::int64_t scaled_unit_value(const PriceBook& prices, const std::string& ingredient) {
    const auto p=prices.find(ingredient);
    return p && p->pack_size>0 ? p->satang_per_pack * kValueScale / p->pack_size : 0;
}
std::int64_t pool_value(const PlanRequest& request,const std::vector<Item>& stock,const PriceBook& prices) {
    const std::string end=add_days(request.start_date,request.meals-1);
    std::int64_t total=0;
    for (const auto& item:stock) if (item.expires_on>=request.start_date && item.expires_on<=end)
        total+=item.quantity*scaled_unit_value(prices,item.name);
    return total/kValueScale;
}
}

std::int64_t objective_scaled(const PlanRequest& request,std::int64_t cost,std::int64_t waste,std::int64_t pool) {
    // alpha=beta=1; cross-multiply the nonzero denominators to keep CP-SAT integral.
    if (request.budget_satang>0 && pool>0)
        return cost*pool + waste*request.budget_satang;
    if (request.budget_satang>0) return cost;
    if (pool>0) return waste;
    return 0;
}

Plan GreedyPlanner::plan(const PlanRequest& request,const std::vector<Item>& stock,
                         const std::vector<Recipe>& recipes,const PriceBook& prices) const {
    if (request.meals<3 || request.meals>7 || request.budget_satang<0) throw std::invalid_argument("plan requires 3-7 meals and a non-negative budget");
    (void)add_days(request.start_date,request.meals-1);
    Plan result;
    // ของในสต็อกเก็บเป็นล็อตเรียงตามวันหมดอายุ ใช้ล็อตที่หมดก่อนก่อน (FEFO)
    struct Lot { std::string expires_on; std::int64_t left; };
    std::map<std::string,std::vector<Lot>> lots;
    std::map<std::string,std::int64_t> bought_left, packs;
    for (const auto& item:stock) lots[lower(item.name)].push_back({item.expires_on,item.quantity});
    for (auto& [name,list]:lots) std::stable_sort(list.begin(),list.end(),[](const Lot& a,const Lot& b){return a.expires_on<b.expires_on;});
    const auto plan_end=add_days(request.start_date,request.meals-1);
    struct Draw { std::int64_t used=0, score=0; };
    // ดึงของจากล็อตที่ยังไม่หมดอายุ ณ วัน date จำนวนไม่เกิน need; commit=false คือแค่คำนวณ
    auto draw=[&](const std::string& name,const std::string& date,std::int64_t need,bool commit) {
        Draw out;
        const auto value=scaled_unit_value(prices,name);
        for(auto& lot:lots[name]) {
            if(need<=0) break;
            if(lot.left<=0 || lot.expires_on<date) continue;
            const auto take=std::min(lot.left,need);
            if(lot.expires_on<=plan_end) {
                const auto urgency=std::max(1,request.meals-day_distance(request.start_date,lot.expires_on));
                out.score+=take*value*urgency;
            }
            out.used+=take; need-=take;
            if(commit) lot.left-=take;
        }
        return out;
    };
    std::map<std::string,int> uses;
    for(int meal=0;meal<request.meals;++meal) {
        const auto date=add_days(request.start_date,meal);
        std::size_t best=recipes.size();
        std::int64_t best_score=-1,best_cost=std::numeric_limits<std::int64_t>::max();
        std::set<std::string> missing_prices;
        for(std::size_t ri=0;ri<recipes.size();++ri) {
            const auto& recipe=recipes[ri];
            if(uses[recipe.name]>=2) continue;
            std::int64_t extra=0,score=0;
            bool possible=true;
            for(const auto& [name,need]:aggregate(recipe)) {
                const auto drawn=draw(name,date,need,false);
                const auto use_old=drawn.used;
                score+=drawn.score;
                const auto from_bought=std::min(bought_left[name],need-use_old);
                const auto remaining=need-use_old-from_bought;
                if(remaining>0) {
                    auto price=prices.find(name);
                    if(!price) { possible=false; missing_prices.insert(name); break; }
                    const auto count=(remaining+price->pack_size-1)/price->pack_size;
                    if(price->satang_per_pack>0 && count>(std::numeric_limits<std::int64_t>::max()-extra)/price->satang_per_pack) { possible=false; break; }
                    extra+=count*price->satang_per_pack;
                }
            }
            if(!possible || result.cost_satang+extra>request.budget_satang) continue;
            if(score>best_score || (score==best_score && extra<best_cost)) { best=ri; best_score=score; best_cost=extra; }
        }
        if(best==recipes.size()) { result.unpriced_items.assign(missing_prices.begin(),missing_prices.end()); return result; }
        const auto& recipe=recipes[best];
        for(const auto& [name,need]:aggregate(recipe)) {
            const auto use_old=draw(name,date,need,true).used;
            const auto use_bought=std::min(bought_left[name],need-use_old); bought_left[name]-=use_bought;
            const auto remaining=need-use_old-use_bought;
            if(remaining>0) {
                const auto price=prices.find(name).value();
                const auto count=(remaining+price.pack_size-1)/price.pack_size;
                packs[name]+=count; bought_left[name]+=count*price.pack_size-remaining;
                result.cost_satang+=count*price.satang_per_pack;
            }
        }
        result.menus.push_back(recipe.name); ++uses[recipe.name];
    }
    const auto end=add_days(request.start_date,request.meals-1);
    for(const auto& [name,list]:lots) for(const auto& lot:list) if(lot.expires_on>=request.start_date && lot.expires_on<=end)
        result.waste_value_satang+=lot.left*scaled_unit_value(prices,name);
    result.waste_value_satang/=kValueScale;
    for(const auto& [name,count]:packs) result.packs_to_buy.push_back({name,count});
    result.objective_scaled=objective_scaled(request,result.cost_satang,result.waste_value_satang,pool_value(request,stock,prices));
    result.feasible=true;
    return result;
}
} // namespace pantry
