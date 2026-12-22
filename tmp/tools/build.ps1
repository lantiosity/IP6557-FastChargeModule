param([switch]$Test, [switch]$Ruler)
$ErrorActionPreference = 'Stop'
$project = '01_IP6557-FastChargeModule_261222'

function Invoke-CompilerTool([string]$Name, [string[]]$Options) {
    & $Name @Options
    if ($LASTEXITCODE -ne 0) { throw "$Name failed ($LASTEXITCODE)" }
}

Push-Location (Join-Path $PSScriptRoot '../..')
try {
    New-Item -ItemType Directory -Force tmp/build,tmp/firmware | Out-Null
    $warnings = @('-std=c11','-Wall','-Wextra','-Werror','-ICore/Inc')
    if ($Test) {
        Invoke-CompilerTool gcc ($warnings + @('tmp/tests/test_meter.c','Core/Src/meter.c','Core/Src/energy.c','Core/Src/ui.c','-o','tmp/build/test_meter.exe'))
        Invoke-CompilerTool './tmp/build/test_meter.exe' @()
        Invoke-CompilerTool gcc ($warnings + @('tmp/tests/test_fan.c','Core/Src/fan_control.c','-o','tmp/build/test_fan.exe'))
        Invoke-CompilerTool './tmp/build/test_fan.exe' @()
        Invoke-CompilerTool gcc ($warnings + @('tmp/tests/test_response.c','Core/Src/meter.c','-o','tmp/build/test_response.exe'))
        $response = '4000 2000' | & './tmp/build/test_response.exe'
        if ($LASTEXITCODE -ne 0 -or $response -ne '4000 2000 5.0000 1.0000 5.0000') { throw "Unexpected response: $response" }
    }

    $variants = @('','_18mhz','_swap')
    if ($Ruler) { $variants = @('_ruler') }
    foreach ($variant in $variants) {
        $name = "$project$variant"
        $objects = @()
        $flags = $warnings + @('--target=arm-none-eabi','-mcpu=cortex-m3','-mthumb','-Oz','-g','-ffreestanding','-ffunction-sections','-fdata-sections')
        if ($variant -eq '_swap') { $flags += '-DLCD_SWAP=1' }
        if ($variant -eq '_18mhz') { $flags += '-DLCD_SPI_DIV=4' }
        if ($variant -eq '_ruler') { $flags += '-DLCD_RULER','-Itmp/tests' }
        # Keep the field-tested link order independent of host file sorting.
        foreach ($source in 'energy','fan_control','fan','i2c','lcd','main','meter','platform','ui') {
            $obj = "tmp/build/$name-$source.o"
            $options = $flags
            # Optimize the pixel loop for throughput. Preserve measured I2C timing.
            if ($source -eq 'ui') { $options += '-O2' }
            Invoke-CompilerTool clang ($options + @('-c',"Core/Src/$source.c",'-o',$obj))
            $objects += $obj
        }
        $elf = "tmp/build/$name.elf"
        Invoke-CompilerTool ld.lld (@('-T','LLVM/stm32.ld','--gc-sections',"-Map=tmp/build/$name.map",'-o',$elf) + $objects)
        Invoke-CompilerTool llvm-size @($elf)
        Invoke-CompilerTool llvm-objcopy @('-O','ihex',$elf,"tmp/firmware/$name.hex")
        Invoke-CompilerTool llvm-objcopy @('-O','binary',$elf,"tmp/firmware/$name.bin")
        $bytes = [IO.File]::ReadAllBytes((Resolve-Path "tmp/firmware/$name.bin"))
        $pc = [BitConverter]::ToUInt32($bytes,4)
        if ([BitConverter]::ToUInt32($bytes,0) -ne 0x20002800 -or ($pc -band 1) -ne 1 -or
            $pc -lt 0x08000001 -or $pc -ge (0x08000000 + $bytes.Length) -or $bytes.Length -gt 32768) {
            throw "Invalid image: $name"
        }
        Get-FileHash -Algorithm SHA256 -LiteralPath "tmp/firmware/$name.bin" | ForEach-Object { Write-Output "$name.bin  $($_.Hash)" }
    }
} finally {
    Pop-Location
}
