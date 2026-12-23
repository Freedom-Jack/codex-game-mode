![Codex 游戏模式，游戏优先，构建继续](docs/cover.svg)

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong>
  &nbsp;&nbsp;|&nbsp;&nbsp;
  <a href="https://github.com/Freedom-Jack/codex-game-mode/releases/latest"><strong>下载 Windows x64 便携版 ↓</strong></a>
  &nbsp; · &nbsp; <a href="docs/guide.md">使用说明</a>
  &nbsp; · &nbsp; <a href="LICENSE">MIT</a>
</p>

# Codex 游戏模式

**你打游戏，OpenAI Codex 继续编译、跑测试。** 这个轻量 Windows 托盘工具会在游戏启动时，为符合条件的 Codex 本地开发任务分配一份共享的 CPU 预算。退出游戏后，自动恢复正常调度。

原生 C++17 · 离线运行 · 无需驱动或管理员权限

## 快速开始

1. [下载便携版](https://github.com/Freedom-Jack/codex-game-mode/releases/latest)，解压后运行 `CodexGameMode.exe`。程序尚未签名，也可以[从源码构建](#构建与测试)。
2. 启动游戏。任务栏通知区域里的手柄图标变绿，表示调度已生效。
3. 双击手柄查看状态，右键切换模式。在「语言」中可选择简体中文或英语。

## 工作原理

| 场景 | 工具如何响应 |
| --- | --- |
| 启动游戏 | 自动识别 Steam 游戏、《鸣潮》、《蓝色星原》和部分全屏 Unity 或 Unreal 游戏。也可以按程序文件名添加游戏。 |
| 多个任务争用 CPU | 受管任务默认共用 **15%** 的 CPU 预算。负载较高时，预算可收紧至 **8%** 或 **5%**。 |
| 可用内存偏低 | 繁忙任务组轮流优先执行，争取更早完成并释放内存。其他组保留运行额度。 |
| 想恢复原速 | 随时选择「暂停并恢复原速」，或直接退出游戏。 |

工具通过进程的父子关系识别 Codex 开发任务。游戏设置、独立终端、模型和推理强度保持原样。无游戏注入、无遥测，不读取聊天内容。

[调度与恢复](docs/guide.md#调度与恢复) · [如何测量实际效果](docs/guide.md#开发与验证)

## 构建与测试

安装 Visual Studio x64 C++ Build Tools 和 Windows SDK，在 PowerShell 中运行以下命令。

```powershell
.\build.ps1 -Test
.\build\CodexGameMode.exe
```

[游戏识别](src/detect.h) · [任务调度](src/control.h) · [测试](tests/tests.cpp) · [参与贡献](CONTRIBUTING.md) · [MIT 许可证](LICENSE)

本项目由社区独立开发，与 OpenAI 无隶属关系，未经 OpenAI 背书。
