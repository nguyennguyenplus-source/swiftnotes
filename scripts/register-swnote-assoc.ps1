param(
    [string]$ExePath = "",
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"

$progId = "SwiftNoteS.Document"
$extKey = "HKCU:\Software\Classes\.swnote"
$progKey = "HKCU:\Software\Classes\$progId"

function Notify-ShellAssocChanged {
    Add-Type -Namespace SwiftNoteShell -Name Native -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("shell32.dll")]
public static extern void SHChangeNotify(int wEventId, uint uFlags, System.IntPtr dwItem1, System.IntPtr dwItem2);
"@ -ErrorAction SilentlyContinue
    [SwiftNoteShell.Native]::SHChangeNotify(0x08000000, 0x0000, [IntPtr]::Zero, [IntPtr]::Zero)
}

if ($Uninstall) {
    if (Test-Path $extKey) { Remove-Item -Path $extKey -Recurse -Force }
    if (Test-Path $progKey) { Remove-Item -Path $progKey -Recurse -Force }
    Notify-ShellAssocChanged
    Write-Host "[OK] Removed .swnote file association for current user." -ForegroundColor Green
    exit 0
}

if ([string]::IsNullOrWhiteSpace($ExePath)) {
    $localExe = Join-Path $PSScriptRoot "SwiftNoteS.exe"
    $devExe = Join-Path (Split-Path -Parent $PSScriptRoot) "native\build-win\SwiftNoteS.exe"
    if (Test-Path $localExe) {
        $ExePath = $localExe
    } elseif (Test-Path $devExe) {
        $ExePath = $devExe
    } else {
        throw "SwiftNoteS.exe not found. Pass -ExePath <path-to-SwiftNoteS.exe>."
    }
}

$resolvedExe = (Resolve-Path $ExePath).Path

New-Item -Path $extKey -Force | Out-Null
Set-ItemProperty -Path $extKey -Name "(Default)" -Value $progId
Set-ItemProperty -Path $extKey -Name "Content Type" -Value "application/vnd.swiftnote.document"

New-Item -Path $progKey -Force | Out-Null
Set-ItemProperty -Path $progKey -Name "(Default)" -Value "Swift Note S Document"

New-Item -Path "$progKey\DefaultIcon" -Force | Out-Null
Set-ItemProperty -Path "$progKey\DefaultIcon" -Name "(Default)" -Value "`"$resolvedExe`",0"

New-Item -Path "$progKey\shell\open\command" -Force | Out-Null
Set-ItemProperty -Path "$progKey\shell\open\command" -Name "(Default)" -Value "`"$resolvedExe`" `"%1`""

Notify-ShellAssocChanged
Write-Host "[OK] Registered .swnote -> $resolvedExe (per-user HKCU, no admin required)." -ForegroundColor Green
