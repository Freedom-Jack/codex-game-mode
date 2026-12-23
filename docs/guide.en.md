# Using Codex Game Mode on Windows

[Home](../README.md) · [中文说明](guide.md) · [Get the portable ZIP](https://github.com/Freedom-Jack/codex-game-mode/releases/latest)

Extract the ZIP into a writable folder. Start `CodexGameMode.exe` once. It runs in the notification area, sometimes under the overflow arrow. The Windows x64 executable is unsigned. If you prefer, [build it locally](../README.md#build-and-test).

## Tray menu

Double-click the controller for status. Right-click for the menu. Blue means standby, green means active and amber means paused or partially limited.

| Tray label | Action |
| --- | --- |
| 查看运行状态 | Show the current mode, game detection and scheduling status. |
| 自动识别游戏 | Detect games automatically. This is the default. |
| 始终为游戏让行 | Apply scheduling limits even without detection. This mode skips automatic minimization. |
| 暂停并恢复原速 | Pause and restore scheduling. Select automatic mode to resume. |
| 游戏在前台时最小化 Codex | Toggle minimizing Codex when the game stays in front. |
| 限制高负载 PowerShell | Toggle the cap on busy PowerShell processes launched through Codex. |
| 仅降低优先级（本次运行） | Use lower thread priority without CPU caps for this session. |
| 登录 Windows 时启动 | Toggle a shortcut in your own Windows Startup folder. Off by default. |
| 编辑设置… / 重新加载设置 | Open the config file / reload it and refresh Steam detection. |
| 退出并恢复原速 | Restore scheduling and quit the tray app. |

Use the pause command if you need full CPU access right away. To remove the app, disable login startup, exit through the menu and delete the extracted folder. For upgrades, exit first and keep your own `config.json`.

## How is a game detected?

- Built-in rules recognize Wuthering Waves and Azur Promilia. A launcher on its own is insufficient.
- For Steam, the app reads local manifests on fixed drives and matches a foreground game window to its installation directory. Windowed games can qualify. Common launchers and utilities are filtered out. Reload settings after installing a game.
- For other games, it checks whether a foreground window covers the monitor and uses a known Unity or Unreal window class. A protected process or an unusual launcher can prevent detection. Use `extraGames` or the manual mode for exceptions.

Switching away from a detected game can leave the limits active. In automatic mode, two foreground observations of the same game at least 1.5 seconds apart can trigger minimization. If the Codex window is missing or the request fails, the app can try twice more. Reopening a successfully minimized window stops further attempts for that detection cycle. On exit it only attempts to restore a window it minimized itself.

## Configuration

Edit the UTF-8 [default configuration](../config.json) next to the executable, then reload. Keep valid JSON without comments. A failed reload preserves the last valid settings. A malformed file at launch starts the app paused. A missing file uses built-in defaults.

| Key | Default | Behavior |
| --- | --- | --- |
| `dynamicDetection` | `true` | Enable Steam and fullscreen engine detection. Built-in and custom games still work when disabled. |
| `cpuCapPercent` | `15` | Shared maximum for eligible development jobs. Use 5–80, or 0 for priority only. |
| `powerShellCapPercent` | `5` | Shared ceiling for busy PowerShell jobs inside the overall budget. Use 2–40, or 0 to disable. |
| `minimizeCodex` | `true` | Minimize one visible Codex window during automatic detection. |
| `adaptiveBudget` | `true` | Tighten the budget under CPU pressure or when several groups are busy. |
| `memoryAware` | `true` | Allow low available RAM to tighten the adaptive CPU budget. |
| `staggerHeavyTasks` | `true` | Rotate the larger CPU share among busy groups. |
| `extraGames` | `[]` | Additional game executable names, e.g. `["MyGame.exe"]`. |
| `excludeTools` | `[]` | Skip a tool and its non-root branch, e.g. `["node.exe"]`. |
| `logEnabled` | `true` | Rotate a small local log at 64 KiB and keep one previous copy. |

Each list accepts up to 64 filenames. Avoid paths, wildcards and escape sequences. Keep your personal settings in the extracted copy, outside the source tree.

## Which processes can be affected?

The app checks desktop and CLI installation paths, parent relationships and process creation times. It follows recognized shells and toolchains from Codex. Unknown branches stop the search. A Python or Node server launched through a recognized shell may qualify. Use `excludeTools` for long-running services. Detached tasks, WSL, custom installations and protected processes may fall outside detection.

Default-priority threads can run at lower priority. Eligible development jobs also receive CPU limits through Windows Job Objects. Desktop UI and agent control processes are outside the hard cap. A busy PowerShell group counts toward both its own ceiling and the shared budget. Windows can refuse a nested job, in which case thread priority changes may still apply.

### Why does the budget change?

| Sustained condition with default settings | Upper bound |
| --- | ---: |
| Normal load | 15% |
| Two busy groups, system CPU at least 80%, or available RAM at or below the smaller of 10% and 1,536 MiB | 8% |
| System CPU at least 94%, or available RAM at or below the smaller of 1/14 of physical RAM and 1,152 MiB | 5% |

The tightest applicable ceiling wins. CPU and RAM thresholds require two samples. Memory recovery needs about five seconds at least 256 MiB above the current threshold. A larger share moves between busy groups about every 2.1 seconds, or 3 seconds under memory pressure. Groups represent Windows jobs and may span multiple tasks. The app does not identify chats, trim working sets, edit the page file or control GPU time.

### How does restoration work?

On pause or game exit, the app removes the CPU limits and attempts to restore matching threads, checking identities and creation times. Windows job associations can remain until the processes exit. A second instance of the same executable waits during active scheduling to recover from an unexpected exit. Avoid force-closing both processes. If recovery fails, save work and restart affected applications.

## Local data

The app inspects process identities, installation paths, foreground window information and Steam manifests locally. For one ambiguous game executable it can check the window title. It does not read chat content or send telemetry. Local logs contain operational events, counts and error codes. Status output can identify a game. Redact it before sharing.

## Measure the trade-off

Run these commands in PowerShell from the repository after building and starting the app.

```powershell
.\build\CodexGameMode.exe --status | Out-String
.\tests\measure.ps1 -Duration 30
```

If the executable lives elsewhere, pass its absolute path to the measurement script with `-Program`. The script samples the utility. `PrivateWSMiB` measures private resident memory, while the summed working set can count shared pages twice. The script does not capture game frames.

For a fair comparison, warm up the same route and repeat the same local build. Keep resolution, frame cap, background apps and power conditions fixed. Alternate paused, automatic, automatic, paused. Keep the game in front and compare the 99th percentile of frame intervals, frames over 50 ms, build duration and test results. Use a separate frame-time tool. Expect a trade-off when CPU demand is high. Repeat timeout-sensitive failures at normal speed.

## Command reference

| Command | Effect |
| --- | --- |
| `--status` | Query the running instance. |
| `--probe` / `--steam-check` | Probe detection without applying policy / count recognized Steam directories. |
| `--auto` / `--on` / `--off` | Automatic / forced / paused. |
| `--reload` / `--exit` | Reload settings / restore and quit. |

`cap` is the current budget, `maxCap` the configured ceiling and `limited` the number of processes admitted to capped groups. These are policy values. Measure actual CPU use separately. `mem` and `pressure` report memory and CPU pressure levels from 0 to 2. `fallback` counts processes that could not join a capped group. `restoreErrors` indicates unconfirmed restoration.

[Game detection](../src/detect.h) · [Pressure logic](../src/pressure.h) · [Scheduling and recovery](../src/control.h) · [Window handling](../src/window.h)
