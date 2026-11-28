param(
    [string]$InstallRoot = "$env:USERPROFILE/AI",
    [int]$Port = 8188
)
$ErrorActionPreference = 'Stop'
$portableRoot = Join-Path $InstallRoot 'ComfyUI_windows_portable'
$pythonPath = Join-Path $portableRoot 'python_embeded/python.exe'
if (-not (Test-Path -LiteralPath $pythonPath)) {
    throw 'ComfyUI portable is not installed. Run tools/art/setup_local_art.py first.'
}
try {
    $running = Invoke-RestMethod -Uri "http://127.0.0.1:$Port/system_stats" -TimeoutSec 2
    if ($running.system.comfyui_version) {
        Write-Output "ComfyUI is already running: http://127.0.0.1:$Port"
        return
    }
} catch {}
$logRoot = Join-Path $InstallRoot 'logs'
New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
$server = Start-Process -FilePath $pythonPath -WorkingDirectory $portableRoot -WindowStyle Hidden -ArgumentList @(
    '-s', 'ComfyUI/main.py', '--windows-standalone-build',
    '--listen', '127.0.0.1', '--port', "$Port", '--disable-auto-launch',
    '--offline', '--disable-all-custom-nodes'
) -RedirectStandardOutput (Join-Path $logRoot 'comfy.stdout.log') -RedirectStandardError (Join-Path $logRoot 'comfy.stderr.log') -PassThru
Set-Content -LiteralPath (Join-Path $logRoot 'comfy.pid') -Value $server.Id
Write-Output "ComfyUI starting, PID $($server.Id): http://127.0.0.1:$Port"
Write-Output "Logs: $logRoot"
$startupDeadline = (Get-Date).AddSeconds(150)
while ((Get-Date) -lt $startupDeadline) {
    $server.Refresh()
    if ($server.HasExited) { throw "ComfyUI exited during startup. Check $logRoot/comfy.stderr.log" }
    try {
        $ready = Invoke-RestMethod -Uri "http://127.0.0.1:$Port/system_stats" -TimeoutSec 2
        if ($ready.system.comfyui_version) {
            Write-Output "ComfyUI ready: http://127.0.0.1:$Port"
            return
        }
    } catch {}
    Start-Sleep -Seconds 2
}
throw "ComfyUI startup is still pending. Check $logRoot/comfy.stderr.log"
