![Codex Game Mode for Windows x64. Give the game priority. Keep the build running.](docs/cover.svg)

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a>
  &nbsp;&nbsp;|&nbsp;&nbsp;
  <a href="https://github.com/Freedom-Jack/codex-game-mode/releases/latest"><strong>Download for Windows x64 ↓</strong></a>
  &nbsp; · &nbsp; <a href="docs/guide.en.md">User guide</a>
  &nbsp; · &nbsp; <a href="LICENSE">MIT</a>
</p>

# Codex Game Mode

A small Windows tray app for playing games while **OpenAI Codex** builds and tests code locally. When a game starts, it gives supported Codex tools a shared CPU budget. When you quit the game, it lifts the limits. Your model, reasoning settings and test commands stay the same.

**Native C++17 · Runs offline · No driver · No admin required**

## Your turn to play

1. [Download the latest release](https://github.com/Freedom-Jack/codex-game-mode/releases/latest), extract the ZIP and run `CodexGameMode.exe`. The executable is unsigned. You can also [build from source](#build-and-test).
2. Start a game. Look for the controller in the Windows notification area. Double-click it for status.
3. Right-click to pause or change modes. The tray menu is in Chinese. [See the English menu map](docs/guide.en.md#tray-menu).

| 🔵 Standby | 🟢 Active | 🟠 Paused or limited |
| :--- | :--- | :--- |
| Waiting for a supported game | Codex gives the game more CPU headroom | Double-click to check the reason |

## What changes during a game?

- **One budget across builds.** By default, eligible tools share up to **15%** CPU. Sustained load or low available memory can tighten that to **8%** or **5%**. Busy PowerShell jobs share a 5% ceiling within that budget.
- **Heavy tasks take turns.** When RAM runs low, one busy group gets a larger share so it can finish and release memory sooner. Other groups keep running. Reopen the minimized Codex window to check progress.
- **Steam and beyond.** Detects Steam game windows, Wuthering Waves, Azur Promilia and some fullscreen Unity and Unreal games. Add an executable name for a missed game.
- **A narrow scope.** The app checks Codex installation paths and process ancestry. It leaves standalone terminals and game settings alone. No game injection, telemetry or chat access.

The CPU cap covers eligible development processes. Codex UI and agent control processes can still use CPU. Slower tasks can hit timeouts. For timing-sensitive tests, choose **仅降低优先级** (priority only) or **暂停并恢复原速** (pause and restore).

## Build and test

Use PowerShell with the Visual Studio x64 C++ Build Tools and Windows SDK.

```powershell
.\build.ps1 -Test
.\build\CodexGameMode.exe
```

Want to measure the trade-off? [Compare frame times, memory use and build duration](docs/guide.en.md#measure-the-trade-off) on your own machine.

[How detection works](src/detect.h) · [Budget policy](src/pressure.h) · [Tests](tests/tests.cpp) · [Contributing](CONTRIBUTING.md) · [MIT license](LICENSE)

Independent community project. No affiliation with or endorsement by OpenAI.
