function Import-SprintLinks([string]$Path) {
    $fields = 'UpMinMs','UpMaxMs','UpLossPct','DownMinMs','DownMaxMs','DownLossPct'
    $rows = @(Import-Csv -LiteralPath $Path)
    if (-not $rows.Count) { throw "Empty link profiles: $Path" }
    foreach ($group in ($rows | Group-Object Profile)) {
        if ($group.Name -notmatch '^[a-zA-Z0-9_-]{1,32}$' -or $group.Count -ne 2) {
            throw 'Each profile needs a unique filename-safe name and exactly two participant rows.'
        }
        $links = @{}
        foreach ($row in $group.Group) {
            if ($row.Participant -cnotin 'owner','observer' -or $links.ContainsKey($row.Participant)) {
                throw "Profile $($group.Name) must have one owner and one observer."
            }
            $settings = @{}
            foreach ($field in $fields) {
                $value = 0
                $limit = if ($field.EndsWith('Pct')) { 100 } else { 1000 }
                if (-not [int]::TryParse($row.$field, [ref]$value) -or $value -lt 0 -or $value -gt $limit) {
                    throw "Invalid $field in $($group.Name)/$($row.Participant). Allowed range: 0-$limit."
                }
                $settings[$field] = $value
            }
            if ($settings.UpMinMs -gt $settings.UpMaxMs -or $settings.DownMinMs -gt $settings.DownMaxMs) {
                throw "A minimum delay exceeds its maximum in $($group.Name)/$($row.Participant)."
            }
            $links[$row.Participant] = $settings
        }
        [pscustomobject]@{ Name = $group.Name; Owner = $links.owner; Observer = $links.observer }
    }
}

function Start-SprintPacketCapture([string]$Tshark, [string]$CaptureInterface, [int]$Port, [string]$Trial) {
    $filter = "ip and udp and host 127.0.0.1 and port $Port"
    $pcap = Join-Path $Trial 'traffic.pcapng'
    Start-Process -FilePath $Tshark -PassThru -WindowStyle Hidden -RedirectStandardError (Join-Path $Trial 'capture.log') `
        -ArgumentList @('-n', '-i', ('"' + $CaptureInterface + '"'), '-f', ('"' + $filter + '"'),
            '-a', 'duration:80', '-w', ('"' + $pcap + '"'))
}

function Export-SprintPacketRates([string]$Tshark, [string]$Trial, [int]$Port) {
    $manifest = Get-Content -Raw -LiteralPath (Join-Path $Trial 'manifest.json') | ConvertFrom-Json
    $server = $manifest.ServerEndpoint
    $duration = $server.WindowEndUnix - $server.WindowStartUnix
    if ($duration -le 0) { throw 'The server packet window is invalid.' }
    $peerByPort = @{}
    foreach ($pair in @(@('owner', $server.RemoteAddress), @('observer', $server.ObserverRemoteAddress))) {
        if ($pair[1] -notmatch '^127\.0\.0\.1:(\d+)$' -or [int]$Matches[1] -eq $Port -or $peerByPort.ContainsKey([int]$Matches[1])) {
            throw "Cannot uniquely identify the $($pair[0]) loopback UDP flow: $($pair[1])"
        }
        $peerByPort[[int]$Matches[1]] = $pair[0]
    }
    $tsv = Join-Path $Trial 'packets.tsv'
    & $Tshark -n -r (Join-Path $Trial 'traffic.pcapng') -T fields -E 'header=y' -E 'occurrence=f' `
        -e frame.time_epoch -e udp.srcport -e udp.dstport -e ip.len -e ip.hdr_len -e udp.length > $tsv
    if ($LASTEXITCODE -ne 0) { throw 'TShark failed to read traffic.pcapng.' }

    $flows = @{}
    $numberFormat = [Globalization.CultureInfo]::InvariantCulture
    foreach ($packet in (Import-Csv -LiteralPath $tsv -Delimiter "`t")) {
        $time = [double]::Parse($packet.'frame.time_epoch', $numberFormat)
        if ($time -lt $server.WindowStartUnix -or $time -ge $server.WindowEndUnix) { continue }
        $sourcePort = [int]$packet.'udp.srcport'
        $destPort = [int]$packet.'udp.dstport'
        $direction = if ($sourcePort -eq $Port) { 'ServerToClient' } else { 'ClientToServer' }
        $peerPort = if ($sourcePort -eq $Port) { $destPort } else { $sourcePort }
        if (-not $peerByPort.ContainsKey($peerPort)) { throw "Unassigned UDP peer $peerPort during measurement." }
        $ipBytes = [int]$packet.'ip.len'
        $udpBytes = [int]$packet.'udp.length'
        $ipHeader = [int]$packet.'ip.hdr_len'
        if ($udpBytes -lt 8 -or $ipBytes -ne $udpBytes + $ipHeader) { throw 'Unexpected IPv4/UDP length or fragmentation.' }
        $key = "$($peerByPort[$peerPort])/$direction"
        if (-not $flows.ContainsKey($key)) { $flows[$key] = @{ Packets = 0; IpBytes = 0L; UdpPayload = 0L; IpUdpHeaders = 0L } }
        $flow = $flows[$key]
        ++$flow.Packets
        $flow.IpBytes += $ipBytes
        $flow.UdpPayload += $udpBytes - 8
        $flow.IpUdpHeaders += $ipHeader + 8
    }
    if ($flows.Count -ne 4) { throw "Expected four active flows in the loopback capture, found $($flows.Count)." }
    $flows.GetEnumerator() | Sort-Object Name | ForEach-Object {
        $role, $direction = $_.Key.Split('/')
        [pscustomobject]@{ Participant = $role; Direction = $direction; Seconds = $duration; Packets = $_.Value.Packets
            IpBytes = $_.Value.IpBytes; UdpPayloadBytes = $_.Value.UdpPayload; IpUdpHeaderBytes = $_.Value.IpUdpHeaders
            IpBytesPerSec = $_.Value.IpBytes / $duration; PacketsPerSec = $_.Value.Packets / $duration
            MeanIpBytesPerPacket = $_.Value.IpBytes / $_.Value.Packets }
    } | Export-Csv -NoTypeInformation -LiteralPath (Join-Path $Trial 'packet_rates.csv')
}

function Get-SprintP95([double[]]$Values) {
    if ($Values.Count) { ($Values | Sort-Object)[[int][Math]::Ceiling(.95 * $Values.Count) - 1] }
}

function Export-SprintPackagedComparison([string]$Batch, [switch]$Prevention) {
    $attempts = @(Import-Csv -LiteralPath (Join-Path $Batch 'attempts.csv'))
    $metrics = @(foreach ($attempt in ($attempts | Where-Object Outcome -eq 'Completed')) {
        $trial = $attempt.Path
        $manifest = Get-Content -Raw -LiteralPath (Join-Path $trial 'manifest.json') | ConvertFrom-Json
        $rates = Import-Csv -LiteralPath (Join-Path $trial 'packet_rates.csv')
        $movement = Import-Csv -LiteralPath (Join-Path $trial 'move_timeline.csv') | Where-Object InCostWindow -eq '1'
        $checks = @($movement | Where-Object CheckRawRow)
        $matched = @($checks | Where-Object { $_.OwnerRawRow -and $_.ServerRawRow })
        $correctionRows = @(Import-Csv -LiteralPath (Join-Path $trial 'correction_episodes.csv'))
        $corrections = @($correctionRows | Where-Object InCostWindow -eq '1')
        $inputs = @(Import-Csv -LiteralPath (Join-Path $trial 'input_windows.csv') | Where-Object PlannedPressRow)
        $serverEndpoint = $manifest.ServerEndpoint
        $serverSeconds = $serverEndpoint.WindowEnd - $serverEndpoint.WindowStart
        $queued = @(Import-Csv -LiteralPath (Join-Path $trial 'server/events.csv') | Where-Object {
            $_.Event -eq 'ServerResponseQueued' -and [double]$_.PlatformSeconds -ge $serverEndpoint.WindowStart -and
                [double]$_.PlatformSeconds -lt $serverEndpoint.WindowEnd
        })
        $ownerEndpoint = $manifest.OwnerEndpoint
        $observation = $manifest.ObserverEndpoint
        $remote = @(Import-Csv -LiteralPath (Join-Path $trial 'observer/events.csv') | Where-Object {
            [double]$_.PlatformSeconds -ge $observation.WindowStart -and [double]$_.PlatformSeconds -lt $observation.WindowEnd
        })
        $updates = @($remote | Where-Object Event -eq 'RemoteMovement')
        $updateGaps = @(for ($i = 1; $i -lt $updates.Count; ++$i) {
            1000.0 * ([double]$updates[$i].PlatformSeconds - [double]$updates[$i - 1].PlatformSeconds)
        })
        $complete = $matched.Count -gt 0 -and $inputs.Count -gt 0
        $contextKey = ''
        $actualTransitions = $null
        $plannedTransitions = $null
        $recordedTransitions = $null
        $incompleteReason = ''
        $tailCorrections = $null
        $linkedReconciliation = @($corrections | Where-Object ReconciliationCm)
        $thresholdCount = @($checks | Where-Object PositionThresholdExceeded -eq '1').Count
        $positionErrors = @($checks | Where-Object PositionErrorCm | ForEach-Object PositionErrorCm)
        $errorCount = @($checks | Where-Object CheckReturnedError -eq '1').Count
        $matchedCount = $matched.Count
        $capMismatchCount = @($matched | Where-Object CapMismatch -eq '1').Count
        $checksCount = $checks.Count
        if ($Prevention) {
            $diagnostics = @(Import-Csv -LiteralPath (Join-Path $trial 'prevention_checks.csv'))
            $checksCount = $diagnostics.Count
            $matchedCount = @($diagnostics | Where-Object { $_.OwnerRawRow -and $_.ServerRawRow }).Count
            $thresholdCount = @($diagnostics | Where-Object Exceeded -eq 'True').Count
            $errorCount = @($diagnostics | Where-Object CheckReturnedError -eq '1').Count
            $capMismatchCount = @($diagnostics | Where-Object CapMismatch -eq '1').Count
            $positionErrors = @($diagnostics | ForEach-Object PositionErrorCm)
            $coverage = Get-SprintPreventionCoverage $trial $manifest
            $contextKey = $coverage.ContextKey
            $actualTransitions = $coverage.ActualTransitions
            $plannedTransitions = $manifest.PlannedTransitions
            $recordedTransitions = $coverage.RecordedTransitions
            $tailCorrections = $coverage.TailCorrections
            $incompleteReason = $coverage.IncompleteReason
            $complete = $matchedCount -gt 0 -and $updates.Count -gt 0 -and -not $incompleteReason
            if (-not $complete -and -not $incompleteReason) { $incompleteReason = 'Missing matched checks or observer updates' }
        }
        foreach ($role in 'owner','server','observer') {
            if ((Get-Content -Raw -LiteralPath (Join-Path $trial "$role/profile_dropped.txt")).Trim() -ne '0') {
                $complete = $false
                $incompleteReason = "$incompleteReason Dropped $role profile records".Trim()
            }
        }
        $ownerUp = $rates | Where-Object { $_.Participant -eq 'owner' -and $_.Direction -eq 'ClientToServer' }
        $ownerDown = $rates | Where-Object { $_.Participant -eq 'owner' -and $_.Direction -eq 'ServerToClient' }
        $observerUp = $rates | Where-Object { $_.Participant -eq 'observer' -and $_.Direction -eq 'ClientToServer' }
        $observerDown = $rates | Where-Object { $_.Participant -eq 'observer' -and $_.Direction -eq 'ServerToClient' }
        $queuedCorrections = @($queued | Where-Object Value -eq '0').Count
        [pscustomobject]@{
            Trial = $trial; Profile = $manifest.Network; Variant = $attempt.Variant; Block = $attempt.Block; QualityCoverage = $complete
            Scenario = $manifest.Scenario; InputHash = $manifest.InputHash; ContextKey = $contextKey; IncompleteReason = $incompleteReason
            ServerChecks = $checksCount; MatchedMoves = $matchedCount; UnmatchedChecks = $checksCount - $matchedCount
            ServerChecksPerSec = $checksCount / $serverSeconds
            CapMismatches = $capMismatchCount
            CapMismatchPct = $(if ($matchedCount) { 100.0 * $capMismatchCount / $matchedCount })
            ServerCheckErrors = $errorCount
            PositionThresholdExceeded = $thresholdCount
            PositionThresholdPer1000Checks = $(if ($checksCount) { 1000.0 * $thresholdCount / $checksCount })
            ServerErrorsPer1000Checks = $(if ($checksCount) { 1000.0 * $errorCount / $checksCount })
            PositionErrorP95Cm = Get-SprintP95 $positionErrors
            ServerQueuedCorrections = $queuedCorrections
            ServerQueuedCorrectionsPerMin = 60.0 * $queuedCorrections / $serverSeconds
            ServerQueuedAcks = @($queued | Where-Object Value -eq '1').Count
            OwnerReceivedCorrections = $corrections.Count
            OwnerTailCorrections = $tailCorrections
            ReconciliationSamples = $linkedReconciliation.Count
            ReconciliationP95Cm = Get-SprintP95 @($linkedReconciliation | ForEach-Object ReconciliationCm)
            PlannedTransitions = $plannedTransitions; RecordedPlannedTransitions = $recordedTransitions; OwnerAppliedTransitions = $actualTransitions
            InputWindows = $inputs.Count; InputOverlap = $(if ($manifest.Scenario -ne 'Walk') { @($inputs | Where-Object Outcome -eq 'Overlap').Count })
            ShortTapWindows = $(if ($manifest.Scenario -ne 'Walk') { @($inputs | Where-Object { $_.PlannedHeldMs -and [double]$_.PlannedHeldMs -le 200 }).Count })
            IndependentShortTaps = $(if ($manifest.Scenario -ne 'Walk') { @($inputs | Where-Object { $_.PlannedHeldMs -and [double]$_.PlannedHeldMs -le 200 -and $_.Outcome -eq 'Overlap' }).Count })
            AbsReleaseErrorP95Ms = Get-SprintP95 @($inputs | Where-Object ReleaseErrorMs | ForEach-Object { [math]::Abs([double]$_.ReleaseErrorMs) })
            OwnerToServerIpBps = $ownerUp.IpBytesPerSec; ServerToOwnerIpBps = $ownerDown.IpBytesPerSec
            ObserverToServerIpBps = $observerUp.IpBytesPerSec; ServerToObserverIpBps = $observerDown.IpBytesPerSec
            OwnerBidirectionalIpBps = [double]$ownerUp.IpBytesPerSec + [double]$ownerDown.IpBytesPerSec
            ServerTotalIpBps = [double]$ownerDown.IpBytesPerSec + [double]$observerDown.IpBytesPerSec
            EngineOwnerSendBps = $ownerEndpoint.SentBytes / ($ownerEndpoint.WindowEnd - $ownerEndpoint.WindowStart)
            EngineServerSendBps = ($serverEndpoint.SentBytes + $serverEndpoint.ObserverSentBytes) / $serverSeconds
            ObserverMovementUpdates = $updates.Count; ObserverUpdateGapP95Ms = Get-SprintP95 $updateGaps
            ObserverMeshOffsetP95Cm = Get-SprintP95 @($remote | Where-Object Event -eq 'RemoteSample' | ForEach-Object MeshOffset)
            ServerMaxFrameMs = $serverEndpoint.MaxFrameIntervalMs; OwnerMaxFrameMs = $ownerEndpoint.MaxFrameIntervalMs
        }
    })
    $metrics | Export-Csv -NoTypeInformation -LiteralPath (Join-Path $Batch 'packaged_metrics.csv')
    $deltas = @(foreach ($group in ($metrics | Where-Object QualityCoverage | Group-Object Profile,Scenario,Block,InputHash,ContextKey)) {
        foreach ($pair in @(@('SeparateRpc','MoveData'), @('SeparateRpc','MoveDataBit'), @('MoveData','MoveDataBit'))) {
            $reference = $group.Group | Where-Object Variant -eq $pair[0]
            $candidate = $group.Group | Where-Object Variant -eq $pair[1]
            if (@($candidate | Where-Object { $_ }).Count -ne 1 -or @($reference | Where-Object { $_ }).Count -ne 1) { continue }
            [pscustomobject]@{ Profile = $candidate.Profile; Scenario = $candidate.Scenario; Block = $candidate.Block
                ContextKey = $candidate.ContextKey; InputHash = $candidate.InputHash; Reference = $reference.Variant; Candidate = $candidate.Variant
                DeltaPositionThresholdPer1000Checks = $candidate.PositionThresholdPer1000Checks - $reference.PositionThresholdPer1000Checks
                DeltaCapMismatchPctPoints = $candidate.CapMismatchPct - $reference.CapMismatchPct
                DeltaServerErrorsPer1000Checks = $candidate.ServerErrorsPer1000Checks - $reference.ServerErrorsPer1000Checks
                DeltaPositionErrorP95Cm = $candidate.PositionErrorP95Cm - $reference.PositionErrorP95Cm
                DeltaServerQueuedCorrections = $candidate.ServerQueuedCorrections - $reference.ServerQueuedCorrections
                DeltaOwnerReceivedCorrections = $candidate.OwnerReceivedCorrections - $reference.OwnerReceivedCorrections
                DeltaInputOverlap = $(if ($candidate.Scenario -ne 'Walk') { $candidate.InputOverlap - $reference.InputOverlap })
                DeltaOwnerToServerIpBps = [double]$candidate.OwnerToServerIpBps - [double]$reference.OwnerToServerIpBps
                DeltaServerToOwnerIpBps = [double]$candidate.ServerToOwnerIpBps - [double]$reference.ServerToOwnerIpBps
                ReferenceTrial = $reference.Trial; CandidateTrial = $candidate.Trial
                DeltaOwnerConnectionIpBps = ([double]$candidate.OwnerToServerIpBps + [double]$candidate.ServerToOwnerIpBps) -
                    ([double]$reference.OwnerToServerIpBps + [double]$reference.ServerToOwnerIpBps)
                DeltaServerTotalIpBps = $candidate.ServerTotalIpBps - $reference.ServerTotalIpBps }
        }
    })
    $deltas | Export-Csv -NoTypeInformation -LiteralPath (Join-Path $Batch 'cost_pairs.csv')
    @('# Packaged sprint prevention comparison', '',
        "Completed trials $($metrics.Count) / $($attempts.Count). Complete quality records $(@($metrics | Where-Object QualityCoverage).Count). Paired records $($deltas.Count).", '',
        'Read server errors per 1,000 checks and queued corrections alongside input reproduction and received corrections.',
        'Packet rates cover the two game UDP flows at the IPv4 layer, including IPv4 and UDP headers. Each datagram is counted once.',
        'Client-side simulated incoming drops occur after packet capture. Engine connection counters have a different boundary.',
        'The pair table reports descriptive differences. No adoption threshold or significance test is applied.') |
        Set-Content -Encoding utf8 -LiteralPath (Join-Path $Batch 'results.md')
    if ($Prevention) { Export-SprintPreventionSummary $Batch $metrics $deltas }
}
