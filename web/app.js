const storage_key = "pantrypilot-web-v1";
const $ = (selector, root = document) => root.querySelector(selector);
const app_main = $("#app-main");
const tabs = [...document.querySelectorAll("[data-tab]")];
let active_tab = "kitchen";
let state = { inventory: [], prices: [], recipes: [], units: {}, sheetUrl: "" };
let last_plan = null;
let purchase_index = -1;
let toast_timer;

const escape_html = (value) => String(value ?? "").replace(/[&<>"']/g, (char) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[char]);
const lower = (value) => String(value).trim().toLocaleLowerCase();
const today_iso = () => {
  const date = new Date();
  return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, "0")}-${String(date.getDate()).padStart(2, "0")}`;
};
const plus_days = (day, count) => {
  const date = new Date(`${day}T12:00:00`);
  date.setDate(date.getDate() + count);
  return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, "0")}-${String(date.getDate()).padStart(2, "0")}`;
};
const format_date = (iso) => {
  if (!iso) return "No expiry date";
  return new Intl.DateTimeFormat(undefined, { month: "short", day: "numeric", year: "numeric" }).format(new Date(`${iso}T12:00:00`));
};
const format_money = (satang) => new Intl.NumberFormat(undefined, { style: "currency", currency: "THB", maximumFractionDigits: 2 }).format((Number(satang) || 0) / 100);
const quantity_text = (quantity, unit) => `${new Intl.NumberFormat().format(quantity)} ${unit || "unit"}`;
const all_ingredient_names = () => [...new Set([
  ...state.inventory.map((item) => item.name),
  ...state.prices.map((price) => price.name),
  ...state.recipes.flatMap((recipe) => recipe.ingredients.map((ingredient) => ingredient.name)),
])].sort((a, b) => a.localeCompare(b));
const set_storage = () => {
  try { localStorage.setItem(storage_key, JSON.stringify(state)); }
  catch { toast("This browser could not save the latest change.", true); }
};
const find_price = (name) => state.prices.find((price) => lower(price.name) === lower(name));

async function load_seed(filename) {
  for (const path of [`../data/${filename}`, `./data/${filename}`]) {
    const response = await fetch(path);
    if (response.ok) return response.json();
  }
  throw new Error(`Could not load ${filename}.`);
}

async function initialize() {
  const saved = localStorage.getItem(storage_key);
  if (saved) {
    try { state = { ...state, ...JSON.parse(saved) }; }
    catch { localStorage.removeItem(storage_key); }
  } else {
    try {
      const [recipe_seed, price_seed] = await Promise.all([load_seed("recipes.json"), load_seed("prices.json")]);
      state.recipes = recipe_seed.recipes || [];
      state.units = recipe_seed.units || {};
      state.prices = (price_seed.prices || []).map((price) => ({
        name: price.name,
        packSize: price.packSize ?? price.pack_size,
        satangPerPack: price.satangPerPack ?? price.satang_per_pack,
        updatedOn: price.updatedOn || price.updated_on || today_iso(),
        confirmed: false,
      }));
      set_storage();
    } catch {
      state.recipes = [];
      state.prices = [];
      state.units = {};
    }
  }
  if (!Array.isArray(state.inventory)) state.inventory = [];
  if (!Array.isArray(state.prices)) state.prices = [];
  if (!Array.isArray(state.recipes)) state.recipes = [];
  if (!state.units || typeof state.units !== "object") state.units = {};
  render();
}

function toast(message, error = false) {
  const region = $("#toast-region");
  const item = document.createElement("div");
  item.className = `toast${error ? " error" : ""}`;
  item.textContent = message;
  region.replaceChildren(item);
  clearTimeout(toast_timer);
  toast_timer = setTimeout(() => item.remove(), 3600);
}

function open_dialog(id) {
  const dialog = document.getElementById(id);
  if (!dialog.open) dialog.showModal();
}

function render() {
  tabs.forEach((tab) => {
    const selected = tab.dataset.tab === active_tab;
    tab.classList.toggle("is-active", selected);
    if (selected) tab.setAttribute("aria-current", "page");
    else tab.removeAttribute("aria-current");
  });
  if (active_tab === "kitchen") render_kitchen();
  if (active_tab === "prices") render_prices();
  if (active_tab === "recipes") render_recipes();
  if (active_tab === "planner") render_planner();
}

function page_heading(eyebrow, title, text, action = "") {
  return `<div class="page-heading"><div><p class="eyebrow">${eyebrow}</p><h1>${title}</h1><p>${text}</p></div>${action}</div>`;
}

function is_expired(date) { return date < today_iso(); }
function is_soon(date, days = 7) { return date >= today_iso() && date <= plus_days(today_iso(), days); }

function render_kitchen() {
  const sorted = [...state.inventory].sort((a, b) => a.expiresOn.localeCompare(b.expiresOn) || a.name.localeCompare(b.name));
  const expiring = sorted.filter((item) => is_soon(item.expiresOn, 7));
  const action = `<button class="button button-primary" type="button" data-action="add-item">Add ingredient</button>`;
  app_main.innerHTML = `${page_heading("YOUR KITCHEN", "Use what you have.", "Keep an eye on what is in the pantry and what should be used soon.", action)}
    <div class="kitchen-layout">
      <section class="panel pantry-panel" aria-labelledby="pantry-heading">
        <div class="panel-top"><div><p class="eyebrow">PANTRY LIST</p><h2 id="pantry-heading">Ingredients on hand</h2></div><span class="ingredient-qty">${sorted.length} ${sorted.length === 1 ? "lot" : "lots"}</span></div>
        ${sorted.length ? `<ul class="ingredient-list">${sorted.map((item) => `<li class="ingredient-row"><span class="ingredient-name">${escape_html(item.name)}</span><span class="ingredient-qty">${escape_html(quantity_text(item.quantity, item.unit))}</span><span class="ingredient-date ${is_expired(item.expiresOn) ? "expired" : is_soon(item.expiresOn) ? "expiry-soon" : ""}">${is_expired(item.expiresOn) ? "Past expiry · " : is_soon(item.expiresOn) ? "Use soon · " : "Expires · "}<strong>${escape_html(format_date(item.expiresOn))}</strong></span><button class="remove-action" type="button" data-remove-item="${escape_html(item.name)}" data-expiry="${escape_html(item.expiresOn)}" aria-label="Remove ${escape_html(item.name)} lot expiring ${escape_html(format_date(item.expiresOn))}">Remove</button></li>`).join("")}</ul>` : `<div class="empty-state"><h3>A fresh start.</h3><p>Add the ingredients you have, with their expiry dates. The meal planner will use them to build a practical plan.</p></div>`}
      </section>
      <aside class="side-stack">
        <section class="expiry-note"><p class="eyebrow">NEXT 7 DAYS</p><h2>${expiring.length ? `${expiring.length} ${expiring.length === 1 ? "lot" : "lots"} to use soon` : "Nothing close to expiry."}</h2><p>${expiring.length ? expiring.map((item) => `${escape_html(item.name)} · ${escape_html(format_date(item.expiresOn))}`).join("<br>") : "Add expiry dates as you stock the pantry. We’ll keep the soonest dates in view."}</p><button class="text-button" type="button" data-tab-link="recipes">Find something to cook</button></section>
        <section class="quick-note"><h3>How it works</h3><p>The planner uses earlier-expiring stock first. Your pantry is saved in this browser, so it stays with this device.</p></section>
      </aside>
    </div>`;
}

function render_prices() {
  const names = all_ingredient_names();
  const rows = names.map((name) => {
    const price = find_price(name);
    const unit = state.units[name] || state.inventory.find((item) => lower(item.name) === lower(name))?.unit || "unit";
    return `<tr><td>${escape_html(name)}${price ? `<span class="price-status ${price.confirmed ? "confirmed" : ""}">${price.confirmed ? "Confirmed" : "Estimate"}</span>` : `<span class="price-status">Price needed</span>`}</td><td>${price ? `${escape_html(quantity_text(price.packSize, unit))}` : "Not entered"}</td><td>${price ? format_money(price.satangPerPack) : "Not entered"}</td><td>${price?.updatedOn ? escape_html(format_date(price.updatedOn)) : "Not entered"}</td><td><div class="actions-inline"><button class="small-action" type="button" data-edit-price="${escape_html(name)}">${price ? "Edit" : "Add price"}</button></div></td></tr>`;
  });
  app_main.innerHTML = `${page_heading("PRICE BOOK", "Know the pack price.", "Keep pack sizes and prices current. Example prices are estimates until you confirm them.", `<button class="button button-primary" type="button" data-action="add-price">Add price</button>`)}
    <section class="panel"><div class="panel-top"><div><p class="eyebrow">INGREDIENTS</p><h2>Price per pack</h2></div></div>
      ${rows.length ? `<div class="table-wrap"><table class="data-table"><thead><tr><th>Ingredient</th><th>Pack size</th><th>Pack price</th><th>Updated</th><th></th></tr></thead><tbody>${rows.join("")}</tbody></table></div>` : `<div class="empty-state"><h3>No ingredients to price yet.</h3><p>Add pantry items or recipes first, then enter a pack price to let the planner estimate purchases.</p></div>`}
    </section>`;
  $("#ingredient-options").innerHTML = names.map((name) => `<option value="${escape_html(name)}"></option>`).join("");
}

function amount_in_stock(name) {
  return state.inventory.filter((item) => lower(item.name) === lower(name) && item.expiresOn >= today_iso()).reduce((total, item) => total + Number(item.quantity), 0);
}

function recipe_needs(recipe) {
  const totals = new Map();
  recipe.ingredients.forEach((ingredient) => totals.set(lower(ingredient.name), (totals.get(lower(ingredient.name)) || 0) + Number(ingredient.quantity)));
  return [...totals.entries()].map(([key, quantity]) => ({ name: recipe.ingredients.find((item) => lower(item.name) === key).name, quantity }));
}

function missing_for_recipe(recipe) {
  return recipe_needs(recipe).flatMap((need) => {
    const missing = Math.max(0, need.quantity - amount_in_stock(need.name));
    return missing ? [`${need.name} · ${quantity_text(missing, state.units[need.name] || "unit")}`] : [];
  });
}

function render_recipes() {
  app_main.innerHTML = `${page_heading("RECIPE BOOK", "Cook from your pantry.", "See what you can make now, or check what an ingredient shortfall looks like.", `<button class="button button-primary" type="button" data-action="add-recipe">Add recipe</button>`)}
    ${state.recipes.length ? `<div class="recipe-grid">${state.recipes.map((recipe, index) => {
      const missing = missing_for_recipe(recipe);
      const needs = recipe.ingredients.map((ingredient) => `${escape_html(ingredient.name)} ${escape_html(ingredient.quantity)} ${escape_html(state.units[ingredient.name] || "")}`).join(" · ");
      return `<article class="recipe-card"><p class="eyebrow">${missing.length ? "PANTRY CHECK" : "READY TODAY"}</p><h2>${escape_html(recipe.name)}</h2><p class="recipe-ingredients">${needs}</p><div class="recipe-footer"><span class="availability ${missing.length ? "missing" : ""}">${missing.length ? `Needs ${escape_html(missing.join(", "))}` : "Everything is on hand"}</span><div class="actions-inline"><button class="small-action" type="button" data-remove-recipe="${index}">Remove</button><button class="small-action" type="button" data-cook-recipe="${index}" ${missing.length ? "disabled" : ""}>Cook today</button></div></div></article>`;
    }).join("")}</div>` : `<section class="panel empty-state"><h3>The recipe book is empty.</h3><p>Seed recipes could not be loaded. Serve the project folder over HTTP, then refresh this page.</p><button class="button button-quiet" type="button" data-action="add-recipe">Add a recipe</button></section>`}`;
}

function render_planner() {
  app_main.innerHTML = `${page_heading("MEAL PLANNER", "Make a plan that fits.", "Choose a few days and a budget. The Greedy planner favors available stock and earlier expiry dates.")}
    <div class="planner-layout">
      <form class="panel planner-form" id="planner-form"><p class="eyebrow">PLAN SETTINGS</p><h2>What are we planning?</h2>
        <label>Number of meals<select name="days"><option value="3">3 meals</option><option value="4">4 meals</option><option value="5">5 meals</option><option value="6">6 meals</option><option value="7">7 meals</option></select></label>
        <label>Budget (baht)<input name="budget" type="number" min="0" step="1" value="300" required></label>
        <label>Start date<input name="startDate" type="date" value="${today_iso()}" required></label>
        <button class="button button-primary" type="submit">Build my meal plan</button>
        <p class="solver-note">This website runs the Greedy planner in your browser. CP-SAT is available in project builds configured with OR-Tools.</p>
      </form>
      <section class="plan-result" id="plan-result" aria-live="polite">${plan_markup()}</section>
    </div>`;
  $("#planner-form").addEventListener("submit", (event) => {
    event.preventDefault();
    const data = new FormData(event.currentTarget);
    last_plan = build_plan(Number(data.get("days")), Math.round(Number(data.get("budget")) * 100), String(data.get("startDate")));
    $("#plan-result").innerHTML = plan_markup(last_plan);
  });
}

function plan_markup(plan = last_plan) {
  if (!plan) return `<div class="plan-placeholder"><p class="eyebrow">YOUR NEXT FEW MEALS</p><h2>Start with what is already here.</h2><p>Choose a meal count, a budget, and a start date. Your plan and shopping list will appear here.</p></div>`;
  if (!plan.feasible) return `<div class="plan-placeholder"><p class="eyebrow">PLAN NEEDS A TWEAK</p><h2>No complete plan yet.</h2><p>${escape_html(plan.message)}</p></div>`;
  const menu_rows = plan.menus.map((name, index) => `<li class="meal-row"><span>MEAL ${index + 1}</span><strong>${escape_html(name)}</strong></li>`).join("");
  const buy_rows = plan.buy.length ? plan.buy.map((buy, index) => `<li class="shopping-row"><div><strong>${escape_html(buy.name)} · ${buy.packs} ${buy.packs === 1 ? "pack" : "packs"}</strong><small>${escape_html(quantity_text(buy.packSize, state.units[buy.name] || "unit"))} each · ${format_money(buy.packBaht * 100)} per pack</small></div><button class="small-action" type="button" data-buy-index="${index}" ${buy.purchased ? "disabled" : ""}>${buy.purchased ? "Added" : "Bought"}</button></li>`).join("") : `<li class="shopping-row"><span>Your pantry covers this plan.</span></li>`;
  return `<p class="eyebrow">${escape_html(plan.method)} PLAN · STARTS ${escape_html(format_date(plan.startDate))}</p>
    <div class="plan-summary"><div class="summary-cell"><span>Meals</span><strong>${plan.menus.length}</strong></div><div class="summary-cell"><span>Estimated spend</span><strong>${format_money(plan.totalSatang)}</strong></div><div class="summary-cell"><span>Budget left</span><strong>${format_money(Math.max(0, plan.budgetSatang - plan.totalSatang))}</strong></div><div class="summary-cell"><span>Expiring stock left</span><strong>${format_money(plan.wasteSatang)}</strong></div></div>
    <h2>Your menu</h2><ol class="meal-list">${menu_rows}</ol>
    <div class="shopping-head"><h3>Shopping list</h3><span class="ingredient-qty">${plan.buy.reduce((sum, item) => sum + item.packs, 0)} packs to buy</span></div>
    <ul class="shopping-list">${buy_rows}</ul>
    <div class="plan-actions"><button class="button button-quiet button-small" type="button" data-plan-action="copy">Copy table</button>${state.sheetUrl ? `<button class="button button-quiet button-small" type="button" data-plan-action="sync">Send to Google Sheets</button>` : `<button class="button button-quiet button-small" type="button" data-plan-action="settings">Connect Google Sheets</button>`}</div>`;
}

function unit_value(name) {
  const price = find_price(name);
  return price && price.packSize > 0 ? Number(price.satangPerPack) / Number(price.packSize) : 0;
}

function draw_stock(lots, name, date, need, plan_end) {
  let remaining = need;
  let score = 0;
  const unit_price = unit_value(name);
  const sorted = lots.filter((lot) => lower(lot.name) === lower(name) && lot.expiresOn >= date && lot.quantity > 0).sort((a, b) => a.expiresOn.localeCompare(b.expiresOn));
  for (const lot of sorted) {
    if (remaining <= 0) break;
    const used = Math.min(remaining, Number(lot.quantity));
    if (lot.expiresOn <= plan_end) {
      const days_until_expiry = Math.max(0, Math.floor((new Date(`${lot.expiresOn}T12:00:00`) - new Date(`${date}T12:00:00`)) / 86400000));
      score += used * unit_price * Math.max(1, 7 - days_until_expiry);
    }
    lot.quantity -= used;
    remaining -= used;
  }
  return { remaining, score };
}

function build_plan(days, budget_satang, start_date) {
  if (!state.recipes.length) return { feasible: false, message: "Add or load recipes before making a meal plan." };
  const plan_end = plus_days(start_date, days - 1);
  let lots = state.inventory.map((item) => ({ ...item }));
  let bought_left = {};
  let pack_counts = {};
  let total_satang = 0;
  const uses = {};
  const menus = [];
  const missing_prices = new Set();
  for (let day = 0; day < days; day += 1) {
    const date = plus_days(start_date, day);
    let best = null;
    for (const recipe of state.recipes) {
      if ((uses[recipe.name] || 0) >= 2) continue;
      const candidate_lots = lots.map((lot) => ({ ...lot }));
      const candidate_bought = { ...bought_left };
      const candidate_packs = { ...pack_counts };
      let extra_cost = 0;
      let score = 0;
      let feasible = true;
      for (const need of recipe_needs(recipe)) {
        const draw = draw_stock(candidate_lots, need.name, date, need.quantity, plan_end);
        score += draw.score;
        const key = lower(need.name);
        const from_bought = Math.min(candidate_bought[key] || 0, draw.remaining);
        candidate_bought[key] = Math.max(0, (candidate_bought[key] || 0) - from_bought);
        const still_needed = draw.remaining - from_bought;
        if (still_needed <= 0) continue;
        const price = find_price(need.name);
        if (!price || Number(price.packSize) <= 0) {
          feasible = false;
          missing_prices.add(need.name);
          continue;
        }
        const packs = Math.ceil(still_needed / Number(price.packSize));
        extra_cost += packs * Number(price.satangPerPack);
        candidate_packs[key] = (candidate_packs[key] || 0) + packs;
        candidate_bought[key] = (candidate_bought[key] || 0) + packs * Number(price.packSize) - still_needed;
      }
      if (!feasible || total_satang + extra_cost > budget_satang) continue;
      if (!best || score > best.score || (score === best.score && extra_cost < best.extra_cost) || (score === best.score && extra_cost === best.extra_cost && recipe.name.localeCompare(best.recipe.name) < 0)) {
        best = { recipe, lots: candidate_lots, bought: candidate_bought, packs: candidate_packs, extra_cost, score };
      }
    }
    if (!best) {
      const hint = missing_prices.size ? ` Add a confirmed pack price for ${[...missing_prices].join(", ")}, or adjust your pantry or budget.` : " Add pantry items, increase your budget, or adjust the recipe book.";
      return { feasible: false, message: `The planner could not fill meal ${day + 1}.${hint}` };
    }
    lots = best.lots;
    bought_left = best.bought;
    pack_counts = best.packs;
    total_satang += best.extra_cost;
    uses[best.recipe.name] = (uses[best.recipe.name] || 0) + 1;
    menus.push(best.recipe.name);
  }
  const buy = Object.entries(pack_counts).map(([key, packs]) => {
    const name = all_ingredient_names().find((ingredient) => lower(ingredient) === key) || key;
    const price = find_price(name);
    return { name, packs, packSize: Number(price.packSize), packBaht: Number(price.satangPerPack) / 100, purchased: false };
  }).sort((a, b) => a.name.localeCompare(b.name));
  const waste_satang = lots.reduce((sum, lot) => lot.expiresOn >= start_date && lot.expiresOn <= plan_end ? sum + lot.quantity * unit_value(lot.name) : sum, 0);
  return { feasible: true, method: "Greedy", days, startDate: start_date, budgetSatang: budget_satang, totalSatang: total_satang, wasteSatang: Math.round(waste_satang), menus, buy };
}

function consume_recipe(recipe) {
  const missing = missing_for_recipe(recipe);
  if (missing.length) return toast(`Not enough stock: ${missing.join(", ")}.`, true);
  const lots = state.inventory.map((item) => ({ ...item }));
  recipe_needs(recipe).forEach((need) => {
    let remaining = need.quantity;
    lots.filter((lot) => lower(lot.name) === lower(need.name) && lot.expiresOn >= today_iso()).sort((a, b) => a.expiresOn.localeCompare(b.expiresOn)).forEach((lot) => {
      const used = Math.min(remaining, lot.quantity);
      lot.quantity -= used;
      remaining -= used;
    });
  });
  state.inventory = lots.filter((lot) => lot.quantity > 0);
  set_storage(); render_recipes(); toast(`${recipe.name} cooked. Pantry stock updated.`);
}

function build_tsv(plan) {
  const rows = [["Meal", "Recipe"], ...plan.menus.map((menu, index) => [index + 1, menu]), ["Ingredient", "Packs", "Pack size", "Unit", "Price per pack (baht)", "Total (baht)"], ...plan.buy.map((item) => [item.name, item.packs, item.packSize, state.units[item.name] || "", item.packBaht, item.packBaht * item.packs]), ["Total", "", "", "", "", plan.totalSatang / 100], ["Budget", "", "", "", "", plan.budgetSatang / 100]];
  return rows.map((row) => row.map((cell) => String(cell ?? "").replace(/[\t\n\r]/g, " ")).join("\t")).join("\n");
}

async function copy_plan() {
  if (!last_plan?.feasible) return;
  try { await navigator.clipboard.writeText(build_tsv(last_plan)); toast("Meal plan copied as a table."); }
  catch { toast("Clipboard access is unavailable. Open this website on localhost or HTTPS.", true); }
}

async function sync_plan() {
  if (!state.sheetUrl || !last_plan?.feasible) return;
  const payload = { startDate: last_plan.startDate, method: "greedy", menus: last_plan.menus, buy: last_plan.buy.map((item) => ({ name: item.name, packs: item.packs, packSize: item.packSize, unit: state.units[item.name] || "", packBaht: item.packBaht })), total: last_plan.totalSatang / 100, budgetBaht: last_plan.budgetSatang / 100 };
  try {
    await fetch(state.sheetUrl, { method: "POST", mode: "no-cors", headers: { "Content-Type": "text/plain;charset=utf-8" }, body: JSON.stringify(payload) });
    toast("Plan sent. Check your Google Sheet for the new rows.");
  } catch { toast("Could not reach the Apps Script URL. Check the deployment and try again.", true); }
}

function show_price_dialog(name = "") {
  const price = find_price(name);
  const form = $("#price-form");
  form.reset();
  form.elements.name.value = price?.name || name;
  form.elements.packSize.value = price?.packSize || "";
  form.elements.baht.value = price ? (Number(price.satangPerPack) / 100).toFixed(2) : "";
  open_dialog("price-dialog");
}

function on_main_click(event) {
  const tab_link = event.target.closest("[data-tab-link]");
  if (tab_link) { active_tab = tab_link.dataset.tabLink; render(); return; }
  const action = event.target.closest("[data-action]");
  if (action) {
    if (action.dataset.action === "add-item") { $("#item-form").reset(); $("#item-form [name=expiresOn]").value = plus_days(today_iso(), 7); open_dialog("item-dialog"); }
    if (action.dataset.action === "add-price") show_price_dialog();
    if (action.dataset.action === "add-recipe") { $("#recipe-form").reset(); open_dialog("recipe-dialog"); }
    return;
  }
  const remove_item = event.target.closest("[data-remove-item]");
  if (remove_item) {
    state.inventory = state.inventory.filter((item) => !(lower(item.name) === lower(remove_item.dataset.removeItem) && item.expiresOn === remove_item.dataset.expiry));
    set_storage(); render_kitchen(); toast("Pantry lot removed."); return;
  }
  const edit_price = event.target.closest("[data-edit-price]");
  if (edit_price) { show_price_dialog(edit_price.dataset.editPrice); return; }
  const cook_button = event.target.closest("[data-cook-recipe]");
  if (cook_button) { consume_recipe(state.recipes[Number(cook_button.dataset.cookRecipe)]); return; }
  const remove_recipe = event.target.closest("[data-remove-recipe]");
  if (remove_recipe) {
    const recipe = state.recipes.splice(Number(remove_recipe.dataset.removeRecipe), 1)[0];
    set_storage(); render_recipes(); toast(`${recipe.name} removed.`); return;
  }
  const plan_action = event.target.closest("[data-plan-action]");
  if (plan_action) {
    if (plan_action.dataset.planAction === "copy") copy_plan();
    if (plan_action.dataset.planAction === "sync") sync_plan();
    if (plan_action.dataset.planAction === "settings") {
      $("#settings-form [name=sheetUrl]").value = state.sheetUrl || "";
      open_dialog("settings-dialog");
    }
    return;
  }
  const buy = event.target.closest("[data-buy-index]");
  if (buy && last_plan?.buy[Number(buy.dataset.buyIndex)]) {
    purchase_index = Number(buy.dataset.buyIndex);
    const item = last_plan.buy[purchase_index];
    $("#purchase-title").textContent = `Add ${item.name} to pantry`;
    $("#purchase-copy").textContent = `${item.packs} pack${item.packs === 1 ? "" : "s"} · ${quantity_text(item.packs * item.packSize, state.units[item.name] || "unit")}`;
    $("#purchase-form [name=expiresOn]").value = plus_days(today_iso(), 30);
    open_dialog("purchase-dialog");
  }
}

tabs.forEach((tab) => tab.addEventListener("click", () => { active_tab = tab.dataset.tab; render(); }));
app_main.addEventListener("click", on_main_click);
$("#settings-open").addEventListener("click", () => {
  $("#settings-form [name=sheetUrl]").value = state.sheetUrl || "";
  open_dialog("settings-dialog");
});
document.querySelectorAll("[data-close]").forEach((button) => button.addEventListener("click", () => document.getElementById(button.dataset.close).close()));

$("#item-form").addEventListener("submit", (event) => {
  event.preventDefault();
  const data = new FormData(event.currentTarget);
  const name = String(data.get("name")).trim();
  const quantity = Number(data.get("quantity"));
  const unit = String(data.get("unit")).trim();
  const expires_on = String(data.get("expiresOn"));
  const known_unit = Object.entries(state.units).find(([ingredient]) => lower(ingredient) === lower(name))?.[1];
  if (!name || !Number.isSafeInteger(quantity) || quantity <= 0 || quantity > 1_000_000_000_000 || !unit || !expires_on) return toast("Enter a name, positive whole quantity, unit, and expiry date.", true);
  if (known_unit && lower(known_unit) !== lower(unit)) return toast(`${name} uses ${known_unit} as its base unit.`, true);
  const existing = state.inventory.find((lot) => lower(lot.name) === lower(name) && lot.expiresOn === expires_on);
  if (existing) existing.quantity = Number(existing.quantity) + quantity;
  else state.inventory.push({ name, quantity, expiresOn: expires_on, unit });
  state.units[name] ||= unit;
  set_storage(); event.currentTarget.closest("dialog").close(); render(); toast("Ingredient saved.");
});

$("#price-form").addEventListener("submit", (event) => {
  event.preventDefault();
  const data = new FormData(event.currentTarget);
  const name = String(data.get("name")).trim();
  const pack_size = Number(data.get("packSize"));
  const baht = Number(data.get("baht"));
  if (!name || !Number.isInteger(pack_size) || pack_size <= 0 || !Number.isFinite(baht) || baht < 0) return toast("Enter an ingredient, positive pack size, and valid price.", true);
  const price = { name, packSize: pack_size, satangPerPack: Math.round(baht * 100), updatedOn: today_iso(), confirmed: true };
  const index = state.prices.findIndex((item) => lower(item.name) === lower(name));
  if (index >= 0) state.prices[index] = price; else state.prices.push(price);
  set_storage(); event.currentTarget.closest("dialog").close(); render(); toast("Confirmed price saved.");
});

$("#recipe-form").addEventListener("submit", (event) => {
  event.preventDefault();
  try {
    const data = new FormData(event.currentTarget);
    const name = String(data.get("name")).trim();
    if (!name) throw new Error("Enter a recipe name.");
    const entries = String(data.get("ingredients")).split(",").map((part) => part.trim()).filter(Boolean);
    if (!entries.length) throw new Error("Add at least one ingredient.");
    const ingredients = entries.map((entry) => {
      const match = entry.match(/^(.+?)\s*=\s*(\d+)(?::\s*([\p{L}]+))?$/u);
      if (!match || !Number.isSafeInteger(Number(match[2])) || Number(match[2]) <= 0 || Number(match[2]) > 1_000_000_000_000) throw new Error(`Check “${entry}”. Use ingredient=quantity[:unit].`);
      const ingredient_name = match[1].trim();
      const unit = match[3]?.trim();
      const known_unit = Object.entries(state.units).find(([ingredient]) => lower(ingredient) === lower(ingredient_name))?.[1];
      if (known_unit && unit && lower(known_unit) !== lower(unit)) throw new Error(`${ingredient_name} uses ${known_unit} as its base unit.`);
      if (!known_unit && !unit) throw new Error(`Add a base unit for ${ingredient_name}, for example ${ingredient_name}=2:piece.`);
      if (unit && !known_unit) state.units[ingredient_name] = unit;
      return { name: ingredient_name, quantity: Number(match[2]) };
    });
    const recipe = { name, ingredients };
    const index = state.recipes.findIndex((item) => lower(item.name) === lower(name));
    if (index >= 0) state.recipes[index] = recipe; else state.recipes.push(recipe);
    set_storage(); event.currentTarget.closest("dialog").close(); render(); toast("Recipe saved.");
  } catch (error) { toast(error.message, true); }
});

$("#settings-form").addEventListener("submit", (event) => {
  event.preventDefault();
  state.sheetUrl = String(new FormData(event.currentTarget).get("sheetUrl")).trim();
  set_storage(); event.currentTarget.closest("dialog").close(); render(); toast("Google Sheets setting saved.");
});

$("#purchase-form").addEventListener("submit", (event) => {
  event.preventDefault();
  const item = last_plan?.buy[purchase_index];
  const expires_on = String(new FormData(event.currentTarget).get("expiresOn"));
  if (!item || !expires_on) return toast("Enter an expiry date for the purchase.", true);
  const quantity = item.packs * item.packSize;
  const existing = state.inventory.find((lot) => lower(lot.name) === lower(item.name) && lot.expiresOn === expires_on);
  if (existing) existing.quantity = Number(existing.quantity) + quantity;
  else state.inventory.push({ name: item.name, quantity, expiresOn: expires_on, unit: state.units[item.name] || "unit" });
  item.purchased = true;
  set_storage(); event.currentTarget.closest("dialog").close();
  $("#plan-result").innerHTML = plan_markup(last_plan);
  toast(`${item.name} added to the pantry.`);
});

initialize();
