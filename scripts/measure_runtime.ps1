# SPDX-License-Identifier: GPLv3-or-later
# Sample a running TailSON instance without changing playback or collecting audio.
[CmdletBinding()]
param(
    [int]$ProcessId,
    [ValidateRange(1, 604800)][int]$DurationSeconds = 28800,
    [ValidateRange(1, 3600)][int]$IntervalSeconds = 30,
    [string]$OutputFile = (Join-Path (Get-Location) ("TailSON-runtime-{0}.csv" -f (Get-Date -Format "yyyyMMdd-HHmmss")))
)

$ErrorActionPreference = 'Stop'
if ($ProcessId) {
    $target = Get-Process -Id $ProcessId
} else {
    $instances = @(Get-Process -Name TailSON -ErrorAction SilentlyContinue)
    if ($instances.Count -ne 1) { throw 'Start one TailSON instance or specify -ProcessId.' }
    $target = $instances[0]
}
$timer = [Diagnostics.Stopwatch]::StartNew()
$previousCpu = $target.TotalProcessorTime.TotalSeconds
$previousTime = 0.0
$first = $true
$path = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile)
$stream = [IO.File]::Open($path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::Read)
try {
    $writer = [IO.StreamWriter]::new($stream)
    $writer.AutoFlush = $true
    $writer.WriteLine('seconds,cpu_percent_one_core,private_mib,working_set_mib,handles,threads')
    while (-not $target.HasExited) {
        $target.Refresh()
        $now = $timer.Elapsed.TotalSeconds
        $cpu = $target.TotalProcessorTime.TotalSeconds
        $load = if ($first) { '' } else {
            (100 * ($cpu - $previousCpu) / ($now - $previousTime)).ToString('F2', [Globalization.CultureInfo]::InvariantCulture)
        }
        $line = [string]::Format([Globalization.CultureInfo]::InvariantCulture,
            '{0:F2},{1},{2:F2},{3:F2},{4},{5}', [object[]]@($now, $load, ($target.PrivateMemorySize64 / 1MB),
            ($target.WorkingSet64 / 1MB), $target.HandleCount, $target.Threads.Count))
        $writer.WriteLine($line)
        $first = $false
        $previousCpu = $cpu
        $previousTime = $now
        if ($now -ge $DurationSeconds) { break }
        $delay = [Math]::Min([double]$IntervalSeconds, $DurationSeconds - $now)
        if ($target.WaitForExit([int][Math]::Ceiling(1000 * $delay))) { break }
    }
    if ($target.HasExited) { Write-Warning 'The monitored process exited before the requested duration.' }
    Write-Output $path
} finally {
    if ($writer) { $writer.Dispose() }
    $stream.Dispose()
    $target.Dispose()
}
