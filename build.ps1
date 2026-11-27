# Windows convenience build. Linux uses the Makefile instead.
# Produces compressor-run.exe (phase 1) and compressor.exe (phase 2).
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root
New-Item -ItemType Directory -Force -Path "$root\build" | Out-Null

function Find-Tool([string[]]$names, [string[]]$roots) {
    foreach ($name in $names) {
        $cmd = Get-Command $name -ErrorAction SilentlyContinue
        if ($cmd) { return $cmd.Source }
    }
    foreach ($dir in $roots) {
        if (-not $dir -or -not (Test-Path $dir)) { continue }
        foreach ($name in $names) {
            $hit = Get-ChildItem -Path $dir -Filter $name -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($hit) { return $hit.FullName }
        }
    }
    return $null
}

$pkg = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages"
$tools = "$env:LOCALAPPDATA\compressor-tools"
$bison = Find-Tool @("win_bison.exe", "bison.exe") @($pkg)
$flex = Find-Tool @("win_flex.exe", "flex.exe") @($pkg)
$cc = Find-Tool @("clang.exe") @("$env:ProgramFiles\LLVM\bin")
if (-not $cc) {
    $cc = Find-Tool @("zig.exe") @($tools)
}

if (-not $bison -or -not $flex -or -not $cc) {
    Write-Error "Need win_bison, win_flex, and clang or zig. bison=$bison flex=$flex cc=$cc"
}

& $bison -d -o "$root\build\parser.tab.c" "$root\src\parser.y"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $flex -o "$root\build\lex.yy.c" "$root\src\lexer.l"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$shared = @(
    "$root\build\parser.tab.c", "$root\build\lex.yy.c",
    "$root\src\ast.c", "$root\src\sem.c"
)
$common = @("-std=c11", "-Wall", "-Wextra", "-Wno-unused-function", "-Isrc", "-Ibuild")
$isZig = (Split-Path $cc -Leaf) -eq "zig.exe"

function Invoke-CC([string[]]$ccArgs) {
    if ($isZig) { & $cc cc @ccArgs } else { & $cc @ccArgs }
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

# Phase 1, the interpreter.
Invoke-CC ($common + @("-o", "$root\compressor-run.exe") + $shared +
           @("$root\src\interp.c", "$root\src\run.c"))

# Phase 2, the ahead-of-time compiler.
Invoke-CC ($common + @("-o", "$root\compressor.exe") + $shared +
           @("$root\src\codegen.c", "$root\src\main.c"))

Write-Output "built $root\compressor-run.exe"
Write-Output "built $root\compressor.exe"
