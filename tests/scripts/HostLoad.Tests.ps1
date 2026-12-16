# Contracts of scripts/lib/host_load.ps1: the speed percent the test runner hands to ctest, and the count of
# configured tests that decides whether a build has tests (PR #19 review, cubic, 2026-12-15).
BeforeAll {
    . (Join-Path $PSScriptRoot '..\..\scripts\lib\host_load.ps1')
    $speed = @{ ReferenceSeconds = 5.0; BatteryFloor = 2.5; Ceiling = 3.0 }
}

Describe 'ConvertTo-HostSpeedPercent' {
    It 'is 100 when the machine is as fast as the reference or faster' {
        ConvertTo-HostSpeedPercent @speed -BestSeconds 4.0 -OnBattery $false | Should -Be 100
    }
    It 'follows the measured ratio, rounded up' {
        ConvertTo-HostSpeedPercent @speed -BestSeconds 7.51 -OnBattery $false | Should -Be 151
    }
    It 'uses the battery floor when the probe was fast on battery' {
        ConvertTo-HostSpeedPercent @speed -BestSeconds 5.0 -OnBattery $true | Should -Be 250
    }
    It 'never passes the ceiling' {
        ConvertTo-HostSpeedPercent @speed -BestSeconds 50.0 -OnBattery $true | Should -Be 300
    }
}

Describe 'Get-ConfiguredTestCount' {
    It 'is 0 for a folder without CTest configuration' {
        Get-ConfiguredTestCount -BuildDir $TestDrive | Should -Be 0
    }
    It 'fails when ctest cannot list the tests' {
        Set-Content -LiteralPath (Join-Path $TestDrive 'DartConfiguration.tcl') -Value 'SourceDirectory: x'
        Mock ctest { $global:LASTEXITCODE = 8; 'CMake Error: listing failed' }
        { Get-ConfiguredTestCount -BuildDir $TestDrive } | Should -Throw '*ctest -N failed*'
    }
    It 'reads the count ctest prints' {
        Set-Content -LiteralPath (Join-Path $TestDrive 'DartConfiguration.tcl') -Value 'SourceDirectory: x'
        Mock ctest { $global:LASTEXITCODE = 0; 'Test #1: a'; 'Total Tests: 1' }
        Get-ConfiguredTestCount -BuildDir $TestDrive | Should -Be 1
    }
}
