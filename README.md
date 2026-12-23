![Codex Game Mode for Windows x64. Give the game priority. Keep the build running.](docs/cover.svg)

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a>
  &nbsp;&nbsp;|&nbsp;&nbsp;
  <a href="https://github.com/Freedom-Jack/codex-game-mode/releases/latest"><strong>Download for Windows x64 ↓</strong></a>
  &nbsp; · &nbsp; <a href="docs/guide.en.md">User guide</a>
  &nbsp; · &nbsp; <a href="LICENSE">MIT</a>
</p>

# Codex Game Mode

**Keep playing while OpenAI Codex builds and tests your code.** This lightweight Windows tray app gives local Codex tools a shared CPU budget when a game starts. Quit the game and normal scheduling resumes.

| <img src="docs/tray-standby.svg" width="22" height="22" alt="Blue"> Standby | <img src="docs/tray-active.svg" width="22" height="22" alt="Green"> Active | <img src="docs/tray-paused.svg" width="22" height="22" alt="Amber"> Paused or limited |
| :---: | :---: | :---: |
| Waiting for a game | Codex tools yield CPU time | Double-click for details |

## Performance snapshot · [v1.4](https://github.com/Freedom-Jack/codex-game-mode/tree/v1.4.0)

**Tray app + recovery helper** · **0.069%** of system CPU on average · **2.67 MiB** private working set at the last reading

We sampled both processes for 23 seconds during gameplay. All measurements here come from one Windows PC.

### Three jobs, one 5% CPU budget

With a game in the foreground, three sorting jobs built indexes in chunks. We simulated low memory and changed only the scheduling policy. Each policy ran **8 times**. The table shows the averages. All **48 output checksums** matched across runs.

| Three jobs combined | Standard rotation | Memory staggering | Change |
| :--- | ---: | ---: | ---: |
| Peak private commit | 19.15 MiB | **11.92 MiB** | **−37.7%** |
| Peak working set | 35.16 MiB | **27.94 MiB** | **−20.5%** |
| First job finished | 1.23 s | **0.60 s** | **−50.7%** |
| All three finished | 2.44 s | **2.74 s** | **+12.3%** |

The first job finished sooner, but the full batch took **0.30 s longer**. We saw **no consistent improvement in game frame times**.

<details>
<summary><strong>Test setup, CPU comparison and how to reproduce the results</strong></summary>

- **App overhead.** The two processes averaged 23.60 MiB of combined working set including shared pages, which can be counted twice. A separate 69-second sample put average CPU usage at 0.068%.
- **Worker memory.** The table covers only the three test processes. Private commit measures memory Windows has committed to them. Working set counts resident pages. We sampled about every 40 ms, took the peak of the three jobs’ combined usage in each run and averaged those peaks. In an earlier build with jobs that allocated all memory up front, peak private commit stayed near 27.18 MiB under both policies.
- **CPU cap, separate earlier test.** A Python task averaged 7.86% of system CPU with scheduling paused and 4.55% with it active (two runs each). Elapsed time rose from 1.48 s to 3.43 s and total CPU time from 1.39 s to 1.86 s. All 1,144 result checks passed.
- **Frame times.** In one batch, the share of measured time in frame intervals over 50 ms rose from 18.0% to 22.5% with staggering. In the other batch it was 0% for both. Scenes varied and the combined observation window was about 37 seconds. These runs cannot establish an FPS gain.
- **Method.** We ran two batches, each in A/B/B/A order twice. A was standard rotation and B enabled `memoryStagger`. Changes use unrounded means. Run `.\build.ps1 -Benchmark` to repeat one batch of the [worker comparison](tests/stagger_bench.cpp). For [app overhead](tests/measure.ps1), start your local build and run `.\tests\measure.ps1 -Duration 30`. Frame capture requires a separate tool.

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
