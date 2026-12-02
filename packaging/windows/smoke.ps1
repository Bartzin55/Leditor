param([ValidateSet('user','machine')][string]$Scope)
$ErrorActionPreference = 'Stop'
$msi = (Resolve-Path Leditor-x64.msi).Path
$property = if ($Scope -eq 'user') { 'MSIINSTALLPERUSER=1' } else { 'MSIINSTALLPERUSER=""' }
$base = if ($Scope -eq 'user') { "$env:LOCALAPPDATA\Programs" } else { $env:ProgramFiles }
$exe = Join-Path $base 'Leditor Desktop\bin\leditor.exe'
function Invoke-Installer($arguments) {
    $p = Start-Process msiexec.exe -ArgumentList $arguments -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "msiexec returned $($p.ExitCode)" }
}
Invoke-Installer "/i `"$msi`" /qn /norestart ALLUSERS=2 $property /L*v install.log"
try {
    $app = Start-Process $exe -PassThru
    try {
        $limit = (Get-Date).AddSeconds(45)
        do {
            Start-Sleep -Milliseconds 300
            $app.Refresh()
            if ($app.HasExited) { throw "Leditor exited with $($app.ExitCode)" }
        } until ($app.MainWindowHandle -ne 0 -or (Get-Date) -ge $limit)
        if ($app.MainWindowHandle -eq 0) { throw 'Leditor did not open a window' }
    } finally { if (!$app.HasExited) { $app.Kill(); $app.WaitForExit() } }
} finally { Invoke-Installer "/x `"$msi`" /qn /norestart /L*v uninstall.log" }
if (Test-Path $exe) { throw 'Uninstallation left the executable behind' }
