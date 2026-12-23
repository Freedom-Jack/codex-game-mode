![Codex Game Mode — Windows x64](docs/cover.svg)

**游戏优先，Codex 继续工作。** 一个原生 Windows 托盘工具。游戏在前台时自动收起 Codex 窗口，给本地开发任务限速。退出游戏后恢复，模型和推理设置保持原样。

[下载便携版](https://github.com/Freedom-Jack/codex-game-mode/releases/latest) · [设置与恢复](docs/guide.md) · [测试](tests/tests.cpp)

### 开始使用

解压后运行 `CodexGameMode.exe`。双击托盘手柄看状态，右键可切换模式或开启登录自启。

| 🔵 待命 | 🟢 让行 | 🟠 暂停或受限 |
| --- | --- | --- |
| 识别 Steam 游戏窗口、鸣潮、蓝色星原和部分全屏游戏 | 调低普通工作线程优先级，按负载把开发任务的共享 CPU 预算从 15% 收紧到 8% 或 5% | 双击查看原因，随时恢复原速 |

- **窗口只收一次。** 窗口未就绪时会有限重试。手动展开后，可以继续看进度。原先就最小化的窗口保持原样。
- **重任务轮流优先。** 多组开发任务同时忙碌时，约每 2 至 3 秒轮换一次。其他组保留运行额度，不冻结进程。游戏中约每 300 毫秒查找刚启动的工具，待命时不做这项检查。
- **内存紧张时自动减速。** 根据持续可用内存收紧 CPU 预算，保留任务和测试内容。
- **高负载 PowerShell 共享至多 5%。** 这部分计入当前总预算，仅限成功纳管的 Codex 开发进程。遇到计时敏感的测试，可选“仅降低优先级”。

本地读取 Steam 安装清单，无需联网或管理员权限。

### 从源码构建

安装 Visual Studio C++ x64 Build Tools 和 Windows SDK，在 PowerShell 中运行以下命令。

```powershell
.\build.ps1 -Test
.\build\CodexGameMode.exe
```

实际开销可用 `.\tests\measure.ps1` 在自己的电脑上测量。
