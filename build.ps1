param(
    [ValidateSet('all','panel','panel-lcd','panel-flash','cv6')][string]$Target='all',
    [string]$CubeF4 = $env:STM32_CUBE_F4
)
$ErrorActionPreference = 'Stop'
if (-not $CubeF4) {
    $CubeF4 = Get-ChildItem -Path "$HOME\STM32Cube\Repository\STM32Cube_FW_F4_V*" -Directory |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $CubeF4) { throw "Specify -CubeF4 with the STM32CubeF4 package directory." }
$cmsis = (Resolve-Path -LiteralPath (Join-Path $CubeF4 'Drivers\CMSIS')).Path
$kernel = (Resolve-Path -LiteralPath (Join-Path $CubeF4 'Middlewares\Third_Party\FreeRTOS\Source')).Path
$port = "$kernel\portable\GCC\ARM_CM4F"
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force -Path build | Out-Null
    $flags = @('-mcpu=cortex-m4','-mthumb','-mfpu=fpv4-sp-d16','-mfloat-abi=hard',
        '-std=gnu11','-Os','-g','-Wall','-Wextra','-Werror','-ffreestanding','-nostartfiles',
        '-ffunction-sections','-fdata-sections','-DSTM32F412Rx',"-I$cmsis\Include",
        "-I$cmsis\Device\ST\STM32F4xx\Include","-I$kernel\include","-I$port",
        '-IConfig','-IBSP','-IApp','-IServices','-Wl,--gc-sections')
    $flags += Get-ChildItem Drivers -Directory | ForEach-Object { "-IDrivers/$($_.Name)" }
    $src = @(Get-ChildItem Core,App,BSP,Services,Drivers -Recurse -Filter *.c |
             ForEach-Object { $_.FullName.Substring($PSScriptRoot.Length+1) })
    $src += @("$kernel\tasks.c","$kernel\list.c","$kernel\queue.c","$port\port.c")
    $targets = if ($Target -eq 'all') { 'panel','panel-lcd','panel-flash','cv6' } else { $Target }
    foreach ($name in $targets) {
        $power = [int]($name -eq 'cv6')
        $lcd = [int]($name -eq 'panel-lcd')
        $link = if ($name -eq 'panel-flash') { '-TCore/flash.ld' } else { '-TCore/sram.ld' }
        # Link once without forced roots to detect accidental activation through
        # the vector table, task entry points, interrupt handlers or the panel.
        $retain = @()
        if ($name -eq 'panel-flash') {
            & arm-none-eabi-gcc @flags $link -DCV6=0 -DWITH_LCD=0 @src -o build/panel-reachable.elf
            if ($LASTEXITCODE) { throw "Reachability check failed to link" }
            $reachable = & arm-none-eabi-nm build/panel-reachable.elf
            if ($LASTEXITCODE -or ($reachable -match ' (MP2984_|INA236_|I2C|Power_|Telemetry_|power_task)')) {
                throw "Unexpected power path in panel startup or tasks"
            }
            # Force retention of dormant APIs without registering callbacks or tasks.
            $api = (Get-Content Config/flash_api.txt -Raw).Trim() -split '\s+'
            $retain = foreach ($symbol in $api) { "-Wl,--require-defined=$symbol" }
        }
        # The SRAM art test trades code size for scanline throughput.
        $optimization = if ($lcd) { '-O2' } else { '-Os' }
        & arm-none-eabi-gcc @flags $optimization $link "-DCV6=$power" "-DWITH_LCD=$lcd" @src @retain "-Wl,-Map=build/$name.map" -o "build/$name.elf"
        if ($LASTEXITCODE) { throw "Compilation failed for $name" }
        & arm-none-eabi-objcopy -O binary "build/$name.elf" "build/$name.bin"
        if ($LASTEXITCODE) { throw "Binary export failed." }
        & arm-none-eabi-size "build/$name.elf"
        if ($LASTEXITCODE) { throw "Size check failed." }
    }
} finally {
    Pop-Location
}
