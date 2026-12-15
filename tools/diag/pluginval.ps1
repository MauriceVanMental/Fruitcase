# Runs pluginval (strictness 10) on the built VST3s in build\, or clap-validator on the CLAPs (-Format clap),
# optionally with an FL plugin loaded.
# pluginval always starts from a fresh instance, so the FL plugin is chosen with the test-only environment
# variable FRUITCASE_TEST_PLUGIN=<PluginId>: Fruitcase loads that plugin at construction (see
# FruitcaseProcessor::loadTestPluginFromEnvironment). Unset, Fruitcase ignores it. It never changes saved state.
# Usage: powershell -File tools\diag\pluginval.ps1 -Which inst|fx [-Format vst3|clap] [-Fl Sytrus]
#        [-Validator path\validator.exe] [-Timeout 900] [-OutDir dir] [-Full]
# Without -Validator, pluginval skips its Steinberg VST3 validator step. Message boxes the FL plugin shows
# are answered automatically and reported as POPUP in the summary line (and as [popup] in the output file).
param([ValidateSet('inst', 'fx')][string]$Which = 'inst', [ValidateSet('vst3', 'clap')][string]$Format = 'vst3',
      [string]$Fl = '', [string]$Validator = '',
      [int]$Timeout = 900, [string]$OutDir = "$env:TEMP\fruitcase-pluginval",
      [string]$Pluginval = 'C:\Tools\pluginval_Windows\pluginval.exe',
      [string]$ClapValidator = 'C:\Tools\clap-validator\clap-validator.exe', [switch]$Full)
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$name = if ($Which -eq 'inst') { 'Instrument' } else { 'Effect' }
$ext = if ($Format -eq 'clap') { 'CLAP' } else { 'VST3' }
$vst = Join-Path $root "build\src\plugin\Fruitcase${name}_artefacts\Release\$ext\Fruitcase $name.$($ext.ToLower())"
New-Item -ItemType Directory -Force $OutDir | Out-Null
$tag = if ($Fl) { $Fl -replace '[^A-Za-z0-9]', '' } else { 'none' }
$out = Join-Path $OutDir "${Format}_${Which}_$tag.txt"

if ($Fl) { $env:FRUITCASE_TEST_PLUGIN = $Fl } else { Remove-Item Env:FRUITCASE_TEST_PLUGIN -ErrorAction SilentlyContinue }
if ($Format -eq 'clap') {
    $env:NO_COLOR = '1'
    $exe = $ClapValidator
    $a = if ($Full) { @('validate', "`"$vst`"") } else { @('validate', '--only-failed', "`"$vst`"") }
} else {
    $exe = $Pluginval
    $a = @('--strictness-level', '10', '--timeout-ms', '300000')
    if ($Validator) { $a += @('--vst3validator', "`"$Validator`"") }
    if ($Full) { $a += '--verbose' }
    $a += @('--validate', "`"$vst`"")
}
$p = Start-Process -FilePath $exe -ArgumentList $a -RedirectStandardOutput $out `
    -RedirectStandardError "$out.err" -NoNewWindow -PassThru
$null = $p.Handle  # keeps the handle so ExitCode is available later

# FL plugins can show modal message boxes, which would block the run until someone clicks. Every half
# second, dialogs owned by pluginval/validator are logged as popups and answered with OK (Enter), so the
# run never needs a person. Any popup counts as a failure in the summary.
Add-Type -Namespace FcDiag -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
public delegate bool EnumProc(IntPtr h, IntPtr l);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr after, string cls, string title);
[DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
public static System.Collections.Generic.List<string> Answer(uint[] pids) {
    var log = new System.Collections.Generic.List<string>();
    EnumWindows((h, l) => {
        uint pid; GetWindowThreadProcessId(h, out pid);
        if (System.Array.IndexOf(pids, pid) < 0 || !IsWindowVisible(h)) return true;
        var c = new System.Text.StringBuilder(64); GetClassName(h, c, 64);
        if (c.ToString() != "#32770") return true;  // standard dialog class (MessageBox, task dialogs)
        var t = new System.Text.StringBuilder(256); GetWindowText(h, t, 256);
        var text = "";
        for (IntPtr s = FindWindowEx(h, IntPtr.Zero, "Static", null); s != IntPtr.Zero; s = FindWindowEx(h, s, "Static", null)) {
            var b = new System.Text.StringBuilder(1024); GetWindowText(s, b, 1024); if (b.Length > 0) text += b.ToString() + " ";
        }
        log.Add(t.ToString() + ": " + text.Trim());
        SendMessage(h, 0x0111, (IntPtr)1, IntPtr.Zero);  // WM_COMMAND IDOK
        SendMessage(h, 0x0010, IntPtr.Zero, IntPtr.Zero); // WM_CLOSE, for boxes without an OK button
        return true; }, IntPtr.Zero);
    return log;
}
'@
$popups = @()
$deadline = (Get-Date).AddSeconds($Timeout)
while (-not $p.HasExited -and (Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 500
    $pids = [uint32[]] @(Get-Process pluginval, validator, clap-validator -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })
    if ($pids.Count) { foreach ($m in [FcDiag.Win]::Answer($pids)) { $popups += $m; "[popup] $m" | Add-Content $out } }
}
if (-not $p.HasExited) {
    Get-Process pluginval, validator, clap-validator -ErrorAction SilentlyContinue | Stop-Process -Force
    $status = 'HANG'
} else { $status = "rc=$($p.ExitCode)" }
Remove-Item Env:FRUITCASE_TEST_PLUGIN -ErrorAction SilentlyContinue
$text = (Get-Content $out -Raw -ErrorAction SilentlyContinue) -replace "\x1b\[[0-9;]*m", ''  # strip colour codes
$result = if ($Format -eq 'clap') {
    if ("$text" -match '(\d+) tests run, (\d+) passed, (\d+) failed, (\d+) warnings') {
        $(if ($Matches[3] -eq '0') { 'SUCCESS' } else { 'FAILURE' }) + " ($($Matches[0]))"
    } else { 'no result' }
} elseif ("$text" -match '(?m)^SUCCESS') { 'SUCCESS' } elseif ("$text" -match 'FAILURE') { 'FAILURE' } else { 'no result' }
if ($popups.Count) { $result += " but $($popups.Count) POPUP(S): " + (($popups | Select-Object -Unique) -join " | ") }
"{5,-4} {0,-6} {1,-20} {2,-8} {3}  ({4})" -f $Which, $(if ($Fl) { $Fl } else { '(none)' }), $status, $result, $out, $Format
