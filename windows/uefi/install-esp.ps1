# SPDX-License-Identifier: GPL-2.0-only
[CmdletBinding()]
param(
	[string]$BuildDir,
	[string]$DriveLetter,
	[switch]$BootFirst,
	[switch]$Uninstall
)

$ErrorActionPreference = 'Stop'
if (!$BuildDir) { $BuildDir = Join-Path $PSScriptRoot 'build' }

function Test-Administrator {
	$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
	$principal = [Security.Principal.WindowsPrincipal]$identity
	return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Get-FreeDriveLetter {
	$used = @(Get-PSDrive -PSProvider FileSystem | ForEach-Object { $_.Name.ToUpperInvariant() })
	foreach ($number in 90..69) {
		$letter = [char]$number
		if ($used -notcontains ([string]$letter)) { return [string]$letter }
	}
	throw 'no free drive letter found for the EFI System Partition'
}

function Invoke-Bcdedit {
	param([string[]]$Arguments)
	$output = & bcdedit.exe @Arguments 2>&1
	if ($LASTEXITCODE) {
		throw "bcdedit $($Arguments -join ' ') failed: $($output -join ' ')"
	}
	return $output
}

function Find-GpuBootEntry {
	$output = & bcdedit.exe /enum firmware 2>$null
	if ($LASTEXITCODE) { return $null }
	$text = $output -join "`n"
	foreach ($block in ($text -split "`n\s*`n")) {
		$description = [regex]::Match($block, 'description\s+gpu-unlock UEFI', 'IgnoreCase')
		$identifier = [regex]::Match($block, 'identifier\s+(\{[0-9a-fA-F-]{36}\})', 'IgnoreCase')
		if ($description.Success -and $identifier.Success) { return $identifier.Groups[1].Value }
	}
	return $null
}

function Remove-GpuBootEntry {
	param([string]$Guid)
	try {
		Invoke-Bcdedit -Arguments @('/set', '{fwbootmgr}', 'displayorder', $Guid, '/remove') | Out-Null
	} catch {
		Write-Warning "could not remove $Guid from the firmware boot order: $($_.Exception.Message)"
	}
	try {
		Invoke-Bcdedit -Arguments @('/delete', $Guid) | Out-Null
	} catch {
		Write-Warning "could not delete firmware boot entry ${Guid}: $($_.Exception.Message)"
	}
}

if (!(Test-Administrator)) {
	throw 'run this script from an elevated administrator PowerShell'
}

if ($DriveLetter) {
	$DriveLetter = $DriveLetter.TrimEnd(':').ToUpperInvariant()
	if ($DriveLetter -notmatch '^[A-Z]$') { throw 'DriveLetter must be a single letter' }
	if (Get-PSDrive -Name $DriveLetter -ErrorAction SilentlyContinue) { throw "drive letter $DriveLetter is already in use" }
} else {
	$DriveLetter = Get-FreeDriveLetter
}

$mounted = $false
try {
	mountvol "$($DriveLetter):" /S | Out-Null
	if ($LASTEXITCODE) { throw "could not mount the EFI System Partition as $DriveLetter`:" }
	$mounted = $true
	$espRoot = "$($DriveLetter):\"
	if (!(Test-Path -LiteralPath "$espRoot\EFI\Microsoft\Boot\bootmgfw.efi")) {
		throw "the mounted system partition does not contain EFI\Microsoft\Boot\bootmgfw.efi"
	}

	$backupDir = Join-Path $BuildDir 'esp-backups'
	New-Item -ItemType Directory -Force -Path $backupDir | Out-Null
	$backupPath = Join-Path $backupDir ("bcd-backup-{0:yyyyMMdd-HHmmss}.bcd" -f [DateTime]::UtcNow)
	Invoke-Bcdedit -Arguments @('/export', $backupPath) | Out-Null

	$gpuRoot = Join-Path $espRoot 'GPU-UNLOCK'
	$efiRoot = Join-Path $espRoot 'EFI\GPU-UNLOCK'
	$statePath = Join-Path $gpuRoot 'install-state.json'

	if ($Uninstall) {
		$guid = $null
		if (Test-Path -LiteralPath $statePath) {
			try { $guid = (Get-Content -Raw -LiteralPath $statePath | ConvertFrom-Json).BcdEditGuid } catch {}
		}
		if (!$guid) { $guid = Find-GpuBootEntry }
		if ($guid) { Remove-GpuBootEntry -Guid $guid } else { Write-Warning 'no gpu-unlock UEFI boot entry found' }
		Remove-Item -Recurse -Force -LiteralPath $gpuRoot -ErrorAction SilentlyContinue
		Remove-Item -Recurse -Force -LiteralPath $efiRoot -ErrorAction SilentlyContinue
		Write-Host "Removed gpu-unlock UEFI files and boot entry. BCD backup: $backupPath"
		return
	}

	$sourceEfi = Join-Path $BuildDir 'gpu-unlock.efi'
	$sourceGpu = Join-Path $BuildDir 'usb\GPU-UNLOCK'
	if (!(Test-Path -LiteralPath $sourceEfi) -or !(Test-Path -LiteralPath $sourceGpu)) {
		throw "build output missing; run windows\uefi\build.ps1 first"
	}

	$targetsBytes = $null
	$targetsPath = Join-Path $gpuRoot 'TARGETS.TXT'
	if (Test-Path -LiteralPath $targetsPath) {
		$targetsBytes = [System.IO.File]::ReadAllBytes($targetsPath)
	}

	$requiredBytes = (Get-Item -LiteralPath $sourceEfi).Length + 5MB
	$requiredBytes += (Get-ChildItem -Recurse -File -LiteralPath $sourceGpu | Measure-Object Length -Sum).Sum
	$replacedBytes = 0
	foreach ($path in $gpuRoot, $efiRoot) {
		if (Test-Path -LiteralPath $path) {
			$replacedBytes += (Get-ChildItem -Recurse -File -Force -LiteralPath $path | Measure-Object Length -Sum).Sum
		}
	}
	$freeBytes = (Get-PSDrive -Name $DriveLetter).Free + $replacedBytes
	if ($freeBytes -lt $requiredBytes) {
		throw ("the EFI System Partition has {0:N0} MiB usable for gpu-unlock, but {1:N0} MiB is required; use a USB stick or a larger FAT32 partition" -f ($freeBytes / 1MB), ($requiredBytes / 1MB))
	}

	Remove-Item -Recurse -Force -LiteralPath $gpuRoot -ErrorAction SilentlyContinue
	Copy-Item -Recurse -Force -LiteralPath $sourceGpu -Destination $espRoot
	New-Item -ItemType Directory -Force -Path $efiRoot | Out-Null
	Copy-Item -Force -LiteralPath $sourceEfi -Destination (Join-Path $efiRoot 'gpu-unlock.efi')
	if ($targetsBytes) {
		[System.IO.File]::WriteAllBytes($targetsPath, $targetsBytes)
	}

	$guid = Find-GpuBootEntry
	if (!$guid) {
		$copyOutput = Invoke-Bcdedit -Arguments @('/copy', '{bootmgr}', '/d', 'gpu-unlock UEFI')
		$match = [regex]::Match(($copyOutput -join "`n"), '\{[0-9a-fA-F-]{36}\}')
		if (!$match.Success) { throw 'could not parse the new firmware boot entry GUID' }
		$guid = $match.Value
	}

	foreach ($value in 'locale', 'inherit', 'default', 'resumeobject', 'displayorder', 'toolsdisplayorder', 'timeout', 'bootshutdowndisabled', 'displaybootmenu') {
		& bcdedit.exe /deletevalue $guid $value 2>$null | Out-Null
	}
	Invoke-Bcdedit -Arguments @('/set', $guid, 'device', "partition=$($DriveLetter):") | Out-Null
	Invoke-Bcdedit -Arguments @('/set', $guid, 'path', '\EFI\GPU-UNLOCK\gpu-unlock.efi') | Out-Null
	try {
		Invoke-Bcdedit -Arguments @('/set', '{fwbootmgr}', 'displayorder', $guid, '/remove') | Out-Null
	} catch {}
	if ($BootFirst) {
		Invoke-Bcdedit -Arguments @('/set', '{fwbootmgr}', 'displayorder', $guid, '/addfirst') | Out-Null
	} else {
		Invoke-Bcdedit -Arguments @('/set', '{fwbootmgr}', 'displayorder', $guid, '/addlast') | Out-Null
	}

	[ordered]@{
		BcdEditGuid = $guid
		InstalledUtc = [DateTime]::UtcNow.ToString('o')
		BootFirst = [bool]$BootFirst
		EfiPath = '\EFI\GPU-UNLOCK\gpu-unlock.efi'
	} | ConvertTo-Json | Set-Content -Encoding UTF8 -LiteralPath $statePath

	$position = if ($BootFirst) { 'first' } else { 'after the existing entries' }
	Write-Host "Installed gpu-unlock UEFI on the EFI System Partition. Boot entry: $guid"
	Write-Host "The firmware boot order places it $position. BCD backup: $backupPath"
	Write-Host 'Review the firmware boot menu and BitLocker recovery key before rebooting.'
} finally {
	if ($mounted) {
		mountvol "$($DriveLetter):" /D | Out-Null
	}
}
