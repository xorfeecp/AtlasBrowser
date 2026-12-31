# Speed comparison on the CI runner: Atlas Redesign against Microsoft Edge (same engine) opening the same local page,
# then Atlas with one of its own layers switched off at a time (ATLAS_OFF, see src/perf/Layers.h). Each variant runs
# three times on 2 processor cores (the slow-PC case) and the median is kept. Report only: it never fails the build.
#   launch: process start to the page's load event, seen through the window title
#   load / fcp: the page's own navigation timing; scroll p50/p95: frame times while the page scrolls itself for 3 s
#   memory: private memory of the whole process tree (browser + engine processes) once the page has scrolled
param([string]$Redesign, [string]$Out = 'smoke-perf-compare.json')
$ErrorActionPreference = 'Continue'
$Redesign = (Resolve-Path $Redesign).Path
$page = (Resolve-Path (Join-Path $PSScriptRoot 'page.html')).Path
$url = ([Uri]$page).AbsoluteUri
$edge = @("${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe") |
        Where-Object { Test-Path $_ } | Select-Object -First 1

# Children inherit the processor mask, so limiting this script limits everything it starts (engine processes too).
$self = [Diagnostics.Process]::GetCurrentProcess()
$self.ProcessorAffinity = [IntPtr]3

# Only processes started during this run: a long-running process can still name a parent id that Windows has since
# given to one of ours, and following it once killed the runner itself.
function Tree($rootId) {
  if (-not $rootId) { return @() }
  $all = Get-CimInstance Win32_Process -Property ProcessId, ParentProcessId, CreationDate | Where-Object { $_.CreationDate -ge $script:since }
  $ids = @($rootId); $grew = $true
  while ($grew) { $grew = $false; foreach ($p in $all) { if ($ids -contains $p.ParentProcessId -and -not ($ids -contains $p.ProcessId)) { $ids += $p.ProcessId; $grew = $true } } }
  return $ids
}
function KillTree($rootId) { foreach ($id in (Tree $rootId)) { Stop-Process -Id $id -Force -ErrorAction SilentlyContinue } }

function RunOnce($kind, $off) {
  $script:since = (Get-Date).AddSeconds(-1)
  if ($off) { $env:ATLAS_OFF = $off } else { Remove-Item Env:ATLAS_OFF -ErrorAction SilentlyContinue }
  $sw = [Diagnostics.Stopwatch]::StartNew()
  if ($kind -eq 'edge') {
    $prof = Join-Path $env:RUNNER_TEMP ("edge-perf-" + [guid]::NewGuid())
    $p = Start-Process $edge -ArgumentList "--user-data-dir=$prof", '--no-first-run', '--no-default-browser-check',
           '--disable-sync', '--window-position=0,0', '--window-size=1024,740', $url -PassThru
  } else {
    $p = Start-Process $Redesign -ArgumentList '--smoke-hold=60', $url -PassThru
  }
  $launch = $null; $title = ''
  while ($sw.Elapsed.TotalSeconds -lt 45) {
    if ($kind -eq 'edge') {
      # Edge may hand its window to another msedge process: find the browser process of this profile.
      $bp = Get-CimInstance Win32_Process -Filter "Name='msedge.exe'" | Where-Object { $_.CommandLine -like "*$prof*" -and $_.CommandLine -notlike '*--type=*' } | Select-Object -First 1
      if ($bp) { $p = Get-Process -Id $bp.ProcessId -ErrorAction SilentlyContinue }
    }
    if (-not $p) { Start-Sleep -Milliseconds 15; continue }
    $p.Refresh(); if ($p.HasExited) { break }
    $title = $p.MainWindowTitle
    if (-not $launch -and $title -match 'PERF (loaded|done)') { $launch = $sw.ElapsedMilliseconds }
    if ($title -match 'PERF done') { break }
    Start-Sleep -Milliseconds 15
  }
  $r = [ordered]@{ launchMs = $launch; title = $title }
  if ($title -match 'load=(\d+) fcp=(\d+) p50=([\d.]+) p95=([\d.]+) frames=(\d+)') {
    $r.loadMs = [int]$Matches[1]; $r.fcpMs = [int]$Matches[2]; $r.p50 = [double]$Matches[3]; $r.p95 = [double]$Matches[4]; $r.frames = [int]$Matches[5]
  }
  $procs = @(Tree $p.Id | ForEach-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue })
  $r.processes = $procs.Count
  $r.privateMb = [math]::Round((($procs | Measure-Object PrivateMemorySize64 -Sum).Sum) / 1MB)
  $r.workingSetMb = [math]::Round((($procs | Measure-Object WorkingSet64 -Sum).Sum) / 1MB)
  KillTree $p.Id
  Start-Sleep -Seconds 3                         # the data-folder lock and engine processes let go
  Get-Process AtlasBrowser-Redesign -ErrorAction SilentlyContinue | Stop-Process -Force
  return $r
}
function Median($xs) { $v = @($xs | Where-Object { $_ -ne $null } | Sort-Object); if ($v.Count -eq 0) { return $null }; return $v[[int][math]::Floor(($v.Count - 1) / 2)] }

$variants = @(
  @{ name = 'Edge'; kind = 'edge'; off = '' },
  @{ name = 'Atlas'; kind = 'atlas'; off = '' },
  @{ name = 'Atlas, old native windows (before this build)'; kind = 'atlas'; off = 'nativefix' },
  @{ name = 'Atlas, no injected page scripts'; kind = 'atlas'; off = 'scripts' },
  @{ name = 'Atlas, no ad blocking'; kind = 'atlas'; off = 'adblock' },
  @{ name = 'Atlas, no extensions'; kind = 'atlas'; off = 'extensions' },
  @{ name = 'Atlas, no painted surfaces'; kind = 'atlas'; off = 'surfaces' },
  @{ name = 'Atlas, no animations'; kind = 'atlas'; off = 'animations' },
  @{ name = 'Atlas, no browser arguments'; kind = 'atlas'; off = 'args' }
)
if (-not $edge) { $variants = $variants | Where-Object { $_.kind -ne 'edge' } }
[void](RunOnce 'atlas' '')                       # warm the disk cache for both, untimed
if ($edge) { [void](RunOnce 'edge' '') }
$rows = @()
foreach ($v in $variants) {
  $runs = @(1..3 | ForEach-Object { RunOnce $v.kind $v.off })
  $row = [ordered]@{ variant = $v.name }
  foreach ($k in 'launchMs', 'loadMs', 'fcpMs', 'p50', 'p95', 'frames', 'processes', 'privateMb', 'workingSetMb') { $row[$k] = Median ($runs | ForEach-Object { $_[$k] }) }
  $row.runs = $runs
  $rows += $row
  Write-Host ("{0,-48} launch {1,5} ms  load {2,4} ms  fcp {3,4} ms  scroll p50 {4,5} p95 {5,5} ms  {6,2} procs  {7,5} MB private" -f
    $row.variant, $row.launchMs, $row.loadMs, $row.fcpMs, $row.p50, $row.p95, $row.processes, $row.privateMb)
}
Remove-Item Env:ATLAS_OFF -ErrorAction SilentlyContinue
[ordered]@{ cores = 2; edge = $edge; rows = $rows } | ConvertTo-Json -Depth 6 | Set-Content $Out -Encoding utf8
