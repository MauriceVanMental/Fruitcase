# Runs flprobe on every installed FL plugin (or the names given), one summary line per plugin.
# Output goes to files, so a plugin that hangs (even one Windows can't kill) only costs its timeout.
# Usage: powershell -File tools\diag\probe_all.ps1 [-Names a,b] [-Timeout 40] [-OutDir dir] [-Options "--editor --set-params --automate 4"]
param([string[]]$Names, [int]$Timeout = 40, [string]$OutDir = "$env:TEMP\fruitcase-probe", [string]$Options = '--params 0')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = Join-Path $root 'build\flprobe.exe'
$fl = 'C:\Program Files\Image-Line\FL Studio 2026\Plugins\Fruity'
if (-not $Names) { $Names = Get-ChildItem "$fl\Generators", "$fl\Effects" -Directory | ForEach-Object Name }
New-Item -ItemType Directory -Force $OutDir | Out-Null
foreach ($n in $Names) {
    $out = Join-Path $OutDir ($n + '.txt')
    $p = Start-Process -FilePath $exe -ArgumentList "`"$n`" $Options" -RedirectStandardOutput $out `
        -RedirectStandardError "$out.err" -NoNewWindow -PassThru
    $null = $p.Handle  # keeps the handle so ExitCode is available later
    if (-not $p.WaitForExit($Timeout * 1000)) {
        try { $p.Kill() } catch {}
        $status = 'HANG'
    } else { $status = "rc=$($p.ExitCode)" }
    $text = Get-Content $out -Raw -ErrorAction SilentlyContinue
    $m = [regex]::Match("$text", 'result: [\w ]+|load failed: .*|not found')
    $d = [regex]::Match("$text", 'delphi: "[^"]*"|crashed in \w+')
    "$n|$status|$($m.Value)|$($d.Value)"
}
