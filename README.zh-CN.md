![Codex 游戏模式，游戏优先，构建继续](docs/cover.svg)

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong>
  &nbsp;&nbsp;|&nbsp;&nbsp;
  <a href="https://github.com/Freedom-Jack/codex-game-mode/releases/latest"><strong>下载 Windows x64 便携版 ↓</strong></a>
  &nbsp; · &nbsp; <a href="docs/guide.md">使用说明</a>
  &nbsp; · &nbsp; <a href="LICENSE">MIT</a>
</p>

# Codex 游戏模式

**你打游戏，OpenAI Codex 继续编译、跑测试。** 游戏启动时，这个轻量 Windows 托盘工具会让符合条件的 Codex 本地开发任务共用一份 CPU 预算。退出游戏后自动恢复正常调度。

| <img src="docs/tray-standby.svg" width="22" height="22" alt="浅蓝色"> 待命 | <img src="docs/tray-active.svg" width="22" height="22" alt="绿色"> 已启用 | <img src="docs/tray-paused.svg" width="22" height="22" alt="橙色"> 暂停或受限 |
| :---: | :---: | :---: |
| 等待游戏启动 | 游戏优先调度已生效 | 双击查看原因 |

## 性能实测 · [v1.4](https://github.com/Freedom-Jack/codex-game-mode/tree/v1.4.0)

**托盘程序 + 恢复进程** · 平均占用整机 CPU 的 **0.069%** · 末次采样的私有驻留内存为 **2.67 MiB**

以上是游戏运行期间连续约 23 秒的测量结果。本页实测数据来自同一台 Windows 电脑。

### 三个任务，共用 5% CPU 预算

游戏保持前台，三个排序任务分块构建索引。测试模拟低内存信号，只切换调度策略。每种策略各测 **8 轮**，表中为均值。**48 次输出**的校验值均与各自的基准一致。

| 三个任务合计 | 常规轮换 | 内存错峰 | 变化 |
| :--- | ---: | ---: | ---: |
| 私有提交峰值 | 19.15 MiB | **11.92 MiB** | **−37.7%** |
| 工作集峰值 | 35.16 MiB | **27.94 MiB** | **−20.5%** |
| 首个任务完成 | 1.23 秒 | **0.60 秒** | **−50.7%** |
| 全部任务完成 | 2.44 秒 | **2.74 秒** | **+12.3%** |

错峰让第一个任务更早完成，但整批任务多用了 **0.30 秒**。**游戏帧时间没有稳定改善。**

<details>
<summary><strong>展开查看测试条件、CPU 限速对照和复测方法</strong></summary>

- **工具自身开销。** 两个进程的平均工作集合计为 23.60 MiB，包含可能重复计入的共享页。另一次连续 69 秒的采样中，两个进程平均占用整机 CPU 的 0.068%。
- **任务内存。** 表格只统计三个测试进程。私有提交量是 Windows 承诺为进程提供的私有内存，工作集统计当前驻留在物理内存中的页面。约每 40 毫秒采样一次，先取每轮的合计峰值，再对各轮求平均。早期候选版还测过启动时就申请全部内存的任务，两种策略的私有提交峰值均约为 27.18 MiB。
- **CPU 限速。** 早期单独测过一个 Python 任务，暂停和启用调度各跑两轮。启用后，任务平均占用整机 CPU 的比例从 7.86% 降至 4.55%，耗时从 1.48 秒增至 3.43 秒，累计 CPU 时间从 1.39 秒增至 1.86 秒。1,144 次结果校验全部通过。
- **游戏帧时间。** 第一组里，超过 50 毫秒的帧间隔占观测时间的比例从 18.0% 升至 22.5%。第二组两边都是 0%。两组合计有效观测约 37 秒，游戏场景也有变化，无法据此判断帧率收益。
- **如何复测。** 共测两组，每组按「常规、错峰、错峰、常规」重复两次。变化百分比按未取整的均值计算。运行 `.\build.ps1 -Benchmark` 可复测一组[任务对照](tests/stagger_bench.cpp)。启动本地构建的程序后，运行 `.\tests\measure.ps1 -Duration 30` 可测量[工具开销](tests/measure.ps1)。记录游戏帧时间需要单独的工具。

</details>

## 快速开始

原生 C++17 · 离线运行 · 无需驱动或管理员权限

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
