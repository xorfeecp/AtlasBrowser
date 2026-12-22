# Prints Atlas Redesign crash records written since $Since (module + offset), and a stack from the minidump when the
# Windows debugger (cdb.exe) is on the runner. Symbols come from the build folder's PDB.
param([datetime]$Since = (Get-Date).AddHours(-2), [string]$Symbols = 'build')
$dir = Join-Path $env:LOCALAPPDATA 'Atlas\crashes'
if (-not (Test-Path $dir)) { Write-Host "no crash folder ($dir)"; return }
$cdb = @("${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64\cdb.exe", "$env:ProgramFiles\Windows Kits\10\Debuggers\x64\cdb.exe") |
  Where-Object { Test-Path $_ } | Select-Object -First 1
foreach ($j in Get-ChildItem $dir -Filter 'crash-*.json' | Where-Object { $_.LastWriteTime -ge $Since } | Sort-Object LastWriteTime) {
  Write-Host "---- crash record $($j.Name)"
  Get-Content $j.FullName -Raw | Write-Host
  $dmp = [IO.Path]::ChangeExtension($j.FullName, '.dmp')
  if ($cdb -and (Test-Path $dmp)) {
    $sym = (Resolve-Path $Symbols -ErrorAction SilentlyContinue)
    $out = & $cdb -z $dmp -y "$sym" -c '.ecxr; kn 30; q' 2>&1 | Select-String -Pattern '^\s*[0-9a-f]{2} ' , 'ExceptionAddress', 'Attempt to'
    $out | ForEach-Object { Write-Host $_.Line }
  } elseif (-not $cdb) { Write-Host '(cdb.exe not found: module and offset only)' }
}
