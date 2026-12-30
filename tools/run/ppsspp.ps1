# Runs build/eboot/<Name>/EBOOT.PBP with the files of build/host in the portable PPSSPP and prints results.txt
param([string]$Name, [int]$Timeout = 20, [string[]]$Files = @("image.bin", "stubs.bin", "hot.bin"))
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$game = "$root\emu\ppsspp\memstick\PSP\GAME\W4_$Name"
New-Item -ItemType Directory -Force $game | Out-Null
Copy-Item "$root\build\eboot\$Name\EBOOT.PBP" $game -Force
foreach ($f in $Files) { Copy-Item "$root\build\host\$f" $game -Force }
Remove-Item "$game\results.txt" -ErrorAction SilentlyContinue
$log = "$root\build\ppsspp.log"
Remove-Item $log -ErrorAction SilentlyContinue
$p = Start-Process "$root\emu\ppsspp\PPSSPPWindows64.exe" -ArgumentList "--log=`"$log`"", "`"$game\EBOOT.PBP`"" -PassThru
$t0 = Get-Date
while (((Get-Date) - $t0).TotalSeconds -lt $Timeout -and -not $p.HasExited) {
    Start-Sleep -Milliseconds 300
    if ((Test-Path "$game\results.txt") -and (Select-String -Path "$game\results.txt" -Pattern "^done" -Quiet)) { break }
    if ((Test-Path $log) -and (Select-String -Path $log -Pattern "Jump to invalid|Bad memory access|Bad execution|Unknown instruction|Core.*error|Invalid address.*PC" -Quiet)) { "PPSSPP reports a crash"; Start-Sleep -Milliseconds 500; break }
}
# Still running without a result: ask the emulator where the program is
$state = @(); $done = (Test-Path "$game\results.txt") -and (Select-String -Path "$game\results.txt" -Pattern "^done" -Quiet)
if (-not $p.HasExited -and -not $done) { $state = python "$root\tools\run\ppdbg.py" 49636 2>&1 | ForEach-Object { "DBG $_" } }
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
"elapsed {0:n1} s" -f ((Get-Date) - $t0).TotalSeconds
if (Test-Path "$game\results.txt") { Get-Content "$game\results.txt" } else { "no results.txt" }
$state
