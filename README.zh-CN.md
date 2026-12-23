![Codex 游戏模式，游戏优先，构建继续](docs/cover.svg)

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong>
  &nbsp;&nbsp;|&nbsp;&nbsp;
  <a href="https://github.com/Freedom-Jack/codex-game-mode/releases/latest"><strong>下载 Windows x64 便携版 ↓</strong></a>
  &nbsp; · &nbsp; <a href="docs/guide.md">使用说明</a>
  &nbsp; · &nbsp; <a href="LICENSE">MIT</a>
</p>

# Codex 游戏模式

边打游戏，边让 **OpenAI Codex** 在本地编译、跑测试。这个 Windows 托盘小工具会在游戏运行时，给符合条件的 Codex 开发进程分配一份共享的 CPU 预算。游戏退出后，工具会解除限制。模型、推理强度和测试命令保持原样。

**原生 C++17 · 离线运行 · 无需驱动 · 无需管理员权限**

## 开一局试试

1. [下载最新版本](https://github.com/Freedom-Jack/codex-game-mode/releases/latest)，解压后运行 `CodexGameMode.exe`。程序尚未签名，也可以[从源码构建](#构建与测试)。
2. 打开游戏，留意任务栏通知区域里的小手柄。双击查看状态。
3. 右键切换模式。想立即撤销限制，选「暂停并恢复原速」。

| 🔵 待命 | 🟢 让行 | 🟠 暂停或受限 |
| :--- | :--- | :--- |
| 等待识别游戏 | 正在为游戏留出 CPU 余量 | 双击查看具体原因 |

## 开游戏后，哪些地方会变？

- **多个任务共用一份预算。** 受管开发任务默认合计最多使用 **15%** CPU。持续高负载或可用内存偏低时，预算会收紧至 **8%** 或 **5%**。高负载 PowerShell 合计最多 5%，计入总预算。
- **内存吃紧时，重任务错峰执行。** 让一组繁忙任务优先往前跑，争取早点完成并释放内存。其他组保留运行额度。想看进度，手动展开 Codex 窗口即可。
- **识别多种游戏。** 支持 Steam 游戏窗口、《鸣潮》、《蓝色星原》和部分全屏 Unity、Unreal 游戏。未识别的游戏可以按可执行文件名添加。
- **只调整识别到的 Codex 进程。** 通过安装路径和父子关系确认来源。独立终端和游戏设置保持原样。无游戏注入、无遥测，不读取聊天内容。

CPU 硬上限仅覆盖符合条件的开发任务。Codex 界面与代理控制进程仍会占用 CPU。限速可能触发超时，计时敏感的测试可选择「仅降低优先级」或「暂停并恢复原速」后复测。

## 构建与测试

安装 Visual Studio x64 C++ Build Tools 和 Windows SDK，在 PowerShell 中运行以下命令。

```powershell
.\build.ps1 -Test
.\build\CodexGameMode.exe
```

想知道自己的电脑能改善多少？按[实测说明](docs/guide.md#开发与验证)交替比较同一场景的帧时间、慢帧数和构建耗时。

[识别逻辑](src/detect.h) · [预算策略](src/pressure.h) · [测试](tests/tests.cpp) · [参与贡献](CONTRIBUTING.md) · [MIT 许可证](LICENSE)

本项目由社区独立开发，与 OpenAI 无隶属关系，未经 OpenAI 背书。
