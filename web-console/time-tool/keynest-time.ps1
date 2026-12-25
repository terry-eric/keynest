# Sets the clock of a KeyNest keyboard whenever it is connected to this computer.
# It only talks to the keyboard over USB. Nothing is sent to the internet.
param([switch]$Install, [switch]$Remove, [switch]$Once)
$ErrorActionPreference = 'Stop'
$folder = Join-Path $env:LOCALAPPDATA 'KeyNest'
$script = Join-Path $folder 'keynest-time.ps1'
$link = Join-Path ([Environment]::GetFolderPath('Startup')) 'KeyNest 對時.lnk'
$engine = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
$source = 'KeyNestArrival'

function Find-Keyboard {
    Get-CimInstance Win32_PnPEntity -Filter "PNPClass='Ports' AND PNPDeviceID LIKE '%VID[_]303A&PID[_]4015%'" |
        ForEach-Object { if ($_.Name -match '\((COM\d+)\)') { $Matches[1] } }
}
# ok, busy (another program such as the website has the keyboard, and sets the time itself), old or silent.
function Send-Time([string]$port) {
    $serial = New-Object System.IO.Ports.SerialPort $port, 115200
    $serial.DtrEnable = $true; $serial.RtsEnable = $false
    $serial.ReadTimeout = 500; $serial.WriteTimeout = 2000; $serial.NewLine = "`n"
    try { $serial.Open() } catch { $serial.Dispose(); return 'busy' }
    try {
        Start-Sleep -Milliseconds 150
        $serial.DiscardInBuffer()
        $id = Get-Random -Minimum 1 -Maximum 2000000000
        # Seconds since 1970 in local time, because the keyboard has no time zones.
        $local = [long][Math]::Floor(([DateTime]::Now - [DateTime]'1970-01-01').TotalSeconds)
        $serial.Write("PCB2? {`"id`":$id,`"path`":`"/api/show/time`",`"body`":{`"local`":$local}}`n")
        $end = [DateTime]::UtcNow.AddSeconds(4)
        while ([DateTime]::UtcNow -lt $end) {
            try { $line = $serial.ReadLine() } catch [TimeoutException] { continue }
            if ($line.StartsWith('PCB2_RPC ') -and $line.Contains("`"id`":$id,")) { if ($line.Contains('"status":200')) { return 'ok' } else { return 'old' } }
        }
        return 'silent'
    } catch { return 'silent' } finally { try { $serial.Close() } catch { } }
}
function Sync-Keyboards {
    foreach ($port in @(Find-Keyboard)) { [pscustomobject]@{Port = $port; Result = Send-Time $port} }
}
function Save-Result($results) {
    if (Test-Path $folder) { $results | ForEach-Object { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $($_.Port) $($_.Result)" } | Set-Content (Join-Path $folder 'last.txt') -Encoding utf8 }
}
# At the start, after every new USB device, and twice a day.
function Watch-Keyboards([int]$settle = 6, [int]$again = 20, [int]$hours = 12, [int]$rounds = 0) {
    Register-CimIndicationEvent -Query 'SELECT * FROM Win32_DeviceChangeEvent WHERE EventType = 2' -SourceIdentifier $source
    try {
        for ($round = 1; ; $round++) {
            for ($try = 0; $try -lt 3; $try++) {
                # The website connects first when it is open. Then the port is busy and there is nothing to do.
                Start-Sleep -Seconds $(if ($try) { $again } else { $settle })
                Get-Event -SourceIdentifier $source -ErrorAction SilentlyContinue | Remove-Event
                $results = @(Sync-Keyboards)
                if ($results) { Save-Result $results; $results }
                if (-not ($results | Where-Object { $_.Result -in 'busy', 'silent' })) { break }
            }
            if ($rounds -and $round -ge $rounds) { return }
            Wait-Event -SourceIdentifier $source -Timeout ($hours * 3600) | Out-Null
        }
    } finally { Unregister-Event -SourceIdentifier $source -ErrorAction SilentlyContinue }
}
function Stop-Watcher {
    Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.ProcessId -ne $PID -and $_.CommandLine -and $_.CommandLine.Contains("`"$script`"") } |
        ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
}
function Show-Result($results) {
    if (-not $results) { '目前沒有接上 KeyNest 鍵盤，接上後就會自動對時。'; return }
    foreach ($r in $results) {
        switch ($r.Result) {
            'ok' { "$($r.Port)：鍵盤已對時。" }
            'busy' { "$($r.Port)：鍵盤正在被其他程式使用（例如 KeyNest 網頁），網頁會自己對時。" }
            'old' { "$($r.Port)：這把鍵盤的韌體還不能對時，請先更新韌體。" }
            default { "$($r.Port)：鍵盤沒有回應，請重新插一次。" }
        }
    }
}
if ($MyInvocation.InvocationName -eq '.') { return } # Loaded by a test.
if ($Install) {
    Stop-Watcher
    New-Item -ItemType Directory -Force $folder | Out-Null
    Copy-Item -LiteralPath $PSCommandPath -Destination $script -Force
    Unblock-File -LiteralPath $script
    $options = "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$script`""
    $shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
    $shortcut.TargetPath = $engine; $shortcut.Arguments = $options; $shortcut.WindowStyle = 7; $shortcut.WorkingDirectory = $folder
    $shortcut.Description = 'KeyNest 鍵盤接上時自動對時'; $shortcut.Save()
    Show-Result @(Sync-Keyboards)
    Start-Process $engine -ArgumentList $options -WindowStyle Hidden
    '安裝好了。以後開機會自動執行，鍵盤一接上就對時。要移除就點兩下「移除」。'
} elseif ($Remove) {
    Stop-Watcher
    Remove-Item -LiteralPath $link, $script, (Join-Path $folder 'last.txt') -Force -ErrorAction SilentlyContinue
    if ((Test-Path $folder) -and -not (Get-ChildItem -LiteralPath $folder -Force)) { Remove-Item -LiteralPath $folder }
    '已移除對時小工具。'
} elseif ($Once) {
    Show-Result @(Sync-Keyboards)
} else {
    $only = New-Object System.Threading.Mutex $false, 'Local\KeyNestTime'
    if (-not $only.WaitOne(0)) { return }
    Watch-Keyboards | Out-Null
}
