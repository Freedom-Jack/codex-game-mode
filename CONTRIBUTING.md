# Contributing

[English guide](docs/guide.en.md) · [中文说明](docs/guide.md)

Small, reproducible reports are the most useful way to help. For detection issues, include the Windows version, game or engine, launch method, window mode and expected tray state. For scheduling issues, include a minimal command that others can reproduce with a disposable project.

## Protect your privacy

- Keep personal edits to `config.json` in the extracted or local build folder. The tracked file contains neutral defaults with empty lists.
- Describe the relevant counters in your own words. Status output and event logs may identify a game. Remove usernames, paths, tokens, prompts, private project names and unrelated processes.
- Leave raw traces, local archives, Steam manifests and screenshots containing personal details out of issues and pull requests.
- Check `git diff --cached` before committing. Use a GitHub no-reply email if you want to keep your address private.

## Changes to the scheduler

Build with `.\build.ps1 -Test` from PowerShell using the x64 Visual Studio C++ Build Tools and Windows SDK. Use isolated test processes. Cover both activation and restoration, including a negative case for unrelated processes. Keep monitoring local and avoid adding work to the idle path.

For performance changes, document the method, test duration, sample size and limitations. Report both frame times and the impact on build completion. Distinguish a configured CPU budget from measured CPU usage.

Keep the English and Chinese documentation aligned. Contributions are distributed under the [MIT license](LICENSE).
