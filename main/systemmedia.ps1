$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)

function Write-State($state) {
    $json = ConvertTo-Json -InputObject $state -Compress
    if ($json -ne $script:lastJson) {
        [Console]::WriteLine($json)
        $script:lastJson = $json
    }
}

function Stop-Cover {
    if ($script:coverOperation) {
        try { $script:coverOperation.Cancel() } catch {}
    }
    if ($script:coverReader) {
        try { $script:coverReader.Dispose() } catch {}
    }
    if ($script:coverStream) {
        try { $script:coverStream.Dispose() } catch {}
    }
    $script:coverOperation = $null
    $script:coverReader = $null
    $script:coverStream = $null
    $script:coverOpenTask = $null
    $script:coverLoadTask = $null
}

function Update-Cover($source, $song) {
    $key = ConvertTo-Json -InputObject @($source, [string]$song.Title, [string]$song.Artist, [string]$song.AlbumTitle) -Compress
    if ($key -cne $script:coverKey) {
        Stop-Cover
        $script:coverKey = $key
        $script:coverAttempted = $false
    }
    try {
        if (!$script:coverAttempted -and $song.Thumbnail) {
            $script:coverAttempted = $true
            if (!$script:streamTaskMethod) {
                $streamType = [Windows.Storage.Streams.IRandomAccessStreamWithContentType, Windows.Storage.Streams, ContentType=WindowsRuntime]
                $script:randomAccessType = [Windows.Storage.Streams.IRandomAccessStream, Windows.Storage.Streams, ContentType=WindowsRuntime]
                $script:dataReaderType = [Windows.Storage.Streams.DataReader, Windows.Storage.Streams, ContentType=WindowsRuntime]
                $script:streamTaskMethod = $asTask.MakeGenericMethod($streamType)
                $script:loadTaskMethod = $asTask.MakeGenericMethod([uint32])
            }
            $script:coverOperation = $song.Thumbnail.OpenReadAsync()
            $script:coverOpenTask = $script:streamTaskMethod.Invoke($null, @($script:coverOperation))
        }
        if ($script:coverOpenTask -and $script:coverOpenTask.IsCompleted) {
            $script:coverStream = $script:coverOpenTask.Result
            $script:coverOpenTask = $null
            $size = $script:randomAccessType.GetProperty('Size').GetValue($script:coverStream)
            if ($size -le 0 -or $size -gt 1048576) {
                Stop-Cover
                return
            }
            $inputStream = $script:randomAccessType.GetMethod('GetInputStreamAt').Invoke($script:coverStream, @([uint64]0))
            $script:coverReader = $script:dataReaderType::new($inputStream)
            $script:coverOperation = $script:coverReader.LoadAsync([uint32]$size)
            $script:coverLoadTask = $script:loadTaskMethod.Invoke($null, @($script:coverOperation))
        }
        if ($script:coverLoadTask -and $script:coverLoadTask.IsCompleted) {
            $count = $script:coverLoadTask.Result
            if ($count -gt 0 -and $count -le 1048576) {
                $bytes = [byte[]]::new($count)
                $script:coverReader.ReadBytes($bytes)
                $cover = @{
                    cover = [Convert]::ToBase64String($bytes); source = $source
                    title = [string]$song.Title; artist = [string]$song.Artist; album = [string]$song.AlbumTitle
                }
                [Console]::WriteLine((ConvertTo-Json -InputObject $cover -Compress))
            }
            Stop-Cover
        }
    } catch {
        Stop-Cover
    }
}

try {
    Add-Type -AssemblyName System.Runtime.WindowsRuntime
    $managerType = [Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager, Windows.Media.Control, ContentType=WindowsRuntime]
    $propertiesType = [Windows.Media.Control.GlobalSystemMediaTransportControlsSessionMediaProperties, Windows.Media.Control, ContentType=WindowsRuntime]
    $asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.IsGenericMethodDefinition -and
        $_.GetParameters().Length -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
    } | Select-Object -First 1
    $managerTask = $asTask.MakeGenericMethod($managerType).Invoke($null, @($managerType::RequestAsync()))
    if (!$managerTask.Wait(5000)) { throw 'Media session manager timed out' }
    $manager = $managerTask.Result
    $propertyTaskMethod = $asTask.MakeGenericMethod($propertiesType)
    Write-State @{ ready = $true }
} catch {
    $failure = $_.Exception.GetBaseException()
    Write-State @{ failed = $true; error = ('0x{0:X8}' -f $failure.HResult) }
    exit 1
}

while ($true) {
    $coverActive = $false
    try {
        $session = $manager.GetCurrentSession()
        if (!$session -or $session.GetPlaybackInfo().PlaybackStatus.ToString() -ne 'Playing' -or
            $session.SourceAppUserModelId -match '(?i)(^|[\\/])MusicPlayer\.exe$') {
            $playing = $manager.GetSessions() | Where-Object {
                $_.SourceAppUserModelId -notmatch '(?i)(^|[\\/])MusicPlayer\.exe$' -and
                $_.GetPlaybackInfo().PlaybackStatus.ToString() -eq 'Playing'
            } | Select-Object -First 1
            if ($playing) { $session = $playing }
        }

        if (!$session -or $session.SourceAppUserModelId -match '(?i)(^|[\\/])MusicPlayer\.exe$') {
            Write-State @{ ready = $true }
        } else {
            $playback = $session.GetPlaybackInfo()
            $status = $playback.PlaybackStatus.ToString()
            $task = $propertyTaskMethod.Invoke($null, @($session.TryGetMediaPropertiesAsync()))
            if (!$task.Wait(2500)) { throw 'Media properties timed out' }
            $song = $task.Result
            if (!$song -or !$song.Title -or $status -notin @('Playing', 'Paused')) {
                Write-State @{ ready = $true }
            } else {
                $timeline = $session.GetTimelineProperties()
                $duration = [long]($timeline.EndTime - $timeline.StartTime).TotalMilliseconds
                $position = [long]($timeline.Position - $timeline.StartTime).TotalMilliseconds
                $stamp = [long]$timeline.LastUpdatedTime.ToUnixTimeMilliseconds()
                $rate = 1.0
                if ($null -ne $playback.PlaybackRate -and $playback.PlaybackRate -gt 0) {
                    $rate = [double]$playback.PlaybackRate
                }
                Write-State @{
                    ready = $true; source = [string]$session.SourceAppUserModelId
                    title = [string]$song.Title; artist = [string]$song.Artist; album = [string]$song.AlbumTitle
                    status = $status.ToLowerInvariant(); position = $position; duration = $duration
                    stamp = $stamp; rate = $rate; hasTimeline = ($duration -gt 0 -or $position -gt 0)
                }
                $coverActive = $true
                Update-Cover ([string]$session.SourceAppUserModelId) $song
            }
        }
    } catch {
        Write-State @{ ready = $true; unavailable = $true }
    }
    if (!$coverActive -and $script:coverKey) {
        Stop-Cover
        $script:coverKey = $null
    }
    Start-Sleep -Milliseconds 650
}
