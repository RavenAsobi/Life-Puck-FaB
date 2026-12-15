param(
    [Parameter(Mandatory = $true)][string]$Port,
    [switch]$InstallArtwork
)
$ErrorActionPreference = 'Stop'
$taskPioRoot = if ($env:PLATFORMIO_CORE_DIR) { $env:PLATFORMIO_CORE_DIR } else { Join-Path $env:USERPROFILE '.platformio' }
$taskPython = Join-Path $taskPioRoot 'penv/Scripts/python.exe'
if (-not (Test-Path -LiteralPath $taskPython)) { throw 'PlatformIO Python was not found. Use the PlatformIO upload instructions in INSTALL.zh-CN.md.' }
$flashArguments = @('-m', 'esptool', '--chip', 'esp32s3', '--port', $Port, '--baud', '460800', 'write-flash', '--flash-size', '16MB')
foreach ($item in @(@('0x0', 'bootloader.bin'), @('0x8000', 'partitions.bin'), @('0xe000', 'boot_app0.bin'), @('0x10000', 'firmware.bin'))) {
    $filePath = Join-Path $PSScriptRoot $item[1]
    if (-not (Test-Path -LiteralPath $filePath)) { throw "Missing release file: $filePath" }
    $flashArguments += $item[0], $filePath
}
if ($InstallArtwork) {
    Write-Warning 'The artwork filesystem will be replaced, including any CSV records stored there. NVS match saves and settings are retained.'
    $flashArguments += '0xa10000', (Join-Path $PSScriptRoot 'littlefs.bin')
}
Write-Host 'Writing separate images; the NVS range 0x9000-0xdfff is not written.'
& $taskPython @flashArguments
if ($LASTEXITCODE -ne 0) { throw "Flashing failed with exit code $LASTEXITCODE" }
