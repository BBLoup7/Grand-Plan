# Grand Plan

A solo, UI-only business empire simulation built in Unreal Engine. One game day is one real day; the whole economy resolves at midnight.

Design documents live outside the repository. Code arrives through pull requests.

## Layout

| Path | What it is |
| --- | --- |
| `Source/GrandPlanSim` | The simulation in plain C++17 with no Unreal dependencies: data tables, city generation, customers, businesses, ledger, banks, staff, AI companies and the midnight run. Unreal builds it as a module; CMake builds it headless for tests. |
| `Source/GrandPlan` | The Unreal game module: a game instance subsystem that owns the world and runs midnight on the real clock, and the Slate UI. |
| `Content/Data` | The economy tables as CSV (prices, wages, rents, districts, segments, suppliers, banks, permits, action time costs). Edit these to rebalance without touching code. |
| `Tests` | Headless tests for the simulation. |
| `Tools/gp_cli.cpp` | A command-line runner that simulates days, optionally with a scripted owner, and prints daily results. |

## Play it (Windows, Unreal Engine 5.8)

1. Right-click `GrandPlan.uproject` and pick **Generate Visual Studio project files**. If your engine version differs, pick it under **Switch Unreal Engine version** first.
2. Open `GrandPlan.sln`, choose **Development Editor / Win64**, and build the `GrandPlan` project.
3. Open `GrandPlan.uproject` and press **Play**. The game runs on the engine's empty Entry map and draws its own UI.

The world is saved to `Saved/GrandPlan/World.sav`. Delete that file (or use Dev controls, "Start a new world") to start over. In development builds the **Dev controls** screen can run midnight on demand; shipping builds only follow the real clock.

## Run the simulation without Unreal

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/gp_tests                       # headless tests
./build/gp_cli --days 365              # a year of the AI economy
./build/gp_cli --days 120 --play salon # a scripted owner opens a salon
```
