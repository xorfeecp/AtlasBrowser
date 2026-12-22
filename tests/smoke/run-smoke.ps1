# Starts the real executables on the CI runner and checks what a user would see:
#   1. Atlas Redesign starts in each edition, loads a page, opens its own data (smoke report + screenshots).
#   2. The classic Atlas.exe still opens the data folder after the redesign migrated it.
#   3. Launch order: classic first -> redesign refuses; redesign first -> classic refuses.
param([string]$Classic, [string]$Redesign, [string]$Out = 'smoke-report.json')
$ErrorActionPreference = 'Continue'
$checks = New-Object System.Collections.ArrayList
function Check($name, $ok, $detail) { [void]$checks.Add([ordered]@{ name = $name; ok = [bool]$ok; detail = "$detail" }); Write-Host ("{0} {1}: {2}" -f ($(if ($ok) {'PASS'} else {'FAIL'}), $name, $detail)) }
function WaitExit($p, $sec) { if ($p.WaitForExit($sec * 1000)) { return $true } return $false }
function WaitWindow($p, $sec) {
  $t = [Diagnostics.Stopwatch]::StartNew()
  while ($t.Elapsed.TotalSeconds -lt $sec) { $p.Refresh(); if ($p.HasExited) { return $false }; if ($p.MainWindowHandle -ne 0) { return $true }; Start-Sleep -Milliseconds 300 }
  return $false
}
$Classic = (Resolve-Path $Classic).Path
$Redesign = (Resolve-Path $Redesign).Path
$data = Join-Path $env:LOCALAPPDATA 'Atlas'

# ---- 1. Redesign in each edition (plus Balanced at 125% and 150% display scaling)
$runs = @(
  @{ ed = 'minimal'; label = 'minimal'; scale = '' },
  @{ ed = 'balanced'; label = 'balanced'; scale = '' },
  @{ ed = 'premium'; label = 'premium'; scale = '' },
  @{ ed = 'balanced'; label = 'balanced-125'; scale = '1.25' },
  @{ ed = 'balanced'; label = 'balanced-150'; scale = '1.5' }
)
$started = Get-Date
foreach ($run in $runs) {
  $ed = $run.ed; $label = $run.label
  $rep = Join-Path $pwd "smoke-$label.json"
  Remove-Item $rep -ErrorAction SilentlyContinue
  if ($run.scale) { $env:QT_SCALE_FACTOR = $run.scale } else { Remove-Item Env:QT_SCALE_FACTOR -ErrorAction SilentlyContinue }
  $p = Start-Process $Redesign -ArgumentList "--smoke-test=$rep", "--smoke-edition=$ed", "--smoke-label=$label", "--smoke-shots=$pwd" -PassThru
  $exited = WaitExit $p 300
  if (-not $exited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
  if (Test-Path $rep) {
    $r = Get-Content $rep -Raw | ConvertFrom-Json
    foreach ($c in $r.checks) { Check "redesign [$label] $($c.name)" $c.ok $c.detail }
    Check "redesign [$label] exits cleanly" ($exited -and $p.ExitCode -eq 0) "exit $($p.ExitCode)"
  } else { Check "redesign [$label] smoke report" $false "no report (exited=$exited, code=$($p.ExitCode))" }
  if ($exited -and $p.ExitCode -ne 0 -and $p.ExitCode -ne 1) { & (Join-Path $PSScriptRoot 'show-crashes.ps1') -Since $started }
}
Remove-Item Env:QT_SCALE_FACTOR -ErrorAction SilentlyContinue

# ---- 2. Classic still opens the shared, migrated data
$c = Start-Process $Classic -PassThru
$win = WaitWindow $c 40
Start-Sleep -Seconds 6
$c.Refresh()
Check 'classic Atlas.exe opens the migrated data folder' ($win -and -not $c.HasExited -and $c.Responding) "window=$win exited=$($c.HasExited)"

# ---- 3a. Classic first, then redesign: the redesign must refuse
$r1 = Start-Process $Redesign -ArgumentList "--smoke-test=$pwd\smoke-refused.json" -PassThru
$exited = WaitExit $r1 40
Check 'launch order classic -> redesign: redesign refuses' ($exited -and $r1.ExitCode -eq 3) "exited=$exited code=$($r1.ExitCode)"
$c.Refresh()
Check 'launch order classic -> redesign: classic keeps running' (-not $c.HasExited) "classic exited=$($c.HasExited)"
[void]$c.CloseMainWindow()
if (-not (WaitExit $c 20)) { Stop-Process -Id $c.Id -Force -ErrorAction SilentlyContinue; Check 'classic closes on request' $false 'had to be killed' } else { Check 'classic closes on request' $true "exit $($c.ExitCode)" }
Get-Process Atlas -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 2

# ---- 3b. Redesign first, then classic: the classic must refuse (and bring the redesign forward)
$r2 = Start-Process $Redesign -ArgumentList "--smoke-hold=40" -PassThru
$win = WaitWindow $r2 60
Start-Sleep -Seconds 4
$c2 = Start-Process $Classic -PassThru
$cExited = WaitExit $c2 25
$c2.Refresh()
$detail = if ($cExited) { "classic exited with $($c2.ExitCode)" } else { "classic still running (window '$($c2.MainWindowTitle)')" }
Check 'launch order redesign -> classic: classic refuses' ($cExited -and $c2.ExitCode -eq 0) $detail
if (-not $cExited) { Stop-Process -Id $c2.Id -Force -ErrorAction SilentlyContinue }
$r2.Refresh()
Check 'launch order redesign -> classic: redesign keeps running' ($win -and -not $r2.HasExited) "redesign window=$win exited=$($r2.HasExited)"
Stop-Process -Id $r2.Id -Force -ErrorAction SilentlyContinue
Get-Process AtlasBrowser-Redesign, Atlas -ErrorAction SilentlyContinue | Stop-Process -Force

# ---- data folder state
$db = Join-Path $data 'browser.db'
Check 'shared data folder' (Test-Path $db) "$data (backups: $((Get-ChildItem (Join-Path $data 'backups') -ErrorAction SilentlyContinue | Measure-Object).Count))"

$failed = ($checks | Where-Object { -not $_.ok } | Measure-Object).Count
[ordered]@{ checks = $checks; failed = $failed } | ConvertTo-Json -Depth 5 | Set-Content $Out
"## Smoke tests (real executables)" >> $env:GITHUB_STEP_SUMMARY
foreach ($x in $checks) { "- $(if ($x.ok) {'PASS'} else {'FAIL'}) **$($x.name)**: $($x.detail)" >> $env:GITHUB_STEP_SUMMARY }
if ($failed -gt 0) { exit 1 }
