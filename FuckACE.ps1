if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $arguments = "& '" + $MyInvocation.MyCommand.Definition + "'"
    Start-Process pwsh -Verb RunAs -ArgumentList $arguments
    exit
}

Write-Output "将 ACE 运行在 Idle 优先级"

try {
    Get-Process -Name "SGuard64" | ForEach-Object { $_.PriorityClass = "Idle" }
    Get-Process -Name "SGuardSvc64" | ForEach-Object { $_.PriorityClass = "Idle" }
} catch {
    Write-Warning "无法设置 ACE 进程的优先级"
}

Write-Output "设置 ACE 进程的处理器亲和性"

try {
    $Process = Get-Process -Name "SGuard64"
    $Process.ProcessorAffinity = 1
    $Process = Get-Process -Name "SGuardSvc64"
    $Process.ProcessorAffinity = 1
} catch {
    Write-Warning "无法设置 ACE 进程的处理器亲和性"
}
