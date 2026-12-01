$ErrorActionPreference = 'Stop'
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
$app = (Select-String -Path src/config/app.h -Pattern '^#define APP_NAME\s+"([^"]+)"').Matches[0].Groups[1].Value
$root = Join-Path $env:LOCALAPPDATA "Programs\$app"
$setup = Resolve-Path build/dist/whatsrey-windows-x86_64-setup.exe
$install = Start-Process $setup -ArgumentList '/S' -PassThru -Wait
if ($install.ExitCode -ne 0) { throw "Installer exited $($install.ExitCode)" }

$cache = Join-Path $root 'lib/gdk-pixbuf-2.0/2.10.0/loaders.cache'
if (-not (Test-Path $cache)) { throw 'Missing installed pixbuf loader cache' }
$exe = Join-Path $root 'bin/wa_baileys.exe'
$smoke = Start-Process $exe -ArgumentList '--help' -PassThru -Wait
if ($smoke.ExitCode -ne 0) { throw "Installed binary exited $($smoke.ExitCode)" }

$uninstall = Start-Process (Join-Path $root 'uninstall.exe') -ArgumentList '/S' -PassThru -Wait
if ($uninstall.ExitCode -ne 0 -or (Test-Path $exe)) { throw 'Uninstall failed' }
