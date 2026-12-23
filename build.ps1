param([switch]$Test,[switch]$Benchmark)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Visual Studio C++ x64 build tools are required.' }
$setup = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$envLines = & $env:ComSpec /d /c "call ""$setup"" >nul && set"
if ($LASTEXITCODE) { throw 'vcvars64 failed' }
foreach ($line in $envLines) {
    if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($Matches[1],$Matches[2],'Process') }
}
New-Item -ItemType Directory -Force -Path build | Out-Null
$opts = '/nologo','/std:c++17','/utf-8','/W4','/WX','/O1','/MT','/EHsc','/permissive-','/guard:cf','/DUNICODE','/D_UNICODE','/DNOMINMAX','/D_WIN32_WINNT=0x0A00'
$link = '/link','/INCREMENTAL:NO','/OPT:REF','/OPT:ICF','/DYNAMICBASE','/NXCOMPAT','/GUARD:CF','user32.lib','gdi32.lib','shell32.lib','ole32.lib','advapi32.lib','uuid.lib'
& cl.exe @opts 'src\main.cpp' '/Fo:build\game.obj' '/Fe:build\CodexGameMode.exe' @link '/SUBSYSTEM:WINDOWS'
if ($LASTEXITCODE) { throw 'Build failed' }
Copy-Item -LiteralPath config.json -Destination build -Force
if ($Test) {
    & cl.exe @opts 'tests\tests.cpp' '/Fo:build\tests.obj' '/Fe:build\tests.exe' @link '/SUBSYSTEM:CONSOLE'
    if ($LASTEXITCODE) { throw 'Test build failed' }
    & .\build\tests.exe
    if ($LASTEXITCODE) { throw 'Tests failed' }
}
if ($Benchmark) {
    & cl.exe @opts 'tests\stagger_bench.cpp' '/Fo:build\stagger_bench.obj' '/Fe:build\stagger_bench.exe' @link '/SUBSYSTEM:CONSOLE' 'psapi.lib'
    if ($LASTEXITCODE) { throw 'Benchmark build failed' }
    & .\build\stagger_bench.exe | Tee-Object -FilePath .\build\stagger.csv
    if ($LASTEXITCODE) { throw "Benchmark stopped with exit code $LASTEXITCODE" }
}
