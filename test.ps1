# Windows convenience test run. Linux uses ./run_tests.sh instead.
# Checks every example through phase 1, and through phase 2 when an LLVM
# toolchain is present.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

function Find-Exe([string]$name, [string]$rootDir) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    if ($rootDir -and (Test-Path $rootDir)) {
        $hit = Get-ChildItem $rootDir -Filter $name -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    return $null
}

$clang = Find-Exe "clang.exe" "$env:ProgramFiles\LLVM\bin"
$zig = Find-Exe "zig.exe" "$env:LOCALAPPDATA\compressor-tools"
if (-not (Test-Path "$root\compressor-run.exe") -or -not (Test-Path "$root\compressor.exe")) {
    & "$root\build.ps1"
}

function Clean([string]$text) {
    return (($text -replace "`r`n", "`n").Trim())
}

$names = @("abs", "fact", "gcd", "insertion", "max", "merge", "primes", "short", "widths")
$pass = 0
$fail = 0

foreach ($name in $names) {
    $src = "$root\examples\$name.cpr"
    $want = Clean (Get-Content "$root\tests\expected\$name.txt" -Raw)

    # Phase 1.
    $got = Clean ((& "$root\compressor-run.exe" $src | Out-String))
    if ($LASTEXITCODE -ne 0) {
        Write-Output "FAIL $name (interpreter exited $LASTEXITCODE)"; $fail++; continue
    }
    if ($got -ne $want) {
        Write-Output "FAIL $name phase 1"
        Write-Output "  expected: $want"
        Write-Output "  got:      $got"
        $fail++; continue
    }
    Write-Output "ok   $name  phase 1 interpreter"
    $pass++

    # Phase 2.
    $ll = "$root\build\$name.ll"
    $exe = "$root\build\$name.exe"
    & "$root\compressor.exe" $src -o $ll | Out-Null
    if ($LASTEXITCODE -ne 0) { Write-Output "FAIL $name (no IR)"; $fail++; continue }
    if ($clang) { & $clang $ll -o $exe } elseif ($zig) { & $zig cc $ll -o $exe } else { continue }
    if ($LASTEXITCODE -ne 0) { Write-Output "FAIL $name (link)"; $fail++; continue }
    $aot = Clean ((& $exe | Out-String))
    if ($aot -ne $want) {
        Write-Output "FAIL $name phase 2"
        Write-Output "  expected: $want"
        Write-Output "  got:      $aot"
        $fail++; continue
    }
    if ($aot -ne $got) {
        Write-Output "FAIL $name (the two phases disagree)"; $fail++; continue
    }
    Write-Output "ok   $name  phase 2 compiler, and it agrees with phase 1"
    $pass++
}

Write-Output ""
Write-Output "$pass passed, $fail failed"
if ($fail -ne 0) { exit 1 }
