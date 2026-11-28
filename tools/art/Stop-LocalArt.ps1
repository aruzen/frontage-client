param([string]$InstallRoot = "$env:USERPROFILE/AI")
$ErrorActionPreference = 'Stop'
$pidFile = Join-Path $InstallRoot 'logs/comfy.pid'
if (-not (Test-Path -LiteralPath $pidFile)) { Write-Output 'ComfyUI is not running through this launcher.'; return }
$serverId = [int](Get-Content -Raw -LiteralPath $pidFile).Trim()
$processInfo = Get-CimInstance Win32_Process -Filter "ProcessId=$serverId"
if (-not $processInfo) { Write-Output 'ComfyUI has already stopped.'; return }
$expectedPython = [System.IO.Path]::GetFullPath((Join-Path $InstallRoot 'ComfyUI_windows_portable/python_embeded/python.exe'))
if ($processInfo.ExecutablePath -ne $expectedPython -or $processInfo.CommandLine -notmatch 'ComfyUI[/\\]main\.py') {
    throw 'The saved PID belongs to a different process; no process was stopped.'
}
$server = Get-Process -Id $serverId
Stop-Process -Id $serverId
if (-not $server.WaitForExit(10000)) { throw 'ComfyUI is still closing.' }
Remove-Item -LiteralPath $pidFile
Write-Output 'ComfyUI stopped.'
