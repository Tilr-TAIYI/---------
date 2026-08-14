# Task 1 Report: Cumulative Runtime State

## Archive

The v0.1 candidates were copied without development sources. Verification used:

```powershell
Get-FileHash 'C++-rule/releases/v0.1/player-balanced.so','C++-rule/releases/v0.1/player-fast.so' -Algorithm SHA256 | Format-List Path,Hash
Get-ChildItem -File 'C++-rule/releases/v0.1' | Select-Object Name,Length
```

The directory contains exactly:

```text
player-balanced.so  32680  F2E23F1F00156958BEB82870D92D1C9016FF96209BFD084FB259EF56A63A7389
player-fast.so      20192  F2BCC759D8C333B7C03858AFEEC3F107C9BC45EBC300488CBA635C23262C3F8F
```

## Original RED

Before production changes, the cumulative-map test was compiled with this exact command:

```powershell
& 'D:\Software\Official\mingw64\bin\g++.exe' -std=c++17 -O0 -DGOLDRUSH_TESTING=1 -I'C++-rule' 'C++-rule/tests/test_player.cpp' 'C++-rule/player.cpp' -o 'C++-rule/.tmp-task1-red.exe'
```

It failed for the intended missing hook:

```text
undefined reference to `goldrushTestMapId'
undefined reference to `goldrushTestMapId'
collect2.exe: error: ld returned 1 exit status
```

The review-round positive rollback assertion was added after the runtime fix. It passed
immediately against the already-correct `input.round < last_round` reset behavior, so it is
test-only coverage and is not presented as a second RED.

## Implementation

`Runtime` now owns fixed-capacity cumulative terrain count, round-0 spawns, eight recent
endpoints per unit, target identity, previous gold, and stagnation counters. A first
observation increments `known_cells`; a unique public template becomes active only after
all 289 terrain cells have been observed. The test hook is compiled only with
`GOLDRUSH_TESTING`.

Black-box hook assertions prove cumulative map recognition resets on a partial round 0 input
and on a decreasing positive round. The existing equal-output check proves decision-level
determinism for its fixture; it does not by itself prove every private runtime field was
byte-identically reset.

## GREEN

Balanced command:

```powershell
& 'D:\Software\Official\mingw64\bin\g++.exe' -std=c++17 -O3 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -DGOLDRUSH_TESTING=1 -I'C++-rule' 'C++-rule/tests/test_player.cpp' 'C++-rule/player.cpp' -o 'C++-rule/.tmp-task1-fix-balanced.exe'; if ($LASTEXITCODE -eq 0) { & 'C++-rule/.tmp-task1-fix-balanced.exe' }
```

```text
benchmark calls=100000 median_ns=38000 p90_ns=39000 max_ns=267000 checksum=483332
all tests passed
```

Fast command:

```powershell
& 'D:\Software\Official\mingw64\bin\g++.exe' -std=c++17 -O3 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -DGOLDRUSH_TESTING=1 -DSTRATEGY_FAST=1 -I'C++-rule' 'C++-rule/tests/test_player.cpp' 'C++-rule/player.cpp' -o 'C++-rule/.tmp-task1-fix-fast.exe'; if ($LASTEXITCODE -eq 0) { & 'C++-rule/.tmp-task1-fix-fast.exe' }
```

```text
benchmark calls=100000 median_ns=0 p90_ns=1000 max_ns=114000 checksum=483336
all tests passed
```

## Build And Exports

Production build and inspection:

```powershell
& 'D:\Software\Official\mingw64\bin\g++.exe' -std=c++17 -O3 -fPIC -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -shared -I'C++-rule' 'C++-rule/player.cpp' -o 'C++-rule/.tmp-task1-fix-production.dll'; if ($LASTEXITCODE -eq 0) { & 'D:\Software\Official\mingw64\bin\objdump.exe' -p 'C++-rule/.tmp-task1-fix-production.dll' | Select-String 'goldrushTestMapId|moveDecision' }
```

```text
[   0] +base[   1]  0000 moveDecision
```

Testing build and inspection:

```powershell
& 'D:\Software\Official\mingw64\bin\g++.exe' -std=c++17 -O3 -fPIC -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -shared -DGOLDRUSH_TESTING=1 -I'C++-rule' 'C++-rule/player.cpp' -o 'C++-rule/.tmp-task1-fix-testing.dll'; if ($LASTEXITCODE -eq 0) { & 'D:\Software\Official\mingw64\bin\objdump.exe' -p 'C++-rule/.tmp-task1-fix-testing.dll' | Select-String 'goldrushTestMapId|moveDecision' }
```

```text
[   0] +base[   1]  0000 goldrushTestMapId
[   1] +base[   2]  0001 moveDecision
```

Cleanup command:

```powershell
$paths = @('C++-rule/.tmp-task1-fix-balanced.exe','C++-rule/.tmp-task1-fix-fast.exe','C++-rule/.tmp-task1-fix-production.dll','C++-rule/.tmp-task1-fix-testing.dll'); foreach ($path in $paths) { if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force } }; Get-ChildItem -File 'C++-rule' | Where-Object { $_.Name -like '.tmp-task1-fix-*' } | Select-Object Name
```

Files changed for Task 1 are `C++-rule/player.cpp`, `C++-rule/tests/test_player.cpp`,
`C++-rule/Makefile`, the two archived `.so` files, and this report. The review fix changed
only the test and report.

Concern: this is Windows MinGW logic and export evidence, not Linux ABI evidence. The
compiler-equipped Linux image was unavailable; Linux/server validation remains for the
later integration gate. No credentials were recorded.
