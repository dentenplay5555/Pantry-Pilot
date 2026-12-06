# PantryPilot

PantryPilot helps plan meals from pantry stock, prices, and recipes. It includes a C++20 command-line app, a Qt 6 / QML app, a responsive browser app, and GitHub Actions workflows for Android APK, iOS IPA, and GitHub Pages builds.

## Features

- Track ingredient quantities, units, and expiry dates as pantry lots.
- Maintain pack sizes and prices; seed prices are estimates until confirmed.
- Browse recipes, check which ones can be cooked from current stock, and deduct ingredients when cooking.
- Plan 3–7 meals within a budget with the Greedy planner or optional OR-Tools CP-SAT planner.
- Copy shopping lists to a spreadsheet or append plans to Google Sheets.

## Build the desktop apps

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The CLI executable is `build/pantry`. When Qt 6 is available, CMake also builds `build/apps/gui/pantry_gui`. Set `-DPANTRY_BUILD_GUI=OFF` to skip the GUI.

Dependencies: CMake 3.25+, a C++20 compiler, SQLite, nlohmann/json, and Catch2 v3. To enable CP-SAT, install the official OR-Tools C++ binary and configure with `-DORTOOLS_ROOT=/path/to/or-tools`. Without OR-Tools, inventory, recipe matching, Greedy planning, and benchmarks still work; `plan cpsat` reports that the solver is unavailable. See the [OR-Tools C++ installation guide](https://developers.google.com/optimization/install/cpp/binary_linux) for Linux setup.

### Seed data

The CLI looks for `data/recipes.json` and `data/prices.json` in `$PANTRY_DATA_DIR`, next to the executable, then in `../share/pantry`. CMake copies the seed files beside the executable and installs them under `share/pantry`. Imports are insert-only per recipe and unit so user edits survive upgrades. A malformed seed file is rejected as a whole.

## Use the CLI

```sh
./build/pantry item add egg 6 2026-12-01
./build/pantry item add saffron 5 2026-12-01 g
./build/pantry item list
./build/pantry item rm egg 2026-12-01   # remove one lot; omit date to remove all lots

./build/pantry price list
./build/pantry price set egg 10 7200

./build/pantry recipe list
./build/pantry recipe available
./build/pantry recipe add "toast" bread=2 butter=10:g
./build/pantry recipe rm "toast"

./build/pantry plan greedy 3 30000 2026-12-01
./build/pantry plan cpsat 3 30000 2026-12-01
./build/pantry benchmark
```

Stock is stored as lots: adding the same ingredient with the same expiry date adds to that lot; a different date creates another lot. Planners use the earliest-expiring usable lot first. Quantities use integer base units: pieces for eggs and bread, grams for solids, and milliliters for liquids. A custom ingredient needs a unit the first time it is added; its base unit cannot later be changed. Prices are integer satang per pack. `price set` marks a price as user-confirmed. Seed prices remain estimates until confirmed. The default database is `pantry.db` in the working directory; set `PANTRY_DB=/path/to/pantry.db` to use another file.

The planner handles 3–7 consecutive meals and uses each recipe no more than twice. Greedy prioritizes using valuable stock that expires during the requested window, then lower purchase cost. CP-SAT minimizes purchase cost and the value of expiring stock left unused, with minimum pack count as a tie-breaker. The benchmark runs five fixed scenarios and reports feasibility, cost, unused expiring-stock value, scaled objective, and runtime.

## Build the Qt GUI

Install Qt 6 Quick/QML development packages, then build:

```sh
cmake -S . -B build -DPANTRY_BUILD_GUI=ON
cmake --build build -j
./build/apps/gui/pantry_gui
```

On Ubuntu, the Qt packages include `qt6-base-dev`, `qt6-declarative-dev`, and `qt6-tools-dev`. The GUI includes inventory, prices, recipes, planning, cooking, purchase entry, clipboard export, and Google Sheets sync. Cooking consumes earliest-expiring lots first and changes nothing if ingredients are insufficient. Android uses Greedy; CP-SAT is available in builds that include OR-Tools.

## Run the website

The responsive browser app is in [`web/`](web/). It includes pantry and expiry tracking, editable pack prices, recipe availability and cooking, meal planning, shopping-list purchase entry, clipboard export, and optional Google Sheets sync.

Run a local server from the project root so the website can load its seed files:

```sh
python3 -m http.server 8000
```

Open [http://localhost:8000/web/](http://localhost:8000/web/). On the first visit, the app imports seed recipes and estimated prices. Add pantry stock to start planning. Browser data is saved in local storage on the current device and is separate from the desktop/CLI SQLite database. The browser planner uses Greedy; CP-SAT remains available in desktop builds configured with OR-Tools.

## Sync plans to Google Sheets

Both the Qt and browser apps can append meal plans to a `PantryPilot` sheet through the Apps Script endpoint in [`apps/sheets/Code.gs`](apps/sheets/Code.gs).

1. Create a Google spreadsheet and open **Extensions → Apps Script**.
2. Replace the editor contents with `apps/sheets/Code.gs` and save.
3. Choose **Deploy → New deployment**, select **Web app**, set **Execute as** to your account, and set access to **Anyone** so the app can send a plan without an OAuth sign-in flow.
4. Deploy, authorize the script, then copy the web app URL ending in `/exec`.
5. Paste the URL into **Sheet settings** in the browser app or the sheet URL setting in the Qt app. Generate a plan and choose **Send to Google Sheets**.

Anyone who has the deployment URL can submit rows to the spreadsheet, so keep the URL private. For setup details, see [`apps/sheets/README.md`](apps/sheets/README.md).

## Build and publish Android APK and iOS IPA

The [Android workflow](.github/workflows/android.yml) and [iOS workflow](.github/workflows/ios.yml) build and upload these Actions artifacts:

| Platform | Artifact | File | Signing |
| --- | --- | --- | --- |
| Android | `pantrypilot-debug-apk` | `PantryPilot-debug.apk` | Signed with a temporary debug key generated by that run |
| iOS | `pantrypilot-unsigned-ipa` | `PantryPilot-unsigned.ipa` | Unsigned |

Authenticate with GitHub CLI and create a release tag on the current `master` commit:

```sh
gh auth status
git fetch origin master --tags
git tag -a v1.0.0 origin/master -m "Release v1.0.0"
git push origin v1.0.0
```

Run both builds against the tag:

```sh
gh workflow run android.yml --ref v1.0.0
gh workflow run ios.yml --ref v1.0.0
gh run list --workflow android.yml --limit 5
gh run list --workflow ios.yml --limit 5
```

Copy each run ID from the list, then watch the runs and download their artifacts:

```sh
gh run watch ANDROID_RUN_ID --exit-status
gh run watch IOS_RUN_ID --exit-status
mkdir -p dist/android dist/ios
gh run download ANDROID_RUN_ID --name pantrypilot-debug-apk --dir dist/android
gh run download IOS_RUN_ID --name pantrypilot-unsigned-ipa --dir dist/ios
```

Create a GitHub Release and attach both files:

```sh
gh release create v1.0.0 \
  dist/android/PantryPilot-debug.apk \
  dist/ios/PantryPilot-unsigned.ipa \
  --title "PantryPilot v1.0.0" \
  --generate-notes \
  --verify-tag
```

The APK's debug key is regenerated each run, so a later APK cannot update-install over an earlier one; uninstall the old build first. Configure a persistent release keystore in GitHub Actions secrets for update installs and public distribution. The unsigned IPA must be signed and provisioned before App Store Connect, TestFlight, or device distribution.

## Deploy the website to GitHub Pages

The [`pages.yml` workflow](.github/workflows/pages.yml) publishes the website and seed files on pushes to `master`. It can also be run manually:

```sh
gh workflow run pages.yml --ref master
```

For the first deployment, set **Settings → Pages → Build and deployment → Source** to **GitHub Actions**. The published URL appears in the workflow run summary and the `github-pages` environment.
