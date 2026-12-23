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

Native C++17 · Runs offline · No driver or admin rights required

## Quick start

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
