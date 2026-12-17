# Run from the repository root with this worktree's private instance stopped.
[CmdletBinding()]
param(
    [string]$OutDir = ("runtime/ps2/build/suite-" + [guid]::NewGuid().ToString('N').Substring(0, 8)),
    [string]$Cook = 'build/Release/p2cook.exe',
    [string]$Editor = 'build/editor/Release/mercury-engine.exe',
    [string]$SkinDump = 'build/Release/p2e_skin_dump.exe',
    [string]$AnimDump = 'build/Release/p2e_anim_dump.exe',
    [string]$RaceDump = 'build/Release/p2e_race_dump.exe',
    [string]$ArenaServer = 'build/Release/netplay_arena_server.exe',
    [string]$ArenaClient = 'build/editor/Release/netplay_arena_desktop.exe',
    [string]$RpgServer = 'build/Release/netplay_rpg_server.exe',
    [string]$RpgClient = 'build/editor/Release/netplay_rpg_desktop.exe',
    [switch]$Cleanup
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
if ($PWD.Path -ne $root) { throw "Run from $root" }
$app = (Resolve-Path -LiteralPath $Cook).Path
$editor = (Resolve-Path -LiteralPath $Editor).Path
$dump = (Resolve-Path -LiteralPath $SkinDump).Path
$animDump = (Resolve-Path -LiteralPath $AnimDump).Path
$raceDump = (Resolve-Path -LiteralPath $RaceDump).Path
$arenaServer = (Resolve-Path -LiteralPath $ArenaServer).Path
$arenaClient = (Resolve-Path -LiteralPath $ArenaClient).Path
$rpgServer = (Resolve-Path -LiteralPath $RpgServer).Path
$rpgClient = (Resolve-Path -LiteralPath $RpgClient).Path
$instance = 'tools/emulator/pcsx2-instance.mjs'
$status = node $instance status | ConvertFrom-Json
if ($LASTEXITCODE -or !$status -or $status.running) { throw 'Set up and stop the private instance first' }
# Ethernet left on made the sectors step's frame late; the network step turns it on itself.
$ini = (Resolve-Path -LiteralPath '.emu/pcsx2/inis/PCSX2.ini').Path
$settings = [IO.File]::ReadAllText($ini) -replace '(?m)^EthEnable\s*=[^\r\n]*', 'EthEnable = false'
[IO.File]::WriteAllText($ini, $settings)
$r = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
if (Test-Path -LiteralPath $r) { throw "Choose a new output folder. $r exists." }
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
$failed = @()

function Assert-CommandSuccess([string]$Name) {
    if ($LASTEXITCODE) { throw "$Name failed with exit code $LASTEXITCODE" }
}

function Invoke-SuiteStep([string]$Label, [scriptblock]$Run) {
    $log = "$r/logs/$Label.log"
    # Windows PowerShell represents redirected native stderr as error records.
    # A number of fixtures send normal compiler progress there.
    $ErrorActionPreference = 'Continue'
    try {
        & $Run *> $log
        $code = $LASTEXITCODE
    } catch {
        $_ | Out-File -Append -LiteralPath $log
        $code = 1
    }
    if ($code -or (Select-String -LiteralPath $log -Pattern '\bwarning:|\berror:' -Quiet -CaseSensitive)) {
        $script:failed += $Label
        "FAIL $Label"
        Get-Content -LiteralPath $log -Tail 12
        # A test that died may leave its emulator running, which fails every later one.
        try { node $instance stop *> $null } catch { "Could not stop the private instance after $Label" }
    } else { "PASS $Label" }
}

function Test-SuiteScene($Directory, $Mode, $Name) {
    Invoke-SuiteStep "scene-$Name" {
        node $instance launch --elf "$Directory/game.elf"
        Assert-CommandSuccess 'launch'
        try {
            node tests/emulator/heartbeat.mjs $Mode
            Assert-CommandSuccess 'heartbeat'
        } finally {
            node $instance stop
            Assert-CommandSuccess 'stop'
        }
    }
}

function Invoke-EmulatorSuite {
    node --input-type=module -e "import {stageRuntime} from './tests/emulator/stage.mjs'; stageRuntime(process.argv[1])" $r
    Assert-CommandSuccess 'stageRuntime'
    $template = Get-Content -Raw runtime/ps2/staged.yaml
    if (!$template.Contains('debug: true')) { throw 'Update suite build flags for staged.yaml' }
    Push-Location -LiteralPath $r
    try {
        foreach ($name in 'vu', 'ee', 'off', 'lean') {
            $flags = @{vu = ''; ee = 'P2E_EE_ONLY'; off = 'P2E_PROFILE=0'; lean = 'P2E_PROFILE=0, P2E_MEMSTATS=0'}[$name]
            $config = $template
            if ($flags) { $config = $config.Replace('debug: true', "debug: true`n    defines: [$flags]") }
            Set-Content -Encoding ascii "$name.yaml" $config
            Invoke-SuiteStep "build-$name" { ps2build build -c "$name.yaml" -o $name --toolchain gcc }
        }
    } finally { Pop-Location }
    if ($script:failed.Count) { throw "Build failures in $r/logs" }

    & $app new "$r/demo" Demo | Out-Null
    Assert-CommandSuccess 'create demo'
    & $app new "$r/plat" Platformer platformer | Out-Null
    Assert-CommandSuccess 'create platformer'
    & $app new "$r/fps" Relay firstperson | Out-Null
    Assert-CommandSuccess 'create firstperson'
    foreach ($d in 'demo', 'plat', 'fps') {
        & $app cook "$r/$d/project.p2proj" "$r/$d/GAME.PAK" | Out-Null
        Assert-CommandSuccess "cook $d"
    }
    $vu = "$r/vu/bin/game.elf"
    $ee = "$r/ee/bin/game.elf"
    $cases = node tests/emulator/cases.mjs $app "$r/demo" $vu
    Assert-CommandSuccess 'cases'
    Copy-Item "$cases/still/GAME.PAK" "$r/ee/bin/"
    Copy-Item "$cases/still/GAME.PAK" "$r/off/bin/"
    Copy-Item $vu "$r/demo/"
    Copy-Item $vu "$r/plat/"
    $ErrorActionPreference = 'Continue'
    $replay = node tests/emulator/platformer.mjs $app "$r/plat" $vu 2> "$r/logs/replay.log"
    $ErrorActionPreference = 'Stop'
    Assert-CommandSuccess 'replay'
    if (Select-String -LiteralPath "$r/logs/replay.log" -Pattern 'warning:|error:') { throw 'Replay build diagnostics' }

    Invoke-SuiteStep 'vu_layout' { node tests/emulator/vu_layout.mjs }
    Test-SuiteScene "$r/demo" '--starter' 'starter'
    Test-SuiteScene "$cases/still" '--vu' 'vu'
    Test-SuiteScene "$r/ee/bin" '--ee' 'ee'
    Test-SuiteScene "$r/off/bin" '--vu' 'profile-off'
    foreach ($m in 'alpha', 'near', 'rotate') { Test-SuiteScene "$cases/$m" "--$m" $m }
    foreach ($m in 'missing', 'corrupt') { Test-SuiteScene "$cases/$m" '--error' $m }
    Test-SuiteScene "$r/plat" '--platformer' 'platformer'
    foreach ($m in 'roundtrip', 'restart', 'dense', 'transforms') { Test-SuiteScene "$replay/$m" "--$m" $m }
    Invoke-SuiteStep 'compare' { node tests/emulator/compare.mjs $app $editor "$r/fps" $vu $ee }
    Invoke-SuiteStep 'compare-menu' { node tests/emulator/compare.mjs $app $editor --menu }
    Invoke-SuiteStep 'indexed' { node tests/emulator/indexed.mjs $app $vu $ee }
    Invoke-SuiteStep 'atlas' { node tests/emulator/atlas.mjs $app $editor $vu }
    Invoke-SuiteStep 'sectors' { node tests/emulator/sectors.mjs $app $editor $vu }
    Invoke-SuiteStep 'effects' { node tests/emulator/effects.mjs $app $editor }
    Invoke-SuiteStep 'vehicles' { node tests/emulator/vehicles.mjs $app $editor $raceDump }
    Invoke-SuiteStep 'walkthrough' { node tests/emulator/walkthrough.mjs $app }
    Invoke-SuiteStep 'boot' { node tests/emulator/boot.mjs "$r/plat" $app }
    Invoke-SuiteStep 'memory' { node tests/emulator/memory.mjs "$r/plat" }
    Invoke-SuiteStep 'profile' { node tests/emulator/profile.mjs "$r/plat" }
    Invoke-SuiteStep 'diag' { node tests/emulator/diag.mjs "$r/plat" }
    Invoke-SuiteStep 'dma' { node tests/emulator/dma_fault.mjs $app }
    Invoke-SuiteStep 'saves' { node tests/emulator/saves.mjs $app }
    Invoke-SuiteStep 'gameplay' { node tests/emulator/gameplay.mjs $app }
    Invoke-SuiteStep 'combat' { node tests/emulator/combat.mjs $app }
    Invoke-SuiteStep 'enemy' { node tests/emulator/enemy.mjs $app }
    Invoke-SuiteStep 'arena' { node tests/emulator/arena.mjs $app }
    # Needs this computer to have a private LAN address (docs/TESTING.md).
    Invoke-SuiteStep 'network' { node tests/emulator/network.mjs $app $arenaServer $arenaClient $rpgServer $rpgClient }
    Invoke-SuiteStep 'dialogue' { node tests/emulator/dialogue.mjs $app }
    Invoke-SuiteStep 'rpg' { node tests/emulator/rpg.mjs $app }
    Invoke-SuiteStep 'racing' { node tests/emulator/racing.mjs $app }
    Invoke-SuiteStep 'streaming' { node tests/emulator/streaming.mjs $app }
    Invoke-SuiteStep 'mixer' { node tests/emulator/mixer.mjs $app }
    Invoke-SuiteStep 'disc' { node tests/emulator/disc.mjs $app }
    Invoke-SuiteStep 'mmce' { node tests/emulator/mmce.mjs $app }
    Invoke-SuiteStep 'saves-mmce' { node tests/emulator/saves.mjs $app mmce }
    Invoke-SuiteStep 'crash' { node tests/emulator/crash.mjs $app }
    Invoke-SuiteStep 'recovery' { node tests/emulator/recovery.mjs $app }
    Invoke-SuiteStep 'soak-short' { node tests/emulator/soak.mjs $app 8 18 }
    Invoke-SuiteStep 'skinning' { node tests/emulator/skinning.mjs $app $editor $dump }
    Invoke-SuiteStep 'animation' { node tests/emulator/anim.mjs $app $animDump }
    Invoke-SuiteStep 'features' { node tests/emulator/features.mjs $app }
    $status = node $instance status | ConvertFrom-Json
    if ($LASTEXITCODE -or !$status -or $status.running) { throw 'Private emulator did not stop' }
    if ($script:failed.Count) { throw "Failed checks: $($script:failed -join ', ')" }
}

# Never reuse an existing folder. Leave failed runs and independent fixture
# folders for investigation. Cleanup is opt-in and confined to this new tree.
$created = New-Item -ItemType Directory -Path $r
"Suite output $r"
try {
    $env:TEMP = $env:TMP = (New-Item -ItemType Directory -Force "$root/build/tmp").FullName
    New-Item -ItemType Directory -Force "$root/runtime/ps2/build" | Out-Null
    New-Item -ItemType Directory -Path "$r/logs" | Out-Null
    Invoke-EmulatorSuite
    if ($Cleanup) {
        $check = Get-Item -LiteralPath $r -Force
        if ($check.FullName -ne $created.FullName -or $check.CreationTimeUtc -ne $created.CreationTimeUtc -or
            $check.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Output directory changed' }
        Remove-Item -LiteralPath $check.FullName -Recurse -Force
    }
    'PASS combined emulator suite'
} finally {
    $env:TEMP = $oldTemp
    $env:TMP = $oldTmp
}
