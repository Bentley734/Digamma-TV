# SPDX-License-Identifier: GPL-3.0-or-later
# Digamma TV 0.1.6 for portable VIper with Plex6 0.2.15, 0.2.16 or 0.2.19.
# Backup and restore follow the Plex6 Windows installer.
[CmdletBinding(SupportsShouldProcess=$true)]
param([ValidateSet('Check','Install','Restore')][string]$Action='Check')
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest

if (!$env:LOCALAPPDATA -or $env:LOCALAPPDATA -notmatch '^[A-Za-z]:\\') { throw 'A standard Windows profile is required.' }
$local=[IO.Path]::GetFullPath($env:LOCALAPPDATA)
$runner=Join-Path $local 'vodka-continued'
$desktop=Join-Path $runner 'mods\Digamma-Desktop'
$payload=Join-Path $PSScriptRoot 'payload'
$backups=Join-Path $local 'DigammaTV\backups'
$record=Join-Path $backups 'before-DigammaTV'
$receipt=Join-Path $record 'SHA256.txt'
$dll='viper_in_game_tv.dll'
$original=Join-Path $record $dll
$old='1D95C698E21D478E6A20729E9723F4A9D71D59EBE2A261164CB33738C2A5E209'
$player215='3C9CC4FA3D46F050EF23B195D97D70D3E3639714798844CFEF1725B79E5F4FFF'
$player216='2EDE624A6A5B51371AC6874FEC7172840577A4951898377454782EDBF3B1977A'
$player219='979F2B0BABC078D1A9D02C1DAAF4A4ADBE33DDE22B4AB1F1B598B27315B13C82'
# Each accepted receipt must match a whole release, including unchanged files.
$version010=@{
    'DigammaTV.exe' = '56329C6CCFA36DF2DCB09B577024F5E41B0D5FFC8A49A0926956C85718219685'
    'DigammaTV.asi' = 'E8209E45080D63217C2EBD0BD495E761532CF3132A5B1C1328B4ECDC31612BB5'
    'viper_in_game_tv.dll' = 'BB011C074A9A44CFDB1B760822C3993F1FE043A9938782317E4E9239DAFAE88A'
}
$version011=$version010.Clone()
$version011[$dll]='3C4843786034EB2C68394967DDF510BF7AD88A47F4E94A86A39BE379EA5FE47D'
$version012=$version011.Clone()
$version012['DigammaTV.asi']='D1571E180867D762970B4DAA8B7803A94B931115A3095339ECE57CF668808FF8'
$version013=@{
    'DigammaTV.exe' = 'D02BBBB4A96A5E9CC7CAF95EF7A593BAC7FCD01F8547F5B288205CC6A180626D'
    'DigammaTV.asi' = '27000AB846647646C3C6083B17CF4FA535B9A3E1709A166C09C20BA97A86C8B2'
    'viper_in_game_tv.dll' = '0BECB25CC9E4990D2A307F9B18EF2AA40B46A154FB4100480C249AFFF8F77746'
}
$version014=$version013.Clone()
$version014['DigammaTV.exe']='F275DFC4E330C7BB752E8034781A122161E749CAC367D629FE8133212A874270'
$version014[$dll]='CA501227CB0B62DBE81157AF31002985D829DF749CC50CC4086167AE35711081'
$version015=$version014.Clone()
$version015['DigammaTV.asi']='266DB5117DF4A9F3F416579C1C6213B44171CB1CD7F4AAA7FC65EE2CC3A401DA'
$version015[$dll]='C392D860D4756FAE6F124E3A81986B7B0623AD1A7DC7B85B891B0FCED3CADED3'
$version016=$version015.Clone()
$version016['DigammaTV.exe']='19B22BAC7CBCC417970C59637A1F07B3F1A2B675DB15FF6F732224C6671FA446'
$version016[$dll]='7D92D9277AFA538F85B5A98B8B8A43E6BF84799D1A13C75033D1453E9F64FB85'
$accepted=@{'0.1.0'=$version010;'0.1.1'=$version011;'0.1.2'=$version012;'0.1.3'=$version013;'0.1.4'=$version014;'0.1.5'=$version015}
$plexReceivers=@{$player215=$old;$player216=$version015[$dll];$player219=$version016[$dll]}
$names=@('DigammaTV.exe','DigammaTV.asi',$dll)
$targets=@{
    'DigammaTV.exe' = (Join-Path $desktop 'DigammaTV.exe')
    'DigammaTV.asi' = (Join-Path $runner 'plugins\DigammaTV.asi')
    'viper_in_game_tv.dll' = (Join-Path $runner 'mods\viper\mods\viper_in_game_tv.dll')
}
$restore=$Action -eq 'Restore'

function Assert-Closed {
    if (Get-Process -Name 'vodka-continued','game_scarlett_master','Plex6','Plex6Prompt','DigammaTV','Digamma' -ErrorAction SilentlyContinue) {
        throw 'Close the game, Plex6 and Digamma before running setup.'
    }
}
function Assert-PlainPath([string]$Path) {
    $p=[IO.Path]::GetFullPath($Path)
    while ($p) {
        $item=Get-Item -LiteralPath $p -Force -ErrorAction SilentlyContinue
        if ($null -ne $item -and ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Refusing redirected file or directory at $p"
        }
        $p=[IO.Path]::GetDirectoryName($p)
    }
}
function New-PlainDirectory([string]$Path) {
    Assert-PlainPath $Path
    [void][IO.Directory]::CreateDirectory($Path)
    Assert-PlainPath $Path
}
function Read-Digest([string]$Path) {
    Assert-PlainPath $Path
    if (!(Test-Path -LiteralPath $Path)) { return '-' }
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Expected a file at $Path" }
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}
function Assert-Digest([string]$Path,[string]$Expected) {
    if ((Read-Digest $Path) -ne $Expected) { throw "Missing or changed file at $Path" }
}
function Assert-Prerequisites {
    if ($env:VIPER_HOME -or $env:VIPER_CORE -or $env:VIPER_MODS_DIR) { throw 'Custom VIper layout is unsupported.' }
    $known=@{
        'vodka-continued\vodka-continued.exe'='230804AC9C10B3D0EBA5B2326DDB172209BAF765CDBD4A6D513CC330D9800EA9'
        'vodka-continued\vise_core.dll'='8E641290AEBF516E4E10D52FA46BA48D5A5FDF8C528E8936376D9A52ED12A1E4'
        'vodka-continued\plugins\Plex6TV.asi'='0615E1FA24570F1D697D373251311370845FC51C1353BEBE935E9A0CE03AD164'
        'vodka-continued\mods\viper_asi.dll'='E82FB6EC11B483F0CCD9EFED6F2A5BB692D04D05E2185307A306D1A202E8855E'
        'vodka-continued\mods\viper\core\viper_core.dll'='8224FE9B1A8526DAFA12C6A1C00CBF7128CFE8B08EFFD55ED42C93B4CC10CE4C'
        'Plex6\Plex6Prompt.exe'='538B64C3B15838B667122193C33CED9D9B9377EE30161F90D0EAC10E1FB33E3C'
    }
    foreach ($path in $known.Keys) { Assert-Digest (Join-Path $local $path) $known[$path] }
    if (!$plexReceivers.ContainsKey($playerHash)) { throw 'Install Plex6 0.2.19 first. Existing 0.2.15 and 0.2.16 setups are also supported.' }
    # Digamma TV never starts or replaces the desktop player. The 0.5.4 and
    # 0.5.5 desktop releases share the same library location.
    $desktopApp=Join-Path $desktop 'Digamma.exe'
    $roms=Join-Path $desktop 'roms'
    Assert-PlainPath $desktopApp
    Assert-PlainPath $roms
    if (!(Test-Path -LiteralPath $desktopApp -PathType Leaf) -or (Get-Item -LiteralPath $desktopApp).Length -eq 0) {
        throw 'Install Digamma-PC in mods\Digamma-Desktop first.'
    }
    if (!(Test-Path -LiteralPath $roms -PathType Container)) { throw 'Missing Digamma-Desktop roms folder.' }
}
function Read-Manifest([string]$Path) {
    Assert-PlainPath $Path
    if (!(Test-Path -LiteralPath $Path -PathType Leaf) -or (Get-Item -LiteralPath $Path).Length -gt 1024) {
        throw "Missing or invalid manifest at $Path"
    }
    $values=@{}
    foreach ($row in [IO.File]::ReadAllLines($Path)) {
        if (!$row) { continue }
        if ($row -cnotmatch '^([0-9a-fA-F]{64})  ([A-Za-z0-9_.]+)$') { throw "Malformed SHA256 line in $Path" }
        $file=$Matches[2]
        if ($file -cnotin $names -or $values.ContainsKey($file)) { throw "Unexpected or repeated filename in $Path" }
        $values[$file]=$Matches[1].ToUpperInvariant()
    }
    if ($values.Count -ne 3 -or $values[$dll] -eq $old) { throw "Incorrect Digamma TV manifest at $Path" }
    return $values
}
function Test-ManifestMatch([hashtable]$Left,[hashtable]$Right) {
    foreach ($name in $names) {
        if ($Left[$name] -ne $Right[$name]) { return $false }
    }
    return $true
}
function Confirm-Record([hashtable]$Expected) {
    Assert-Digest $original $beforeReceiver
    if (!(Test-ManifestMatch (Read-Manifest $receipt) $Expected)) { throw 'Digamma TV receipt changed during setup.' }
}

Assert-Closed
Assert-PlainPath $record
$hasRecord=Test-Path -LiteralPath $record -PathType Container
$playerHash=Read-Digest (Join-Path $local 'Plex6\Plex6.exe')
if ($restore) {
    if (!$hasRecord) { throw "No active Digamma TV backup at $record" }
    $order=@($dll,'DigammaTV.asi','DigammaTV.exe')
} else {
    Assert-Prerequisites
    if (!(Test-ManifestMatch (Read-Manifest (Join-Path $payload 'SHA256.txt')) $version016)) {
        throw 'Expected the complete Digamma TV 0.1.6 package. Extract it again into an empty folder.'
    }
    $order=$names
}
$hashes=$version016
# Keep the first Plex6 receiver through every upgrade. A fresh Plex6
# 0.2.19 setup already owns the same DLL, so it never needs replacing.
$beforeReceiver=if ($hasRecord) { Read-Digest $original } else { Read-Digest $targets[$dll] }
if (!$plexReceivers.ContainsValue($beforeReceiver)) {
    throw 'Unrecognized TV receiver or backup. Check your Plex6 installation.'
}
if (!$hasRecord -and $beforeReceiver -ne $plexReceivers[$playerHash]) {
    throw 'Plex6 requires its matching TV receiver. Check the Plex6 installation.'
}
if ($restore -and $beforeReceiver -ne $plexReceivers[$playerHash]) {
    if ($playerHash -eq $player219) { throw 'Restore Plex6 0.2.19 first, then restore Digamma TV.' }
    if ($playerHash -eq $player216 -and $beforeReceiver -eq $old) { throw 'Restore Plex6 0.2.16 first, then restore Digamma TV.' }
    throw 'The original receiver does not match the installed Plex6 player. Check the Plex6 installation before restoring Digamma TV.'
}
$upgrade=$false
$saved=$hashes
if ($hasRecord) {
    $saved=Read-Manifest $receipt
    Confirm-Record $saved
    if (!(Test-ManifestMatch $saved $hashes)) {
        $priorVersion=$null
        foreach ($version in $accepted.Keys) {
            if (Test-ManifestMatch $saved $accepted[$version]) { $priorVersion=$version; break }
        }
        if ($restore -or !$priorVersion) { throw 'Unknown Digamma TV receipt. Use the matching package to restore this installation first.' }
        $upgrade=$true
        $priorHash=Read-Digest $receipt
        "Upgrade Digamma TV $priorVersion to 0.1.6. Keep the verified original Plex6 receiver backup."
    }
}
$plan=@()
foreach ($name in $order) {
    $target=$targets[$name]
    $current=Read-Digest $target
    $before=if ($name -eq $dll) { $beforeReceiver } else { '-' }
    $source=Join-Path $payload $name
    if (!$restore) { Assert-Digest $source $hashes[$name] }
    # Accept a mix of the old and new verified hashes if setup was interrupted.
    if ($current -ne $before -and (!$hasRecord -or $current -notin @($saved[$name],$hashes[$name]))) {
        throw "Unrecognized file or incomplete setup at $target. No files will be overwritten."
    }
    if ($restore) { $wanted=$before; $source=$original } else { $wanted=$hashes[$name] }
    if ($current -eq $wanted) { "Keep $name"; continue }
    if ($wanted -eq '-') { "Archive $target" }
    elseif ($current -eq '-') { "Add $target" }
    elseif ($restore) { "Restore the original Plex6 receiver at $target" }
    elseif ($upgrade) { "Archive the previous file and upgrade $target" }
    else { "Back up the Plex6 receiver and install the combined TV receiver at $target" }
    $plan+=[pscustomobject]@{Name=$name;Target=$target;Source=$source;Wanted=$wanted;Current=$current}
}
if ($Action -eq 'Check') { 'Check passed. No files changed.'; return }
if (!$restore -and !$plan.Count -and !$upgrade) { 'Digamma TV is already installed. No files changed.'; return }
if (!$PSCmdlet.ShouldProcess($runner, "$Action Digamma TV")) { return }

# Stage all replacements on the destination volume and publish the verified
# original before the first change. A partial install can be resumed or undone.
$tx=Join-Path $backups ($Action+'-'+[guid]::NewGuid().ToString('N'))
New-PlainDirectory $tx
foreach ($step in $plan) {
    if ($step.Wanted -eq '-') { continue }
    $stage=Join-Path $tx ($step.Name+'.new')
    Assert-Digest $step.Source $step.Wanted
    [IO.File]::Copy($step.Source,$stage,$false)
    [IO.File]::SetAttributes($stage,[IO.FileAttributes]::Normal)
    Assert-Digest $stage $step.Wanted
}
if ($upgrade) {
    $newReceipt=Join-Path $tx 'SHA256.new'
    $oldReceipt=Join-Path $tx "SHA256.$priorVersion.txt"
    [IO.File]::WriteAllLines($newReceipt,[string[]]@($names | ForEach-Object { $hashes[$_]+'  '+$_ }))
    $newHash=Read-Digest $newReceipt
} elseif (!$hasRecord) {
    $snapshot=Join-Path $tx 'snapshot'
    New-PlainDirectory $snapshot
    $copy=Join-Path $snapshot $dll
    Assert-Digest $targets[$dll] $beforeReceiver
    [IO.File]::Copy($targets[$dll],$copy,$false)
    Assert-Digest $copy $beforeReceiver
    $manifest=Join-Path $snapshot 'SHA256.txt'
    [IO.File]::WriteAllLines($manifest,[string[]]@($names | ForEach-Object { $hashes[$_]+'  '+$_ }))
    foreach ($f in $manifest,$copy) { [IO.File]::SetAttributes($f,[IO.FileAttributes]::ReadOnly) }
    [IO.Directory]::Move($snapshot,$record)
}
$completed=0
$replacedReceipt=$false
try {
    Confirm-Record $saved
    foreach ($step in $plan) {
        $stage=Join-Path $tx ($step.Name+'.new')
        $parked=Join-Path $tx ($step.Name+'.old')
        Assert-Closed
        Assert-Digest $step.Target $step.Current
        if ($step.Wanted -ne '-') { Assert-Digest $stage $step.Wanted }
        if ($step.Wanted -eq '-') { [IO.File]::Move($step.Target,$parked) }
        elseif ($step.Current -eq '-') { [IO.File]::Move($stage,$step.Target) }
        else { [IO.File]::Replace($stage,$step.Target,$parked) }
        $completed++
        Assert-Digest $step.Target $step.Wanted
        if ($step.Current -ne '-') { Assert-Digest $parked $step.Current }
    }
    Confirm-Record $saved
    foreach ($name in $names) {
        $expected=if (!$restore) { $hashes[$name] } elseif ($name -eq $dll) { $beforeReceiver } else { '-' }
        Assert-Digest $targets[$name] $expected
    }
    # Publish only after all three digests match. The original Plex6 DLL is
    # untouched. Use the matching Digamma TV restore script for this receipt.
    if ($upgrade) {
        Assert-Closed
        Assert-Digest $newReceipt $newHash
        Assert-Digest $receipt $priorHash
        [IO.File]::SetAttributes($receipt,[IO.FileAttributes]::Normal)
        try {
            [IO.File]::Replace($newReceipt,$receipt,$oldReceipt)
            $replacedReceipt=$true
        } finally { [IO.File]::SetAttributes($receipt,[IO.FileAttributes]::ReadOnly) }
        Assert-Digest $oldReceipt $priorHash
        Confirm-Record $hashes
    }
    if ($restore) { [IO.Directory]::Move($record,(Join-Path $tx 'previous')) }
} catch {
    $reason=$_.Exception.Message
    $issues=@()
    if ($replacedReceipt) {
        try {
            Assert-Digest $oldReceipt $priorHash
            Assert-Digest $receipt $newHash
            [IO.File]::SetAttributes($receipt,[IO.FileAttributes]::Normal)
            try { [IO.File]::Replace($oldReceipt,$receipt,$newReceipt) }
            finally { [IO.File]::SetAttributes($receipt,[IO.FileAttributes]::ReadOnly) }
            Confirm-Record $saved
        } catch { $issues+=$_.Exception.Message }
    }
    for ($i=$completed-1; $i -ge 0; $i--) {
        $step=$plan[$i]
        $parked=Join-Path $tx ($step.Name+'.old')
        $failed=Join-Path $tx ($step.Name+'.failed')
        try {
            Assert-PlainPath $tx
            Assert-Digest $step.Target $step.Wanted
            if ($step.Current -ne '-') { Assert-Digest $parked $step.Current }
            if ($step.Wanted -eq '-') { [IO.File]::Move($parked,$step.Target) }
            elseif ($step.Current -eq '-') { [IO.File]::Move($step.Target,$failed) }
            else { [IO.File]::Replace($parked,$step.Target,$failed) }
            Assert-Digest $step.Target $step.Current
        } catch { $issues+=$_.Exception.Message }
    }
    if ($issues.Count) { throw "Rollback incomplete. Keep $tx and $record. $reason $($issues -join ' ')" }
    if (!$hasRecord) { [IO.Directory]::Move($record,(Join-Path $tx 'rolled-back')) }
    throw "$Action failed. Reversed $completed changes. $reason"
}
if ($restore) { "Restored your previous Plex6 setup. Archived Digamma TV binaries under $tx" }
elseif ($upgrade) { "Digamma TV upgraded. Original Plex6 backup verified at $record. Previous files archived under $tx" }
else { "Digamma TV installed. Verified backup at $record" }
