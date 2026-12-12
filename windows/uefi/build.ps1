# SPDX-License-Identifier: GPL-2.0-only
param(
	[string]$Clang = 'clang',
	[string]$LldLink = 'lld-link',
	[string]$Python = 'python',
	[switch]$SkipFirmware
)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
	if ($Clang -eq 'clang' -and !(Get-Command clang -ErrorAction SilentlyContinue) -and
		(Test-Path -LiteralPath 'C:\Program Files\LLVM\bin\clang.exe')) {
		$Clang = 'C:\Program Files\LLVM\bin\clang.exe'
	}
	if ($LldLink -eq 'lld-link' -and !(Get-Command lld-link -ErrorAction SilentlyContinue) -and
		(Test-Path -LiteralPath 'C:\Program Files\LLVM\bin\lld-link.exe')) {
		$LldLink = 'C:\Program Files\LLVM\bin\lld-link.exe'
	}
	$root = Resolve-Path -LiteralPath "$PSScriptRoot\..\.."
	$out = "$PSScriptRoot\build"
	$firmwareOut = "$out\firmware"
	$usb = "$out\usb"
	$version = '610.43.03'
	$projectVersion = (Get-Content -Raw -LiteralPath "$root\VERSION").Trim()
	$versionDefine = "-DGU_VERSION=\`"$projectVersion\`""
	$firmwareFiles = @(
		'booter_load_ad102.bin', 'booter_load_ga100.bin', 'booter_load_ga102.bin',
		'booter_load_tu102.bin', 'falcon_loader.bin', 'gsp_boot_ad102.bin',
		'gsp_boot_desc_ad102.bin', 'gsp_boot_ga100.bin', 'gsp_boot_desc_ga100.bin',
		'gsp_boot_ga102.bin', 'gsp_boot_desc_ga102.bin', 'gsp_boot_tu102.bin',
		'gsp_boot_desc_tu102.bin', 'gsp_ga10x.bin', 'gsp_tu10x.bin', 'sec2_bl_tu102.bin'
	)
	New-Item -ItemType Directory -Force -Path $out | Out-Null

	if (!$SkipFirmware) {
		$missing = @($firmwareFiles | Where-Object { !(Test-Path -LiteralPath "$firmwareOut\$_") })
		if ($missing) {
			$inputs = "$out\cache\inputs"
			$sourceRoot = "$out\cache\source\NVIDIA-kernel-module-source-$version"
			$sourceTar = "$inputs\NVIDIA-kernel-module-source-$version.tar.xz"
			$installer = "$inputs\NVIDIA-Linux-x86_64-$version-no-compat32.run"
			New-Item -ItemType Directory -Force -Path $inputs, "$out\cache\source", $firmwareOut | Out-Null
			& $Python "$root\firmware\fetch_artifacts.py" $inputs
			if ($LASTEXITCODE) { throw 'firmware input download failed' }
			if (!(Test-Path -LiteralPath $sourceRoot)) {
				& $Python -c "import sys,tarfile; tarfile.open(sys.argv[1],'r:xz').extractall(sys.argv[2])" $sourceTar "$out\cache\source"
				if ($LASTEXITCODE) { throw 'NVIDIA source extraction failed' }
			}
			if (!(Get-Command zstd -ErrorAction SilentlyContinue)) {
				$chocoZstd = 'C:\ProgramData\chocolatey\bin'
				if (Test-Path -LiteralPath "$chocoZstd\zstd.exe") { $env:PATH = "$chocoZstd;$env:PATH" }
			}
			& $Python "$root\firmware\extract_gsp.py" $installer $firmwareOut
			if ($LASTEXITCODE) { throw 'GSP firmware extraction failed' }
			& $Python "$root\firmware\extract_boot_assets.py" $sourceRoot $firmwareOut
			if ($LASTEXITCODE) { throw 'boot firmware extraction failed' }
		}
		foreach ($file in $firmwareFiles) {
			$item = Get-Item -LiteralPath "$firmwareOut\$file" -ErrorAction SilentlyContinue
			if (!$item -or !$item.Length) { throw "missing firmware asset: $file" }
		}
	}

	$objects = @()
	$uefiSources = @('platform.c', 'compat.c', 'app.c')
	$coreSources = @(
		'firmware_610.c', 'unlock_610.c', 'falcon.c', 'gfw_eval.c', 'layout_610.c',
		'payload.c', 'prep_610.c', 'recipes.c', 'vbios_610.c'
	)
	foreach ($source in $uefiSources) {
		$object = "$out\$($source -replace '\.c$', '.obj')"
		& $Clang --target=x86_64-pc-windows-msvc -std=c11 -ffreestanding -fno-builtin `
			-fno-stack-protector -fno-stack-check -mno-red-zone -mno-stack-arg-probe `
			-fshort-wchar -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers `
			-Wno-unused-const-variable -D__KERNEL__ $versionDefine -I"$PSScriptRoot" `
			-I"$root\kernel\gpu_unlock" -c "$PSScriptRoot\$source" -o $object
		if ($LASTEXITCODE) { throw "compile failed: $source" }
		$objects += $object
	}
	foreach ($source in $coreSources) {
		$object = "$out\$($source -replace '\.c$', '.obj')"
		& $Clang --target=x86_64-pc-windows-msvc -std=c11 -ffreestanding -fno-builtin `
			-fno-stack-protector -fno-stack-check -mno-red-zone -mno-stack-arg-probe `
			-fshort-wchar -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers `
			-Wno-unused-const-variable -D__KERNEL__ $versionDefine -I"$PSScriptRoot" `
			-I"$root\kernel\gpu_unlock" -c "$root\kernel\gpu_unlock\$source" -o $object
		if ($LASTEXITCODE) { throw "compile failed: $source" }
		$objects += $object
	}
	& $LldLink /nologo /nodefaultlib /subsystem:efi_application /entry:efi_main `
		/machine:x64 /base:0 /dynamicbase /nxcompat /timestamp:0 /opt:ref /opt:icf `
		/map:"$out\gpu-unlock.map" /out:"$out\gpu-unlock.efi" @objects
	if ($LASTEXITCODE) { throw 'EFI link failed' }

	$bytes = [System.IO.File]::ReadAllBytes("$out\gpu-unlock.efi")
	$pe = [BitConverter]::ToInt32($bytes, 0x3c)
	$machine = [BitConverter]::ToUInt16($bytes, $pe + 4)
	$subsystem = [BitConverter]::ToUInt16($bytes, $pe + 0x5c)
	if ($bytes[0] -ne 0x4d -or $bytes[1] -ne 0x5a -or $bytes[$pe] -ne 0x50 -or
		$bytes[$pe + 1] -ne 0x45 -or $machine -ne 0x8664 -or $subsystem -ne 10) {
		throw 'PE/UEFI image verification failed'
	}

	Remove-Item -Recurse -Force -LiteralPath $usb -ErrorAction SilentlyContinue
	New-Item -ItemType Directory -Force -Path "$usb\EFI\BOOT", "$usb\GPU-UNLOCK\$version" | Out-Null
	Copy-Item -LiteralPath "$out\gpu-unlock.efi" -Destination "$usb\EFI\BOOT\BOOTX64.EFI"
	Copy-Item -LiteralPath "$out\gpu-unlock.efi" -Destination "$usb\GPU-UNLOCK\gpu-unlock.efi"
	if (!$SkipFirmware) {
		foreach ($file in $firmwareFiles) {
			Copy-Item -LiteralPath "$firmwareOut\$file" -Destination "$usb\GPU-UNLOCK\$version\$file"
		}
		Copy-Item -LiteralPath "$firmwareOut\NVIDIA-LICENSE" -Destination "$usb\GPU-UNLOCK\$version\NVIDIA-LICENSE" -ErrorAction SilentlyContinue
		Copy-Item -LiteralPath "$root\firmware\NOTICE.md" -Destination "$usb\GPU-UNLOCK\$version\NOTICE.md"
	}
	@'
# gpu-unlock target list. This file intentionally selects nothing.
# Replace this line with "all" (without quotes) to select every supported NVIDIA GPU,
# or use one PCI address per line, for example: 0000:01:00.0
'@ | Set-Content -Encoding ASCII -LiteralPath "$usb\GPU-UNLOCK\TARGETS.TXT"
	$zip = "$out\gpu-unlock-uefi-usb.zip"
	Remove-Item -Force -LiteralPath $zip -ErrorAction SilentlyContinue
	Compress-Archive -Path "$usb\*" -DestinationPath $zip -CompressionLevel Optimal
	[ordered]@{
		BuiltUtc = [DateTime]::UtcNow.ToString('o')
		Image = 'gpu-unlock.efi'
		ImageSha256 = (Get-FileHash -LiteralPath "$out\gpu-unlock.efi" -Algorithm SHA256).Hash
		UsbTree = $usb
		UsbZip = $zip
		UsbZipSha256 = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
		FirmwareIncluded = [bool]$SkipFirmware -eq $false
		HardwareTested = $false
	} | ConvertTo-Json | Set-Content -Encoding UTF8 -LiteralPath "$out\build-manifest.json"
	Write-Host "Built $out\gpu-unlock.efi, staged $usb, and wrote $zip"
} finally {
	Pop-Location
}
