function Assert-SprintPreventionLinks($Links) {
    if ($Links.Count -ne 2) { throw 'The prevention plan requires Control and OwnerUp.' }
    foreach ($link in $Links) {
        foreach ($role in 'Owner','Observer') {
            foreach ($field in $link.$role.Keys) {
                $expected = 0
                if ($link.Name -eq 'OwnerUp' -and $role -eq 'Owner') {
                    $expected = switch ($field) { 'UpMinMs' { 50 } 'UpMaxMs' { 150 } 'UpLossPct' { 5 } default { 0 } }
                }
                if ($link.$role[$field] -ne $expected) { throw "Unexpected $field for $($link.Name)/$role." }
            }
        }
    }
}

function Get-SprintRoleFrames([string]$Trial, [string]$Role) {
    $frames = @{}
    foreach ($row in (Import-Csv -LiteralPath (Join-Path $Trial "$Role/timing.csv") | Where-Object Event -eq 'FrameInterval')) {
        $frames[$row.Frame] = 1000.0 * ([double]$row.EndSeconds - [double]$row.StartSeconds)
    }
    if (-not $frames.Count) { throw "Frame timings are missing for $Role. Repackage the game with the current build." }
    $frames
}

function Get-SprintPackedSlots([string]$Trial) {
    $slots = @{}
    $rawRow = 1
    foreach ($packet in (Import-Csv -LiteralPath (Join-Path $Trial 'owner/packed.csv'))) {
        ++$rawRow
        foreach ($slot in 'New','Pending','Old') {
            if ([long]$packet.("${slot}EndBit") -le [long]$packet.("${slot}StartBit")) { continue }
            # An Old slot can precede a timestamp reset. The CSV epoch belongs to the packet.
            $time = $packet.("${slot}Time")
            if (-not $slots.ContainsKey($time)) { $slots[$time] = [Collections.Generic.List[object]]::new() }
            $slots[$time].Add([pscustomobject]@{ Slot = $slot; Row = $rawRow; Epoch = [int]$packet.Epoch; At = [double]$packet.PlatformSeconds })
        }
    }
    $slots
}

function Export-SprintPreventionDiagnostics([string]$Trial) {
    $manifest = Get-Content -Raw -LiteralPath (Join-Path $Trial 'manifest.json') | ConvertFrom-Json
    $owner = @(Import-Csv -LiteralPath (Join-Path $Trial 'owner/events.csv'))
    $server = @(Import-Csv -LiteralPath (Join-Path $Trial 'server/events.csv'))
    $ownerFrames = Get-SprintRoleFrames $Trial 'owner'
    $serverFrames = Get-SprintRoleFrames $Trial 'server'
    $packed = Get-SprintPackedSlots $Trial
    $ownerImpact = @{}
    $serverImpact = @{}
    foreach ($event in $owner | Where-Object Event -eq 'BlockingImpact') { $ownerImpact[$event.Frame] = $true }
    foreach ($event in $server | Where-Object Event -eq 'BlockingImpact') { $serverImpact[$event.Frame] = $true }
    $start = [double](Get-Content -Raw -LiteralPath (Join-Path $Trial 'start.txt'))
    $serverWindow = $manifest.ServerEndpoint
    $ownerMoves = @($owner | Where-Object Event -eq 'OwnerAppliedMove')
    $walk = $manifest.Scenario -eq 'Walk'
    $edges = [Collections.Generic.List[object]]::new()
    $lastIntent = '0'
    foreach ($move in $ownerMoves) {
        if ($move.Intent -ne $lastIntent) {
            $edges.Add([pscustomobject]@{ Epoch = $move.Epoch; Start = [double]$move.MoveTime - [double]$move.Delta
                Kind = $(if ($move.Intent -eq '1') { 'Press' } else { 'Release' }) })
        }
        $lastIntent = $move.Intent
    }
    if ($walk) {
        foreach ($offset in 0,20,40) {
            foreach ($seconds in 2,2.1,2.2,2.3,8,13) {
                $kind = if ($seconds -in 2,2.2,8) { 'VirtualPress' } else { 'VirtualRelease' }
                $edges.Add([pscustomobject]@{ Start = $offset + $seconds; Kind = $kind })
            }
        }
    }
    $allowed = [math]::Sqrt($manifest.MaxPositionErrorSquared)
    $previousApplied = $null
    $previousAppliedRow = $null
    $previousCheck = $null
    $previousExceeded = $null
    $rows = @(foreach ($row in (Import-Csv -LiteralPath (Join-Path $Trial 'move_timeline.csv'))) {
        $local = if ($row.OwnerRawRow) { $owner[[int]$row.OwnerRawRow - 2] }
        $applied = if ($row.ServerRawRow) { $server[[int]$row.ServerRawRow - 2] }
        $check = if ($row.CheckRawRow) { $server[[int]$row.CheckRawRow - 2] }
        $interval = if ($applied -and $previousApplied) {
            1000.0 * ([double]$applied.PlatformSeconds - [double]$previousApplied.PlatformSeconds)
        }
        $priorAppliedRawRow = $previousAppliedRow
        if ($applied) { $previousApplied = $applied; $previousAppliedRow = $row.ServerRawRow }
        if (-not $check) { continue }
        $inWindow = [double]$check.PlatformSeconds -ge $serverWindow.WindowStart -and
            [double]$check.PlatformSeconds -lt $serverWindow.WindowEnd
        $exceeded = $row.PositionThresholdExceeded -eq '1'
        $size = [double]$row.PositionErrorCm
        $bin = if (-not $exceeded) { 'Within' } elseif ($size -le 3) { 'Through3cm' }
            elseif ($size -le 10) { 'Through10cm' } else { 'Over10cm' }
        $streak = if ($exceeded) {
            if ($null -eq $previousExceeded -or $previousCheck.Epoch -ne $check.Epoch) { 'UnknownStart' }
            elseif ($previousExceeded) { 'Continued' } else { 'First' }
        }
        $priorTime = if ($previousCheck) { $previousCheck.MoveTime }
        $priorCheckEpoch = if ($previousCheck) { $previousCheck.Epoch }
        $priorCheckExceeded = $previousExceeded
        $previousExceeded = $exceeded
        $previousCheck = $check
        if (-not $inWindow) { continue }

        $segment = 'Unknown'
        if ($local -and [double]$local.Delta -gt 0) {
            $segment = 'Outside'
            $t = if ($walk) { [double]$local.PlatformSeconds - $start - [double]$local.Delta }
                else { [double]$local.MoveTime - [double]$local.Delta }
            foreach ($edge in $edges) {
                if (($walk -or $edge.Epoch -eq $local.Epoch) -and $t -ge $edge.Start -and $t -lt ($edge.Start + 0.1)) {
                    $segment = $edge.Kind
                }
            }
        }
        $candidates = if ($local -and $packed.ContainsKey($row.MoveTime)) {
            $packed[$row.MoveTime] | Where-Object { $_.At -ge [double]$local.PlatformSeconds -and
                $_.At -le [double]$check.PlatformSeconds -and
                ($_.Epoch -eq [int]$row.Epoch -or ($_.Slot -eq 'Old' -and $_.Epoch -eq ([int]$row.Epoch + 1))) }
        }
        [pscustomobject]@{
            Epoch = $row.Epoch; MoveTime = $row.MoveTime; OwnerRawRow = $row.OwnerRawRow; ServerRawRow = $row.ServerRawRow
            CheckRawRow = $row.CheckRawRow; PriorServerAppliedRawRow = $priorAppliedRawRow
            PriorCheckEpoch = $priorCheckEpoch; PriorCheckMoveTime = $priorTime; PriorCheckExceeded = $priorCheckExceeded
            Segment = $segment; ErrorBin = $bin
            PositionErrorCm = $row.PositionErrorCm; ThresholdCm = $allowed; Exceeded = $exceeded
            CheckReturnedError = $row.CheckReturnedError; Streak = $streak
            OwnerDeltaMs = $(if ($local) { 1000.0 * [double]$local.Delta })
            ServerDeltaMs = $(if ($applied) { 1000.0 * [double]$applied.Delta })
            ServerApplyIntervalMs = $interval
            OwnerFrame = $(if ($local) { $local.Frame }); ServerFrame = $check.Frame
            OwnerFrameMs = $(if ($local) { $ownerFrames[$local.Frame] }); ServerFrameMs = $serverFrames[$check.Frame]
            OwnerImpactInFrame = $(if ($local) { $ownerImpact.ContainsKey($local.Frame) })
            ServerImpactInFrame = $serverImpact.ContainsKey($check.Frame)
            OwnerCap = $row.OwnerCap; ServerCap = $row.ServerCap; CapMismatch = $row.CapMismatch
            OwnerMode = $row.OwnerMode; ServerMode = $row.ServerMode; ModeMismatch = $row.MovementModeMismatch
            OwnerModeChanged = $(if ($local -and [int]$local.ModeBefore -ge 0) { $local.ModeBefore -ne $local.Mode })
            ServerModeChanged = $(if ($applied -and [int]$applied.ModeBefore -ge 0) { $applied.ModeBefore -ne $applied.Mode })
            Forced = $row.ForceObserved
            OwnerStartXYZ = $(if ($local) { "$($local.OtherX) $($local.OtherY) $($local.OtherZ)" })
            OwnerEndXYZ = "$($check.OtherX) $($check.OtherY) $($check.OtherZ)"
            OwnerPredictedEndXYZ = $(if ($local) { "$($local.X) $($local.Y) $($local.Z)" })
            ServerStartXYZ = $(if ($applied) { "$($applied.OtherX) $($applied.OtherY) $($applied.OtherZ)" })
            ServerEndXYZ = "$($check.X) $($check.Y) $($check.Z)"
            PackedSlotCandidates = @($candidates | ForEach-Object { "$($_.Slot):$($_.Row)" }) -join ';'
        }
    })
    if (-not $rows.Count) { throw 'No server checks were recorded in the server measurement window.' }
    $rows | Export-Csv -NoTypeInformation -Encoding utf8 -LiteralPath (Join-Path $Trial 'prevention_checks.csv')
    $bins = @(foreach ($segment in 'All','Press','Release','VirtualPress','VirtualRelease','Outside','Unknown') {
        if ($walk -and $segment -in 'Press','Release') { continue }
        if (-not $walk -and $segment -in 'VirtualPress','VirtualRelease') { continue }
        $set = if ($segment -eq 'All') { $rows } else { $rows | Where-Object Segment -eq $segment }
        $set = @($set | Where-Object { $null -ne $_ })
        foreach ($bin in 'Within','Through3cm','Through10cm','Over10cm') {
            $count = @($set | Where-Object ErrorBin -eq $bin).Count
            [pscustomobject]@{ Segment = $segment; Bin = $bin; Checks = $set.Count; Count = $count
                Per1000 = $(if ($set.Count) { 1000.0 * $count / $set.Count }) }
        }
    })
    $bins | Export-Csv -NoTypeInformation -Encoding utf8 -LiteralPath (Join-Path $Trial 'error_bins.csv')
}

function Get-SprintPreventionCoverage([string]$Trial, $Manifest) {
    $owner = @(Import-Csv -LiteralPath (Join-Path $Trial 'owner/events.csv'))
    $server = @(Import-Csv -LiteralPath (Join-Path $Trial 'server/events.csv'))
    $recorded = @($owner | Where-Object Event -eq 'PlannedInput')
    $currentIntent = '0'
    $transitions = 0
    $ownerMoved = $false
    $serverMoved = @($server | Where-Object { $_.Event -eq 'ServerAppliedMove' -and [double]$_.Value -gt 0 }).Count -gt 0
    foreach ($move in $owner | Where-Object Event -eq 'OwnerAppliedMove') {
        if ($move.Intent -ne $currentIntent) { ++$transitions }
        $currentIntent = $move.Intent
        if ([double]$move.Speed -gt 1) { $ownerMoved = $true }
    }
    $tail = @($owner | Where-Object { $_.Event -eq 'OwnerCorrection' -and
        [double]$_.PlatformSeconds -ge $Manifest.OwnerEndpoint.WindowEnd }).Count
    $reasons = [Collections.Generic.List[string]]::new()
    if (-not $ownerMoved -or -not $serverMoved) { $reasons.Add('Missing walking or server movement') }
    if ($Manifest.Scenario -eq 'Walk' -and ($recorded.Count -ne 0 -or $transitions -ne 0 -or
        @($server | Where-Object { $_.Event -eq 'ServerAppliedMove' -and ($_.Intent -eq '1' -or [double]$_.AppliedCap -ne 350) }).Count)) {
        $reasons.Add('Walk contains a sprint transition or non-walking server cap')
    }
    if ($Manifest.Scenario -eq 'MixedTap' -and $recorded.Count -ne $Manifest.PlannedTransitions) {
        $reasons.Add('Missing scheduled input records')
    }
    $parts = @($Manifest.ExecutableSha256, $Manifest.TrialBuild, $Manifest.EngineVersion, $Manifest.Map,
        $Manifest.X, $Manifest.Y, $Manifest.Z, $Manifest.HeadingDegrees, $Manifest.PlannedWindowSeconds, $Manifest.TailSeconds,
        $Manifest.ServerEndpoint.ServerMaxTickRate, $Manifest.MaxPositionErrorSquared, $Manifest.ClientErrorUpdateRateLimit)
    foreach ($role in 'Owner','Server','Observer') {
        $effective = $Manifest.("${role}Endpoint").EffectiveLink
        foreach ($field in 'UpMinMs','UpMaxMs','UpLossPct','DownMinMs','DownMaxMs','DownLossPct') {
            $expected = if ($role -eq 'Server') { 0 } else { $Manifest.("${role}Link").$field }
            if ($effective.$field -ne $expected) { $reasons.Add("Link mismatch at $role/$field") }
            $parts += $effective.$field
        }
    }
    [pscustomobject]@{ ContextKey = $parts -join '|'; IncompleteReason = $reasons -join ', '
        RecordedTransitions = $recorded.Count; ActualTransitions = $transitions; TailCorrections = $tail }
}

function Export-SprintPreventionSummary([string]$Batch, $Metrics, $Deltas) {
    $binRows = @(foreach ($metric in $Metrics) {
        foreach ($bin in (Import-Csv -LiteralPath (Join-Path $metric.Trial 'error_bins.csv'))) {
            [pscustomobject]@{ Profile = $metric.Profile; Scenario = $metric.Scenario; Variant = $metric.Variant
                Block = $metric.Block; Trial = $metric.Trial; QualityCoverage = $metric.QualityCoverage
                Segment = $bin.Segment; Bin = $bin.Bin; Checks = $bin.Checks; Count = $bin.Count; Per1000 = $bin.Per1000 }
        }
    })
    $scenarioPairs = @(foreach ($group in ($Deltas | Group-Object Profile,Block,ContextKey,Reference,Candidate)) {
        $walk = @($group.Group | Where-Object Scenario -eq 'Walk')
        $mixed = @($group.Group | Where-Object Scenario -eq 'MixedTap')
        if ($walk.Count -ne 1 -or $mixed.Count -ne 1) { continue }
        $w = $walk[0]
        $m = $mixed[0]
        [pscustomobject]@{ Profile = $w.Profile; Block = $w.Block; Reference = $w.Reference; Candidate = $w.Candidate
            ContextKey = $w.ContextKey; WalkInputHash = $w.InputHash; MixedTapInputHash = $m.InputHash
            WalkDeltaPer1000 = $w.DeltaPositionThresholdPer1000Checks; MixedTapDeltaPer1000 = $m.DeltaPositionThresholdPer1000Checks
            MixedMinusWalkDeltaPer1000 = $m.DeltaPositionThresholdPer1000Checks - $w.DeltaPositionThresholdPer1000Checks }
    })
    $observations = @(
        foreach ($delta in $Deltas) {
            [pscustomobject]@{ Profile = $delta.Profile; Comparison = $delta.Scenario; Reference = $delta.Reference
                Candidate = $delta.Candidate; Delta = $delta.DeltaPositionThresholdPer1000Checks }
        }
        foreach ($pair in $scenarioPairs) {
            [pscustomobject]@{ Profile = $pair.Profile; Comparison = 'MixedTap minus Walk'; Reference = $pair.Reference
                Candidate = $pair.Candidate; Delta = $pair.MixedMinusWalkDeltaPer1000 }
        }
    )
    $summary = @(foreach ($group in ($observations | Group-Object Profile,Comparison,Reference,Candidate)) {
        $first = $group.Group[0]
        $values = @($group.Group.Delta | Sort-Object)
        $median = ($values[[int][Math]::Floor(($values.Count - 1) / 2)] + $values[[int][Math]::Floor($values.Count / 2)]) / 2
        [pscustomobject]@{ Profile = $first.Profile; Comparison = $first.Comparison; Reference = $first.Reference
            Candidate = $first.Candidate; ValidBlocks = $values.Count; Median = $median; Min = $values[0]; Max = $values[-1]
            Decreases = @($values | Where-Object { $_ -lt -1e-9 }).Count
            Ties = @($values | Where-Object { [Math]::Abs($_) -le 1e-9 }).Count
            Increases = @($values | Where-Object { $_ -gt 1e-9 }).Count }
    })
    $binRows | Export-Csv -NoTypeInformation -Encoding utf8 -LiteralPath (Join-Path $Batch 'error_bins.csv')
    $scenarioPairs | Export-Csv -NoTypeInformation -Encoding utf8 -LiteralPath (Join-Path $Batch 'scenario_pairs.csv')
    $summary | Export-Csv -NoTypeInformation -Encoding utf8 -LiteralPath (Join-Path $Batch 'comparison_summary.csv')
    @('', '## Server position threshold', '',
        '| Profile | Comparison | Reference | Candidate | Blocks | Median difference per 1,000 | Min to max | Lower / same / higher |',
        '|---|---|---|---|---:|---:|---:|---:|'
        foreach ($row in $summary) {
            '| {0} | {1} | {2} | {3} | {4} | {5:F2} | {6:F2} to {7:F2} | {8} / {9} / {10} |' -f
                $row.Profile,$row.Comparison,$row.Reference,$row.Candidate,$row.ValidBlocks,$row.Median,
                $row.Min,$row.Max,$row.Decreases,$row.Ties,$row.Increases
        }
        '', '## Choosing the next investigation', ''
        foreach ($row in ($summary | Where-Object { $_.Profile -eq 'OwnerUp' -and $_.Reference -eq 'SeparateRpc' -and $_.Comparison -eq 'Walk' })) {
            $mixed = $summary | Where-Object { $_.Profile -eq 'OwnerUp' -and $_.Reference -eq $row.Reference -and
                $_.Candidate -eq $row.Candidate -and $_.Comparison -eq 'MixedTap' }
            $finding = if ($row.ValidBlocks -lt 2 -or -not $mixed -or $mixed.ValidBlocks -lt 2) {
                'Collect repeated Walk and MixedTap pairs before selecting a cause.'
            } elseif ($row.Increases -eq $row.ValidBlocks -or $row.Decreases -eq $row.ValidBlocks) {
                'A consistent difference also occurs in Walk. Start with common movement processing and the first exceedance.'
            } elseif ($mixed.Increases -eq $mixed.ValidBlocks -or $mixed.Decreases -eq $mixed.ValidBlocks) {
                'Check whether the consistent MixedTap difference is concentrated near press and release before inspecting the packed slots.'
            } else {
                'Check frame and move rates across blocks before selecting a code change.'
            }
            "- $($row.Candidate). $finding"
        }
        '',
        'Check the size and input time segments in error_bins.csv. Use the Trial column to open prevention_checks.csv and the role event rows.',
        'If OwnerUp Walk repeatedly shows small exceedances, inspect the frame and move deltas around the first exceedance.',
        'If the excess appears around MixedTap edges, check caps, the state RPC and packed slot candidates against the first server move that differs.',
        'Packed slot candidates and blocking impacts in the same frame are associations. Confirm the path in the role records before assigning a cause.',
        'Use each block as one paired observation. MixedTap minus Walk compares paired variant effects and does not hold the actual trajectory fixed.'
    ) | Add-Content -Encoding utf8 -LiteralPath (Join-Path $Batch 'results.md')
}
