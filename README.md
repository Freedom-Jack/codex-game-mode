![Codex Game Mode for Windows x64. Give the game priority. Keep the build running.](docs/cover.svg)

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a>
  &nbsp;&nbsp;|&nbsp;&nbsp;
  <a href="https://github.com/Freedom-Jack/codex-game-mode/releases/latest"><strong>Download for Windows x64 ↓</strong></a>
  &nbsp; · &nbsp; <a href="docs/guide.en.md">User guide</a>
  &nbsp; · &nbsp; <a href="LICENSE">MIT</a>
</p>

# Codex Game Mode

**Play while OpenAI Codex builds and tests your code.** This Windows tray app limits CPU use by eligible local tools when a game starts and restores normal scheduling when you quit. Your model and reasoning settings stay the same.

| <img src="docs/tray-standby.svg" width="22" height="22" alt="Blue"> Standby | <img src="docs/tray-active.svg" width="22" height="22" alt="Green"> Active | <img src="docs/tray-paused.svg" width="22" height="22" alt="Amber"> Paused or limited |
| :---: | :---: | :---: |
| Waiting for a game | Codex tools yield CPU time | Double-click for details |

## 77.9% lower average CPU usage across three Python jobs

| Same work, same PC | App fully closed | Game Mode on |
| :--- | :---: | :---: |
| Average share of system CPU | **23.53%**<br><img src="docs/cpu-off.svg" width="120" height="10" alt=""> | **5.20%**<br><img src="docs/cpu-on.svg" width="120" height="10" alt=""> |
| Mean time to finish | 2.45 s | 11.30 s |
| Checks passed per run | 230,400 (100%) | **230,400 (100%)** |

Codex launched three jobs to compile and test generated Python functions in parallel. Over **6 runs per mode**, the full batch took **4.62× as long** with Game Mode on. We measured only these jobs, with no game running. These results cannot predict FPS.

**App overhead** · **0.069%** average CPU · **2.67 MiB** private working set

We measured the tray app and recovery helper together during 23 seconds of gameplay. Memory is the final reading.

<details>
<summary><strong>All 12 runs · How to repeat the CPU test</strong></summary>

We repeated **closed → on → on → closed** three times. For the closed runs we verified both app processes had exited. For the active runs we used **Always prioritize games** with the default CPU limits. All three workers detected a Windows CPU cap in every active run and none detected one with the app closed.

| Run in each mode | App fully closed · CPU / time | Game Mode on · CPU / time |
| :--- | ---: | ---: |
| 1 | 23.71% · 2.05 s | 6.29% · 7.12 s |
| 2 | 24.21% · 2.12 s | 5.49% · 8.45 s |
| 3 | 23.02% · 2.99 s | 4.46% · 15.93 s |
| 4 | 23.35% · 2.86 s | 3.75% · 19.92 s |
| 5 | 23.65% · 2.30 s | 5.90% · 7.42 s |
| 6 | 23.21% · 2.35 s | 5.31% · 8.99 s |

The three jobs used **6.89 CPU seconds** per run on average with the app closed and **6.57 CPU seconds** with Game Mode on. The cap spreads the work over a longer period.

The headline uses the arithmetic mean of each run’s CPU share, calculated from total worker CPU time divided by elapsed time and logical processor count. The bars use the closed result as the baseline. All runs count, including the slowest. We did not control other background activity.

**Repeat the comparison**

Choose **Exit and restore**. Have Codex run `python -B -S tests/cpu_bench.py` in a Windows shell from this repository. Restart the app, select **Always prioritize games** and repeat. Check that `workers_observed_capped` in the [benchmark output](tests/cpu_bench.py) changes from 0 to 3. Return to **Detect games automatically** afterwards.

- **App overhead.** The two processes averaged 23.60 MiB of combined working set including shared pages, which can be counted twice. A separate 69-second sample put average CPU usage at 0.068%. Run `.\tests\measure.ps1 -Duration 30` with the local build running to [measure app overhead](tests/measure.ps1).

- **CPU cap, separate earlier test.** A Python task averaged 7.86% of system CPU with scheduling paused and 4.55% with it active (two runs each). Elapsed time rose from 1.48 s to 3.43 s and total CPU time from 1.39 s to 1.86 s. All 1,144 result checks passed.

</details>

<details>
<summary><strong>Memory pressure · 37.7% lower peak private commit in a separate test</strong></summary>

### Game Mode on for both policies, with one 5% CPU budget

With a game in the foreground, three sorting jobs built indexes in chunks. We simulated low memory and changed only the scheduling policy. Each policy ran **8 times**. The table shows the averages. All **48 output checksums** matched across runs.

| Three jobs combined | Standard rotation | Memory staggering | Change |
| :--- | ---: | ---: | ---: |
| Peak private commit | 19.15 MiB | **11.92 MiB** | **−37.7%** |
| Peak working set | 35.16 MiB | **27.94 MiB** | **−20.5%** |
| First job finished | 1.23 s | **0.60 s** | **−50.7%** |
| All three finished | 2.44 s | **2.74 s** | **+12.3%** |

The first job finished sooner, but the full batch took **0.30 s longer**. We saw **no consistent improvement in game frame times**.

- **Worker memory.** The table covers only the three test processes. Private commit measures memory Windows has committed to them. Working set counts resident pages. We sampled about every 40 ms, took the peak of the three jobs’ combined usage in each run and averaged those peaks. In an earlier build with jobs that allocated all memory up front, peak private commit stayed near 27.18 MiB under both policies.
- **Frame times.** In one batch, the share of measured time in frame intervals over 50 ms rose from 18.0% to 22.5% with staggering. In the other batch it was 0% for both. Scenes varied and the combined observation window was about 37 seconds. These runs cannot establish an FPS gain.
- **Method.** We ran two batches, each in A/B/B/A order twice. A was standard rotation and B enabled `memoryStagger`. Changes use unrounded means. Run `.\build.ps1 -Benchmark` to repeat one batch of the [worker comparison](tests/stagger_bench.cpp). Frame capture requires a separate tool.

</details>

## Quick start

Native C++17 · Runs offline · No driver or admin rights required

1. [Download the portable ZIP](https://github.com/Freedom-Jack/codex-game-mode/releases/latest), extract it and run `CodexGameMode.exe`. The executable is unsigned. You can also [build from source](#build-and-test).
2. Launch a game. The controller icon in the Windows notification area turns green when scheduling is active.
3. Double-click the icon for status or right-click to change modes. Choose **Language** to switch between English and Simplified Chinese.

## How it works

| When | What Codex Game Mode does |
| --- | --- |
| A game starts | Detects Steam games, Wuthering Waves, Azur Promilia and many fullscreen Unity or Unreal games. You can also add an executable name. |
| Builds compete for CPU | Shares a default **15%** ceiling across eligible tools. Under pressure, the budget can drop to **8%** or **5%**. |
| Memory runs low | Gives one busy group a larger share so it can finish sooner. Other groups keep making progress. |
| You want full speed back | Choose **Pause and restore** at any time, or simply quit the game. |

The app checks process ancestry to target Codex tools. Your game settings, standalone terminals, model and reasoning settings stay untouched. No game injection, telemetry or chat access.

[Scheduling details and timeouts](docs/guide.en.md#which-processes-can-be-affected) · [Measure the trade-off](docs/guide.en.md#measure-the-trade-off)

## Build and test

Use PowerShell with the Visual Studio x64 C++ Build Tools and Windows SDK.

```powershell
.\build.ps1 -Test
.\build\CodexGameMode.exe
```

[Detection](src/detect.h) · [Scheduling](src/control.h) · [Tests](tests/tests.cpp) · [Contributing](CONTRIBUTING.md) · [MIT license](LICENSE)

Independent community project. No affiliation with or endorsement by OpenAI.
