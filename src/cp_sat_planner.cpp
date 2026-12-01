#include "pantry/planner.hpp"
#include "pantry/util.hpp"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <map>
#include <set>
#include <stdexcept>
#include <cstdio>
#ifdef PANTRY_WITH_ORTOOLS
#include "ortools/sat/cp_model.h"
#endif

namespace pantry {
namespace {
std::string lower_name(std::string value) {
    for (char& c:value) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
std::string plus_days(const std::string& value,int offset) {
    using namespace std::chrono;
    if(value.size()!=10 || value[4]!='-' || value[7]!='-') throw std::invalid_argument("start date must be YYYY-MM-DD");
    int y=std::stoi(value.substr(0,4)),m=std::stoi(value.substr(5,2)),d=std::stoi(value.substr(8,2));
    year_month_day start{year{y},month{static_cast<unsigned>(m)},day{static_cast<unsigned>(d)}};
    if(!start.ok()) throw std::invalid_argument("start date must be a valid YYYY-MM-DD date");
    auto end=year_month_day{sys_days{start}+days{offset}};
    char out[11]; std::snprintf(out,sizeof(out),"%04d-%02u-%02u",int(end.year()),unsigned(end.month()),unsigned(end.day()));
    return out;
}
}

bool cp_sat_available() {
#ifdef PANTRY_WITH_ORTOOLS
    return true;
#else
    return false;
#endif
}

Plan CpSatPlanner::plan(const PlanRequest& request,const std::vector<Item>& stock,
                        const std::vector<Recipe>& recipes,const PriceBook& prices) const {
#ifndef PANTRY_WITH_ORTOOLS
    (void)request; (void)stock; (void)recipes; (void)prices;
    throw std::runtime_error("CP-SAT is unavailable. Configure with -DORTOOLS_ROOT=/path/to/or-tools.");
#else
    using namespace operations_research::sat;
    if(request.meals<3 || request.meals>7 || request.budget_satang<0) throw std::invalid_argument("plan requires 3-7 meals and a non-negative budget");
    const auto end=plus_days(request.start_date,request.meals-1);
    std::set<std::string> ingredient_set;
    std::map<std::string,std::int64_t> stock_qty;
    std::map<std::string,std::string> expiry;
    for(const auto& i:stock) { auto k=lower_name(i.name); ingredient_set.insert(k); stock_qty[k]+=i.quantity; expiry[k]=i.expires_on; }
    std::vector<std::map<std::string,std::int64_t>> needs;
    for(const auto& recipe:recipes) {
        std::map<std::string,std::int64_t> row;
        for(const auto& i:recipe.ingredients) { auto k=lower_name(i.name); row[k]+=i.quantity; ingredient_set.insert(k); }
        needs.push_back(std::move(row));
    }
    std::vector<std::string> ingredients(ingredient_set.begin(),ingredient_set.end());
    std::map<std::string,int> ii;
    for(int i=0;i<(int)ingredients.size();++i) ii[ingredients[i]]=i;
    CpModelBuilder model;
    std::vector<std::vector<BoolVar>> x(recipes.size(),std::vector<BoolVar>(request.meals));
    for(int r=0;r<(int)recipes.size();++r) for(int m=0;m<request.meals;++m) x[r][m]=model.NewBoolVar();
    for(int m=0;m<request.meals;++m) { LinearExpr sum; for(int r=0;r<(int)recipes.size();++r) sum+=x[r][m]; model.AddEquality(sum,1); }
    for(int r=0;r<(int)recipes.size();++r) { LinearExpr count; for(int m=0;m<request.meals;++m) count+=x[r][m]; model.AddLessOrEqual(count,2); }

    std::vector<IntVar> packs(ingredients.size());
    std::vector<std::vector<IntVar>> from_stock(ingredients.size(),std::vector<IntVar>(request.meals));
    std::vector<std::int64_t> pack_price(ingredients.size(),0),pack_size(ingredients.size(),0),unit_value(ingredients.size(),0);
    std::vector<bool> has_price(ingredients.size(),false);
    std::int64_t waste_pool=0;
    std::int64_t pack_count_bound=0;
    for(int i=0;i<(int)ingredients.size();++i) {
        auto p=prices.find(ingredients[i]);
        if(p) { has_price[i]=true; pack_price[i]=p->satang_per_pack; pack_size[i]=p->pack_size; unit_value[i]=p->satang_per_pack*kValueScale/p->pack_size; }
        std::int64_t max_need=0;
        for(int r=0;r<(int)recipes.size();++r) max_need+=needs[r][ingredients[i]]*request.meals;
        std::int64_t max_packs=pack_size[i]>0 ? max_need/pack_size[i]+1 : 0;
        pack_count_bound+=max_packs;
        packs[i]=model.NewIntVar(operations_research::Domain(0,max_packs));
        for(int m=0;m<request.meals;++m) {
            from_stock[i][m]=model.NewIntVar(operations_research::Domain(0,max_need));
            LinearExpr demand;
            for(int r=0;r<(int)recipes.size();++r) if(needs[r].contains(ingredients[i])) demand+=needs[r].at(ingredients[i])*x[r][m];
            model.AddLessOrEqual(from_stock[i][m],demand);
            if(expiry.contains(ingredients[i]) && plus_days(request.start_date,m)>expiry[ingredients[i]]) model.AddEquality(from_stock[i][m],0);
        }
        LinearExpr total_demand,stock_used;
        for(int r=0;r<(int)recipes.size();++r) if(needs[r].contains(ingredients[i]))
            for(int m=0;m<request.meals;++m) total_demand+=needs[r].at(ingredients[i])*x[r][m];
        for(int m=0;m<request.meals;++m) stock_used+=from_stock[i][m];
        model.AddLessOrEqual(stock_used,stock_qty[ingredients[i]]);
        model.AddLessOrEqual(total_demand,stock_used+pack_size[i]*packs[i]);
        if(pack_size[i]==0) model.AddEquality(packs[i],0);
        if(expiry.contains(ingredients[i]) && expiry[ingredients[i]]>=request.start_date && expiry[ingredients[i]]<=end)
            waste_pool+=stock_qty[ingredients[i]]*unit_value[i];
    }
    LinearExpr total_cost;
    for(int i=0;i<(int)ingredients.size();++i) total_cost+=pack_price[i]*packs[i];
    model.AddLessOrEqual(total_cost,request.budget_satang);
    LinearExpr waste;
    for(int i=0;i<(int)ingredients.size();++i) if(expiry.contains(ingredients[i]) && expiry[ingredients[i]]>=request.start_date && expiry[ingredients[i]]<=end) {
        LinearExpr used; for(int m=0;m<request.meals;++m) used+=from_stock[i][m];
        waste+=unit_value[i]*(stock_qty[ingredients[i]]-used);
    }
    LinearExpr objective;
    LinearExpr primary;
    if(request.budget_satang>0 && waste_pool>0) primary=waste*request.budget_satang+total_cost*waste_pool; // ทั้งสองพจน์คูณ kValueScale
    else if(request.budget_satang>0) primary=total_cost;  // พจน์เดียว ไม่ต้องปรับสเกล
    else if(waste_pool>0) primary=waste;
    LinearExpr pack_count;
    for(const auto& value:packs) pack_count+=value;
    const std::int64_t tie_break_scale=std::max<std::int64_t>(1,pack_count_bound+1);
    objective=primary*tie_break_scale+pack_count;
    model.Minimize(objective);
    const auto response=Solve(model.Build());
    if(response.status()!=CpSolverStatus::OPTIMAL && response.status()!=CpSolverStatus::FEASIBLE) {
        Plan failed;
        std::set<std::string> missing;
        for(int i=0;i<(int)ingredients.size();++i) if(!has_price[i])
            for(const auto& row:needs) if(row.contains(ingredients[i]) && row.at(ingredients[i])*std::min(2,request.meals)>stock_qty[ingredients[i]]) missing.insert(ingredients[i]);
        failed.unpriced_items.assign(missing.begin(),missing.end());
        return failed;
    }
    Plan out; out.feasible=true;
    for(int m=0;m<request.meals;++m) for(int r=0;r<(int)recipes.size();++r)
        if(SolutionIntegerValue(response,x[r][m])) out.menus.push_back(recipes[r].name);
    for(int i=0;i<(int)ingredients.size();++i) {
        auto n=SolutionIntegerValue(response,packs[i]);
        if(n>0) out.packs_to_buy.push_back({ingredients[i],n});
        out.cost_satang+=n*pack_price[i];
    }
    for(int i=0;i<(int)ingredients.size();++i) if(expiry.contains(ingredients[i]) && expiry[ingredients[i]]>=request.start_date && expiry[ingredients[i]]<=end) {
        std::int64_t used=0; for(int m=0;m<request.meals;++m) used+=SolutionIntegerValue(response,from_stock[i][m]);
        out.waste_value_satang+=(stock_qty[ingredients[i]]-used)*unit_value[i];
    }
    out.waste_value_satang/=kValueScale;
    out.objective_scaled=objective_scaled(request,out.cost_satang,out.waste_value_satang,waste_pool/kValueScale);
    return out;
#endif
}
} // namespace pantry
