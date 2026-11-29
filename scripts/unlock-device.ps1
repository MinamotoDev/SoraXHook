#requires -Version 5.1
<#
.SYNOPSIS
Sends a lock-screen password to a connected Android device without using the
device's soft keyboard.

.DESCRIPTION
The password is read with Read-Host -AsSecureString and passed to `adb shell`
over stdin. It is never written to disk, echoed, or placed in an adb command
line. The helper wakes the screen, opens the lock-screen bouncer, types the
password, and optionally presses Enter.

Requires adb in PATH. If more than one device is connected, pass -Serial.
Use -NoSubmit to type without pressing Enter.
#>
[CmdletBinding()]
param(
    [string]$Serial,
    [string]$Adb,
    [switch]$NoSubmit
)

$ErrorActionPreference = 'Stop'

if (-not $Adb) {
    $adbCommand = Get-Command adb -ErrorAction SilentlyContinue
    if (-not $adbCommand) {
        throw 'adb was not found. Add platform-tools to PATH or pass -Adb <path>.'
    }
    $Adb = $adbCommand.Source
}
if (-not (Test-Path -LiteralPath $Adb)) {
    throw "adb not found: $Adb"
}

if (-not $Serial) {
    $lines = @(& $Adb devices | Select-Object -Skip 1)
    $serials = @($lines | ForEach-Object {
            $parts = $_ -split "`t"
            if ($parts.Count -ge 2 -and $parts[1].Trim() -eq 'device') { $parts[0].Trim() }
        })
    if ($serials.Count -ne 1) {
        throw 'Connect exactly one authorized device or pass -Serial.'
    }
    $Serial = $serials[0]
}

$secure = Read-Host -AsSecureString 'Device password (hidden input)'
$bstr = [IntPtr]::Zero
try {
    $bstr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
    $plain = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($bstr)
    if ([string]::IsNullOrEmpty($plain)) { throw 'Password is empty' }

    # Android's input text uses %s for a literal space. The password itself is
    # sent over stdin, not as an adb command-line argument.
    $payload = $plain.Replace(' ', '%s')
    $remote = 'input keyevent 224; input keyevent 82; sleep 1; IFS= read -r p; p=$(printf ''%s'' "$p" | tr -d ''\r''); input text "$p"'
    if (-not $NoSubmit) { $remote += '; input keyevent 66' }
    $payload | & $Adb -s $Serial shell $remote
    if ($LASTEXITCODE -ne 0) { throw "adb exited with $LASTEXITCODE" }
    Write-Host 'ADB input sent.'
}
finally {
    if ($bstr -ne [IntPtr]::Zero) {
        [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($bstr) | Out-Null
    }
    $plain = $null
    $payload = $null
    Remove-Variable secure -ErrorAction SilentlyContinue
}
