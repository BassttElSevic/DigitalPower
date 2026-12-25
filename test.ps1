$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force -Path build | Out-Null
    $flags = @('-std=c11','-O2','-Wall','-Wextra','-Werror','-IApp','-IBSP','-IServices')
    $flags += Get-ChildItem Drivers -Directory | ForEach-Object { "-IDrivers/$($_.Name)" }
    $tests = [ordered]@{
        input = @('Drivers/Input/input.c')
        led = @('Drivers/LED/led.c','Drivers/LED/led_effect.c')
        panel = @('App/board_tests.c','App/orbit.c','Drivers/LED/led.c','Drivers/LED/led_effect.c')
        can = @('Drivers/CAN/can_codec.c')
        lcd = @('Drivers/LCD/lcd.c','Drivers/LCD/lcd_digit.c')
        ina = @('Drivers/INA236/ina236.c')
        power = @('Drivers/INA236/ina236.c','Drivers/MP2984/mp2984.c','Services/power.c')
    }
    foreach ($key in $tests.Keys) {
        $files = $tests[$key]
        & gcc @flags @files "Tests/test_$key.c" -o "build/test_$key.exe"
        if ($LASTEXITCODE) { throw "Compilation failed for $key" }
        & ".\build\test_$key.exe"
        if ($LASTEXITCODE) { throw "Test failed for $key" }
    }
    & ..\uart-hello\.venv\Scripts\python.exe panel.py check
    if ($LASTEXITCODE) { throw "Panel image test failed" }
} finally {
    Pop-Location
}
