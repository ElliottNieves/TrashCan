param([switch]$RecordWork,[switch]$XInputOnly,[switch]$ProfileGrid,[ValidateRange(1,12)][int]$JobLanes=8,[switch]$AutoLanes,
      [ValidateRange(540,2400)][int]$Height=540,[ValidateRange(0,7680)][int]$Width=0,[switch]$Fullscreen,[switch]$LegacyHostTiming,
      [switch]$LegacySpu,[ValidateRange(0,4096)][int]$DrawChunk=0,[switch]$AdaptiveChunk,
      [switch]$Unpaced,[switch]$Pose60,[switch]$Interpolate,[switch]$Practice,
      [switch]$BreakOnLanding,[switch]$PersistentFire,[switch]$DryDecomposition,[switch]$InvincibleMottainai,[switch]$UnlimitedMottainaiReach,[switch]$NoBlur,
      [switch]$UnlimitedDrops,[switch]$BossAssist,[switch]$HdArt,[switch]$LineArt,[switch]$Enhanced,[switch]$HighShadows,[switch]$Rumble,[switch]$SkipIntro,[switch]$CheckLaunch,
      [switch]$OriginalFocus,[switch]$NoTableReuse,[switch]$NoBindReuse,[switch]$NoVertexRemap,[switch]$HardClip,[ValidateSet("off","trace","1","2","3","4","5")][string]$MixerMode="5",
      [switch]$LegacyDepth,[switch]$LegacyAudio,[switch]$ReferenceCodec,
      [switch]$LiveEngine,[switch]$Font,[switch]$Interactive,[switch]$Quiet,[ValidateRange(1,60)][int]$Shots=10,[ValidateRange(1,1000)][int]$Every=2,[ValidateRange(1,5000)][int]$Skip=1,[switch]$CaptureJobs,[switch]$Edge,[switch]$ZeroLabels,[switch]$Rec,[switch]$Sample,[switch]$Resc,[switch]$Live,[ValidateRange(1,150)][int]$Seconds=12)
$ErrorActionPreference='Stop'
if(($HdArt -and $LineArt) -or ($Enhanced -and ($HdArt -or $LineArt))){throw 'Choose only one UI pack.'}
$env:TP_WORK_DIR=$null
if($RecordWork -and !($Pose60 -and $LiveEngine -and $Interactive)){throw 'Use play.ps1 -Pose60 -RecordWork'}
$installed = "$PSScriptRoot\.local\build-edition.txt"
# Only setup selects the executable. Ignore stale region overrides from
# older launchers so the game, its ELF and its saves always agree.
$edition=if(Test-Path -LiteralPath $installed){(Get-Content -Raw -LiteralPath $installed).Trim()}else{'NPUA80247'}
if($edition -cnotin @('NPUA80247','NPEA00122','NPJA00042','NPHA80058')){throw 'Invalid installed edition. Run setup again.'}
$gameRoot=Join-Path $PSScriptRoot 'build-probe'
$art=if($env:TP_GAME_ASSETS){$env:TP_GAME_ASSETS}else{$edition}
if(!$env:PS3_LANG){$env:PS3_LANG='en'}
if(Get-Process -Name TrashCan,TrashCanGame,TrashCanPlayer -ErrorAction SilentlyContinue){throw 'Close the running game before launching again.'}
& "$PSScriptRoot\.tools\python\python.exe" -B -X utf8 "$PSScriptRoot\kit\presentation.py" $edition $art $env:PS3_LANG
if($LASTEXITCODE){throw 'Could not prepare game assets. Check the installed editions in Assets.'}
$env:TP_BUILD_EDITION=$edition
$base = "$PSScriptRoot\.local\$edition"
$run = "$base\run"
$vfs = "$run\dev_hdd0"
$game = "$vfs\game\$edition"
$elf = "$game\USRDIR\EBOOT.elf"
if (!(Test-Path -LiteralPath $elf -PathType Leaf)){throw "Missing game executable $elf"}
$env:SPU_DUMP_MISS=if($CaptureJobs){(New-Item -ItemType Directory -Force "$base/jobs").FullName}else{$null}
$env:TP_EDGE_TEST=if($Edge){'1'}else{$null}
$env:TP_ZERO_LABELS=if($ZeroLabels){'1'}else{$null}
$env:PS3_VERBOSE=if($Quiet){'0'}else{'1'}
# Offline audio/physics diagnostics retain the task records in game.out.
$env:TP_QUIET_TASKS=if($Quiet -and $Interactive -and $env:TP_TRACE_TASKS -ne '1'){'1'}else{$null}
if($Edge) {
 $env:GCM_FIFO_SEGMENT='32768'
 $env:GCM_PARK_GRACE_MS='2000'
}
$env:TP_FONT=if($Font -or $Interactive){'1'}else{$null}
$env:TP_INTERACTIVE=if($Interactive){'1'}else{$null}
$env:TP_LAUNCHER_INI=if($Interactive -and $LiveEngine -and !$CheckLaunch){Join-Path $PSScriptRoot '.local\launcher.ini'}else{$null}
$env:TP_SKIP_SPLASH=if($Interactive -and $SkipIntro){'1'}else{$null}
$env:TP_LENS_FOCUS=if($NoBlur -and $LiveEngine){'2'}else{$null}
$env:TP_HIGH_SHADOWS=if($HighShadows -and $LiveEngine){'1'}else{$null}
$env:TP_RUMBLE=if($Interactive -and $Rumble){'1'}else{$null}
$UnlimitedDrops=($UnlimitedDrops -or $Practice)
$BossAssist=($BossAssist -or $Practice)
$Practice=($UnlimitedDrops -or $BossAssist -or $BreakOnLanding -or $PersistentFire -or $DryDecomposition -or $InvincibleMottainai -or $UnlimitedMottainaiReach)
$env:TP_PLAY_SMASH=if($BreakOnLanding){'1'}else{$null}
$env:TP_PLAY_BURN=if($PersistentFire){'1'}else{$null}
$env:TP_PLAY_ROT=if($DryDecomposition){'1'}else{$null}
$env:TP_PLAY_PROTECT=if($InvincibleMottainai){'1'}else{$null}
$env:TP_PLAY_REACH=if($UnlimitedMottainaiReach){'1'}else{$null}
$env:TP_PLAY_DROPS=if($UnlimitedDrops){'1'}else{$null}
$env:TP_PLAY_BOSS=if($BossAssist){'1'}else{$null}
$env:TP_ART_DUMP=$env:TP_ART_PACK=$env:TP_ART_CATALOG=$null
$env:TP_PROMPTS=$null
if($Interactive -and $LiveEngine -and (Test-Path -LiteralPath "$PSScriptRoot/.local/ui-prompts/17.glyph")){
    $env:TP_PROMPTS="$PSScriptRoot\.local\ui-prompts"
}
$env:TP_DISPLAY_TEXT=if($Enhanced){'1'}else{$null}
if($Enhanced){
    if(!$CheckLaunch){
        & "$PSScriptRoot\.tools\python\python.exe" -B -X utf8 "$PSScriptRoot\kit\artwork.py" $edition $art $env:PS3_LANG
        if($LASTEXITCODE){throw 'Could not prepare Enhanced UI. Check free space or use Original artwork.'}
    }
    $pack=Join-Path $PSScriptRoot '.local/ui-enhanced'
    if(!(Test-Path -LiteralPath "$pack/ready.tsv" -PathType Leaf) -or
        !(Get-ChildItem -LiteralPath $pack -File -Filter '*.tprgba' | Select-Object -First 1)){
        throw 'The Enhanced UI pack is missing. Run TrashCanLauncher.exe --repair to regenerate it.'
    }
    $env:TP_ART_PACK=$pack
    $env:TP_ART_CATALOG='1'
}elseif($HdArt){
    $pack=Join-Path $PSScriptRoot '.local/ui-sharp'
    if(!(Test-Path "$pack/*.tprgba")){throw 'Run probe/build_ui.ps1 to prepare the original UI textures.'}
    $env:TP_ART_PACK=$pack
}elseif($LineArt){
    $pack=Join-Path $PSScriptRoot '.local/ui-lines/pack'
    if(!(Test-Path -LiteralPath "$pack/ready.tsv" -PathType Leaf) -or
       !(Get-ChildItem -LiteralPath $pack -File -Filter '*.tprgba' | Select-Object -First 1)){
        throw 'The AI outlines pack is missing or incomplete in .local/ui-lines/pack.'
    }
    $env:TP_ART_PACK=$pack
}
$env:TP_ART_PRIME=if($Interactive -and $LiveEngine -and $Enhanced -and $env:TP_LEGACY_ART_LOAD -ne '1'){'1'}else{$null}
if($Practice -and !($Interactive -and $LiveEngine)){throw 'Practice requires interactive live play.'}
$env:TP_PLAY_PRACTICE=if($Practice){'1'}else{$null}
# Keep previous builds playable without renaming their executable.
$program='TrashCan.exe','TrashCanGame.exe','TrashCanPlayer.exe' | Where-Object {
    Test-Path -LiteralPath (Join-Path $gameRoot $_) -PathType Leaf
} | Select-Object -First 1
if(!$program){throw 'Game executable missing. Run TrashCanLauncher.exe --repair to rebuild the game.'}
# Keep the original 0x664d80 arithmetic for play. Only benchmark.ps1
# opts into that experiment. Vectorized grid jobs remain enabled.
$env:TP_SERIAL_REFERENCE='1'
Remove-Item Env:TP_WORKER_REFERENCE -ErrorAction SilentlyContinue
$env:TP_GRID_PROFILE=if($ProfileGrid){'1'}else{$null}
Remove-Item Env:TP_GRID_BENCH -ErrorAction SilentlyContinue
foreach($k in 'TP_TIMELINE','TP_DRAW_REFERENCE','TP_DRAW_CHECK','TP_POLL_GUARD','TP_FRESH_TASKS','TP_PPU_SAMPLE','TP_PPU_REFERENCE','TP_PPU_CHECK','TP_SHADER_TIMING','TP_CHECK_LIQUID','TP_CHECK_MIXER_LOOPS','TP_COUNT_MIXER_LOOPS','TP_TRACE_OVERLAY','TP_TRACE_FALL') {
    Remove-Item "Env:$k" -ErrorAction SilentlyContinue
}
$env:TP_WAKE_LABEL=if($Interactive -and $LiveEngine){'1'}else{$null}
$env:TP_STALLS=$null
# Keep the guest's full 500 and 520 us waits. Keep these
# choices local to interactive play and out of noninteractive smoke tests.
$paced=$Interactive -and $LiveEngine -and !$LegacyHostTiming -and !$Unpaced -and !$Interpolate
$paired=$paced -and $Pose60
$efficient=$paced -and ($paired -or $env:TP_REFERENCE_30 -ne '1')
$env:TP_PRECISE_POLL=if($paired){'1'}else{$null}
$env:TP_STAGE_CLEAR=if($efficient -and !$LegacySpu -and $env:TP_LEGACY_STAGE_CLEAR -ne '1'){'1'}else{$null}
# Placement experiments are limited to separate benchmark processes.
$env:TP_STAGE_PLACEMENT=$null
$env:TP_INDEX16=if($efficient -and !$NoVertexRemap -and $env:TP_LEGACY_INDEX16 -ne '1'){'1'}else{$null}
$env:TP_RETRY_PAIR=if($paired -and $env:TP_LEGACY_LATCH -ne '1'){'1'}else{$null}
$env:TP_OVERLAY_MOTION=if($paired -and $env:TP_LEGACY_OVERLAY -ne '1'){'1'}else{$null}
$env:TP_CAMERA_MATCH=if($paired -and $env:TP_LEGACY_CAMERA -ne '1'){'1'}else{$null}
$env:TP_WORLD_MATCH=if($paired -and $env:TP_LEGACY_WORLD -ne '1'){'1'}else{$null}
$env:TP_TITLE_SKIN=if($paired -and $env:TP_LEGACY_TITLE -ne '1'){'1'}else{$null}
$env:TP_SEATED_SKIN=if($paired -and $env:TP_LEGACY_SEATED -ne '1'){'1'}else{$null}
$env:TP_DEFORM_SKIN=if($paired -and $env:TP_LEGACY_DEFORM -ne '1'){'1'}else{$null}
$env:TP_MENU_HZ=if($paired -and $env:TP_LEGACY_MENU_CLOCK -ne '1'){'30'}else{$null}
$env:TP_DISPLAY_GUARD=if($paired -and $env:TP_LEGACY_DISPLAY -ne '1'){'1'}else{$null}
& "$PSScriptRoot/probe/play_options.ps1" -Paired $paired -OptimiseSpu (!$LegacySpu) -Paced $efficient
# A missing or stale PSO list falls back to regular on-demand creation.
$env:TP_PSO_RECORD=$env:TP_PSO_WARM=$null
$bank=Join-Path $PSScriptRoot '.local\play-pipelines.bin'
if($Interactive -and $LiveEngine -and $env:TP_LEGACY_PIPELINES -ne '1'){
    # Pre-0.6 US histories used the unsuffixed filename. Follow the executable,
    # independent of the user's supplemental artwork and language choices.
    $suffix=if($edition -ceq 'NPUA80247'){''}else{"-$edition"}
    $learned=Join-Path $PSScriptRoot ".local\learned-pipelines$suffix.bin"
    if(!$CheckLaunch){
        $env:TP_PSO_RECORD='1'
        try {
            $python=Join-Path $PSScriptRoot '.tools\python\python.exe'
            if(!(Test-Path -LiteralPath $python -PathType Leaf)){throw 'Missing launcher runtime'}
            & $python -B "$PSScriptRoot/probe/pso_history.py" $edition | Out-Null
            if($LASTEXITCODE){Write-Warning "Pipeline preparation failed. Continuing with existing cache."}
        } catch {Write-Warning "Pipeline preparation unavailable. Continuing with existing cache."}
    }
    if(Test-Path -LiteralPath $learned -PathType Leaf){$env:TP_PSO_WARM=$learned}
    elseif(Test-Path -LiteralPath $bank -PathType Leaf){$env:TP_PSO_WARM=$bank}
}
$env:TP_HAVOK_ACK=$env:TP_HAVOK_STORE=$env:TP_HAVOK_PROFILE=$env:TP_GATE_PATCH=$null
$env:TP_VOICE_DEPS=$env:TP_TRACE_PENALTY=$env:TP_TRACE_MESH=$env:TP_WATER_TRACE=$null
$env:TP_WATER_RZ=if($Interactive -and $LiveEngine -and !$LegacySpu -and $env:TP_LEGACY_WATER_MATH -ne '1'){'1'}else{$null}
$env:TP_REUSE_COLLIDE=$env:TP_HAVOK_CACHE=if($Interactive -and $LiveEngine -and !$LegacySpu -and $env:TP_LEGACY_HAVOK -ne '1'){'1'}else{$null}
$env:TP_GATE_WAKE=$null
# Retry the reader sooner only when a pending SPU write has parked it.
# Keep the extra partial submissions confined to explicit benchmark tests.
$env:TP_PARK_RETRY=if($Interactive -and $LiveEngine -and $Pose60 -and !$LegacyHostTiming -and !$Unpaced -and $env:TP_LEGACY_PARK -ne '1'){'1'}else{$null}
$env:TP_PARK_SUBMIT=$null
# A completed transfer covering the parked command may notify the reader
# during the game's existing flag or label sleep. The reader still checks
# the command and every fence. Leave the unconditional mode benchmark-only.
$env:TP_PATCH_WAKE=if($paired -and $env:TP_PARK_RETRY -and !$LegacySpu -and $env:TP_LEGACY_NOTIFY -ne '1'){'wait'}else{$null}
$env:TP_GRID_REUSE=if($Interactive -and $LiveEngine -and !$LegacySpu){'1'}else{$null}
$env:TP_LOCAL_MFC=$env:TP_GRID_REUSE
if($DrawChunk -and $DrawChunk -lt 32){throw 'A nonzero DrawChunk must be at least 32'}
$env:TP_DRAW_CHUNK=if($Interactive -and $LiveEngine -and $DrawChunk){"$DrawChunk"}else{$null}
$env:TP_ADAPT_CHUNK=if($AdaptiveChunk -and $env:TP_DRAW_CHUNK -eq '160'){'1'}else{$null}
$env:TP_FLIP_SIGNAL=if($Interactive -and $LiveEngine -and !$LegacyHostTiming){'1'}else{$null}
$env:TP_PRECISE_CLOCK=$env:TP_FLIP_SIGNAL
$env:TP_PACE30=if(!$Unpaced){$env:TP_PRECISE_CLOCK}else{$null}
if($Interpolate -and !$env:TP_PACE30){throw 'Interpolation requires interactive paced live rendering.'}
if($Pose60 -and ($Interpolate -or !$env:TP_PACE30)){throw 'Pose60 requires paced live rendering without image interpolation.'}
$env:TP_POSE60=if($Pose60){'1'}else{$null}
# The paired-frame timing path is local to the interactive geometry mode.
# Do not inherit the experimental SPU command wake from a profiler shell.
$env:TP_TAIL_WAKE=$null
$env:TP_LATE_LATCH=if($Interactive -and $LiveEngine -and $Pose60 -and $env:TP_LEGACY_LATCH -ne '1'){'1'}else{$null}
$env:TP_POSE_CAPTURE=$null
$env:TP_POSE_IDENTITY=$null
$env:TP_POSE_TRACE=$null
$env:TP_POSE_DOUBLE=$null
$env:TP_POSE_SHARED=$null
$env:TP_POSE_CLIP=$null
$env:TP_RIGID_ONLY=$null
$env:TP_INTERPOLATE=if($Interpolate){'1'}else{$null}
$env:TP_TEXTURE_COMPARE=if($Interactive -and $LiveEngine){'1'}else{$null}
$env:TP_SHADER_BANK=$null
if($LiveEngine) {
 $env:TP_REPLAY_PAD=$env:TP_BENCH_POSES=$env:TP_CAPTURE_LOOPS=$null
 & "$PSScriptRoot/av-options.ps1" -OriginalFocus:$OriginalFocus -NoTableReuse:$NoTableReuse -NoBindReuse:$NoBindReuse -NoVertexRemap:$NoVertexRemap -HardClip:$HardClip -MixerMode $MixerMode -LegacyDepth:$LegacyDepth -LegacyAudio:$LegacyAudio -ReferenceCodec:$ReferenceCodec
 if($Interactive){$env:AUDIO_RATE='1'}
}
if($Interactive -and $LiveEngine){ & "$PSScriptRoot/prepare-shaders.ps1" }
if ($Interactive) {
 $env:PS3_USLEEP_WAIT_US='100'
 $env:TP_JOB_LANES="$JobLanes"
 $env:TP_GRID_AUTO=if($AutoLanes){'1'}else{$null}
 $env:TP_XINPUT_ONLY=if($XInputOnly){'1'}else{$null}
 foreach ($key in 'TP_COMPARE_LISTS','SPU_JOBPROF','TP_TRACE_GRID','LD_FRAME_DUMP','LD_RECORD') {
    Remove-Item -LiteralPath "Env:$key" -ErrorAction SilentlyContinue
 }
 # Live input only. Ignore inherited automation from test shells.
 foreach ($key in 'PAD_CLOCK','PAD_SCRIPT','PAD_FILE','PAD_AUTOPRESS','PAD_STICK','PAD_SWEEP','PAD_ALWAYS_CHANGE','YDKJ_INJECT_PAD','TP_BROADCAST_JOBS') {
    Remove-Item -LiteralPath "Env:$key" -ErrorAction SilentlyContinue
 }
 $env:PAD_NO_KEYBOARD='1' # input.inc handles foreground keyboard events alongside XInput
}
$env:TP_PROBE_BOOT='1'
$env:PS3_TITLE='TrashCan'
$env:PS3_BOOT_PATH="/dev_hdd0/game/$edition/USRDIR/EBOOT.BIN"
$env:PS3_VFS_ROOT=$vfs.Replace('\','/')
$env:PS3_HDD0_ROOT=$env:PS3_VFS_ROOT
# No firmware mount or interpreted audio worker. Keep unrelated optional lookups local.
$env:PS3_DEV_FLASH="$base/empty-flash".Replace('\','/')
$env:SPU_INTERP_UNLIFTED=$null
$env:PS3_HLE_UNRESOLVED='fail'
$env:TP_REC_TEST=if($Rec){'1'}else{$null}
$env:PS3_HLE_TRACE='200'
$env:PS3_NET_ONLINE=$null
$env:PS3_SCTRACE=$null
$env:PS3_SAMPLE=if($Sample){'5'}else{$null}
$env:PS3_SAMPLE_MAIN='1'
$env:TP_LIVE_ENGINE=if($LiveEngine){'1'}else{$null}
# The scene uses integer scale factors for the original passes and effects.
# Choose the smallest supported surface covering the fitted 16:9 picture.
# DXGI receives the requested output size separately, including ultrawide.
if(!$Width){$Width=[int][Math]::Round($Height*16.0/9.0)}
if($Width -lt 960){throw 'The output width must be at least 960 pixels.'}
# A 2560x1440 canvas fits inside a 3x scene, including on a wider display.
# Compare the limiting edge so the unused bars never increase render cost.
$scale=if($Width -le 960 -or $Height -le 540){1}
       elseif($Width -le 1920 -or $Height -le 1080){2}
       elseif($Width -le 2880 -or $Height -le 1620){3}
       else{4}
if(($Width -ne 960*$scale -or $Height -ne 540*$scale) -and !$env:TP_PACE30){
    throw 'Nonstandard output sizes require paced live rendering.'
}
$env:TP_RENDER_SCALE=[string]$scale
$env:TP_OUTPUT_WIDTH=[string]$Width
$env:TP_OUTPUT_HEIGHT=[string]$Height
$sizeReport="output=${Width}x${Height} scene=$(960*$scale)x$(540*$scale)"
$env:TP_FULLSCREEN=if($Fullscreen -and $Interactive -and $LiveEngine){'1'}else{$null}
$env:RSX_LIVE_DRAW=if($Live -or $LiveEngine){'1'}else{'0'}
$env:TP_RESC_TEST=if($Resc){'1'}else{$null}
$env:D3D12_DROP_STATS_EVERY='10'
# Report the actual defaults used by water_trace.inc, including inherited overrides.
$waterPointsOn=!$env:TP_WATER_POINTS -or $env:TP_WATER_POINTS -eq '1'
$waterSnapshotOn=!$env:TP_POSE_IDENTITY -and ($env:TP_WATER_SNAPSHOT -eq '1' -or (!$env:TP_WATER_SNAPSHOT -and [bool]$env:TP_POSE60))
$waterDropClock=$waterPointsOn -and (!$env:TP_WATER_SNAPSHOT -or $env:TP_WATER_SNAPSHOT -eq '1')
$waterDropMotion=$paired -and $waterDropClock -and $env:TP_WATER_MOTION -ne '0'
$waterReport="waterSnapshot=$waterSnapshotOn spray=$waterPointsOn dropClock=$waterDropClock dropMotion=$waterDropMotion"
if($CheckLaunch){
    "assets=$art language=$env:PS3_LANG build=$edition"
    "Ready $program height=$Height pose60=$env:TP_POSE60 fullscreen=$env:TP_FULLSCREEN enhanced=$Enhanced pack=$env:TP_ART_PACK skipIntro=$SkipIntro"
    $waterReport
    $sizeReport
    "controls=$env:TP_PAD_SLOT/$env:TP_MENU_KEY/$env:TP_PAD_STRENGTH/$env:TP_PAD_ZONE/$env:TP_FPS_COUNTER/$env:TP_PAD_STYLE swapFaces=$env:TP_SWAP_FACES player2=$env:TP_PAD_SLOT2/$env:TP_PAD_STYLE2/$env:TP_SWAP_FACES2 focus=$env:TP_LENS_FOCUS items=$env:TP_PLAY_SMASH/$env:TP_PLAY_BURN/$env:TP_PLAY_ROT/$env:TP_PLAY_PROTECT/$env:TP_PLAY_REACH"
    "highShadows=$([bool]$env:TP_HIGH_SHADOWS) noBlur=$([bool]$env:TP_LENS_FOCUS) aa=$env:TP_AA smoothDrops=$env:TP_SMOOTH_DROPS dropsEdge=$env:TP_DROPS_EDGE panels=$env:TP_PANEL_VIEW"
    "notifyReader=$env:TP_PATCH_WAKE"
    "gridTeam=$env:TP_GRID_TEAM autoLanes=$env:TP_GRID_AUTO hkLoops=$env:TP_HK_COLLISION hkBlocks=$env:TP_HK_BLOCKS hkParams=$env:TP_HK_PARAMS hkAtomic=$env:TP_HK_ATOMIC hkZeroAck=$env:TP_HK_ZERO_ACK hkRetry=$env:TP_HK_RETRY hkGet=$env:TP_HK_GET hkDraw=$env:TP_HK_DRAW_VP"
    "Rumble=$([bool]$env:TP_RUMBLE) quietTasks=$env:TP_QUIET_TASKS pipelines=$([bool]$env:TP_PSO_WARM) return=$env:TP_RETURN_CAMERA pairs=$env:TP_STAGE_PAIRS phone=$env:TP_PHONE_MOTION phoneShape=$env:TP_PHONE_SHAPE sharedCamera=$env:TP_SHARED_CAMERA surface=$env:TP_SURFACE_CAMERA sign=$env:TP_SIGN_SKIN score=$env:TP_SCORE_MOTION oil=$env:TP_OIL_SURFACE stall=$env:TP_STALL_POSE mfc=$env:SPU_MFC_LOOKUP_CACHE grid=$env:TP_GRID_INTERIOR/$env:TP_ADVECT_FAST/$env:TP_ROW_WIDE avx2=$env:TP_TEXTURE_AVX2"
    return
}
$log = "$run\$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
if($RecordWork){
    $env:TP_WORK_DIR=(Split-Path -Leaf $log)+'-work'
    New-Item -Path "$log-work" -ItemType Directory |Out-Null
    "Sampling busy scenes automatically. Press F8 during an impact for an extra sample. Folder $log-work"
}
if ($Sample) {
 New-Item -ItemType Directory -Path "$log-frames" | Out-Null
 $env:CELLMARK_DUMP_DIR="$log-frames"
 $env:CELLMARK_DUMP_MINDRAWS=if($Edge){'2'}else{$null}
 $env:CELLMARK_DUMP=if($Edge){"$Shots"}else{'5'}
 $env:CELLMARK_DUMP_SKIP="$Skip"
 $env:CELLMARK_DUMP_EVERY=if($Edge){"$Every"}else{"12"}
}
"font=$env:TP_FONT interactive=$Interactive shots=$Shots quiet=$Quiet every=$Every skip=$Skip segment=$env:GCM_FIFO_SEGMENT grace=$env:GCM_PARK_GRACE_MS captureJobs=$CaptureJobs edge=$Edge zeroLabels=$ZeroLabels resc=$Resc rec=$Rec live=$Live sample=$Sample" | Set-Content "$log.settings"
$style=if($Interactive){'Normal'}else{'Hidden'}
"liveEngine=$LiveEngine interpreter=$env:SPU_INTERP_UNLIFTED height=$Height fullscreen=$Fullscreen $sizeReport" | Add-Content "$log.settings"
"smoothFocus=$env:TP_SMOOTH_FOCUS focus=$env:TP_LENS_FOCUS tableReuse=$env:TP_TABLE_REUSE bindReuse=$env:TP_BIND_REUSE mixer=$env:TP_HEAVY_AUDIO peakGuard=$env:TP_AUDIO_PEAK_GUARD recordWork=$RecordWork" | Add-Content "$log.settings"
"packedDepth=$env:TP_DEPTH_ALIAS audioClock=$env:TP_AUDIO_CLOCK scale=$env:TP_AUDIO_GAIN codec=$env:TP_AUDIO_SPU" | Add-Content "$log.settings"
"lateLatch=$([bool]$env:TP_LATE_LATCH) tailWake=$([bool]$env:TP_TAIL_WAKE) legacyGridStencil=$([bool]$env:TP_LEGACY_GRID_STENCIL) legacyPoseBatch=$([bool]$env:TP_LEGACY_POSE_BATCH) legacyColourHold=$([bool]$env:TP_LEGACY_COLOUR_HOLD) legacyLabelSleep=$([bool]$env:TP_LEGACY_LABEL_SLEEP)" | Add-Content "$log.settings"
"parkRetry=$([bool]$env:TP_PARK_RETRY) notifyReader=$env:TP_PATCH_WAKE parkSubmit=$([bool]$env:TP_PARK_SUBMIT) legacyGridDivision=$([bool]$env:TP_LEGACY_GRID_DIV) legacyGridCell=$([bool]$env:TP_LEGACY_GRID_CELL) legacyUnusedSrv=$([bool]$env:TP_LEGACY_UNUSED_SRV) legacyColourBarriers=$([bool]$env:TP_LEGACY_COLOUR_BARRIERS)" | Add-Content "$log.settings"
"highShadows=$env:TP_HIGH_SHADOWS panels=$env:TP_PANEL_VIEW smoothDrops=$env:TP_SMOOTH_DROPS dropsEdge=$env:TP_DROPS_EDGE hkZeroAck=$env:TP_HK_ZERO_ACK hkRetry=$env:TP_HK_RETRY hkAtomic=$env:TP_HK_ATOMIC hkGet=$env:TP_HK_GET hkLoops=$env:TP_HK_COLLISION hkRegions=$env:TP_HK_BLOCKS hkParams=$env:TP_HK_PARAMS drawProgram=$env:TP_HK_DRAW_VP hkSync=$env:TP_HK_SYNC hkLocal=$env:TP_HAVOK_LOCAL_MFC" | Add-Content "$log.settings"
"placement=$env:TP_STAGE_PLACEMENT stageClear=$env:TP_STAGE_CLEAR index16=$env:TP_INDEX16 waterRZ=$env:TP_WATER_RZ reuseCollide=$env:TP_REUSE_COLLIDE havokCache=$env:TP_HAVOK_CACHE overlayMotion=$env:TP_OVERLAY_MOTION retryPair=$env:TP_RETRY_PAIR" | Add-Content "$log.settings"
"flipSignal=$env:TP_FLIP_SIGNAL preciseClock=$env:TP_PRECISE_CLOCK precisePoll=$env:TP_PRECISE_POLL legacyFifoCopy=$($null -ne $env:TP_LEGACY_FIFO_COPY) fullConstants=$($null -ne $env:TP_FULL_CONSTANTS)" | Add-Content "$log.settings"
"outputRate=$env:TP_OUTPUT_RATE pose120=$env:TP_POSE120 vrr=$env:TP_VRR aa=$env:TP_AA frame=$env:TP_OUTPUT_WIDTH/$env:TP_OUTPUT_HEIGHT" | Add-Content "$log.settings"
"pace30=$env:TP_PACE30 pose60=$env:TP_POSE60 interpolate=$env:TP_INTERPOLATE" | Add-Content "$log.settings"
"gridReuse=$env:TP_GRID_REUSE localMfc=$env:TP_LOCAL_MFC drawChunk=$env:TP_DRAW_CHUNK" | Add-Content "$log.settings"
if($Interactive) { "jobLanes=$JobLanes xInputOnly=$XInputOnly timerWaitUs=$env:PS3_USLEEP_WAIT_US profile=$ProfileGrid serialReference=True" | Add-Content "$log.settings" }
"program=$program quietTasks=$env:TP_QUIET_TASKS practice=$Practice unlimitedDrops=$UnlimitedDrops bossAssist=$BossAssist unlimitedMottainaiReach=$UnlimitedMottainaiReach hdArt=$HdArt lineArt=$LineArt enhanced=$Enhanced rumble=$env:TP_RUMBLE cameraMatch=$env:TP_CAMERA_MATCH skipIntro=$SkipIntro" | Add-Content "$log.settings"
"worldMatch=$env:TP_WORLD_MATCH titleSkin=$env:TP_TITLE_SKIN menuHz=$env:TP_MENU_HZ displayGuard=$env:TP_DISPLAY_GUARD waterMotion=$($paired -and $env:TP_WATER_MOTION -ne '0')" | Add-Content "$log.settings"
"seatedSkin=$env:TP_SEATED_SKIN deformSkin=$env:TP_DEFORM_SKIN $waterReport lines=$($env:TP_KINSHI_LINES -ne '0') artPrime=$env:TP_ART_PRIME" | Add-Content "$log.settings"
"pipelines=$env:TP_PSO_WARM returnCamera=$env:TP_RETURN_CAMERA stagePair=$env:TP_STAGE_PAIRS phone=$env:TP_PHONE_MOTION phoneShape=$env:TP_PHONE_SHAPE"| Add-Content "$log.settings"
"sharedCamera=$env:TP_SHARED_CAMERA fragments=$env:TP_STATIC_FRAGMENT coffin=$env:TP_COFFIN_MOTION scenery=$env:TP_SCENERY_CAMERA surfaceCamera=$env:TP_SURFACE_CAMERA sign=$env:TP_SIGN_SKIN score=$env:TP_SCORE_MOTION oilSnapshot=$env:TP_OIL_SNAPSHOT oilPoints=$env:TP_OIL_POINTS oilSurface=$env:TP_OIL_SURFACE stall=$env:TP_STALL_POSE" | Add-Content "$log.settings"
"mfcCache=$env:SPU_MFC_LOOKUP_CACHE interior=$env:TP_GRID_INTERIOR advect=$env:TP_ADVECT_FAST rowWide=$env:TP_ROW_WIDE avx2=$env:TP_TEXTURE_AVX2" | Add-Content "$log.settings"
if ($Interactive) {
    $slot = & "$PSScriptRoot\.tools\python\python.exe" -B -X utf8 "$PSScriptRoot\kit\saves.py" $edition prepare
    if($LASTEXITCODE -or !$slot -or $slot -notmatch '^[A-Za-z0-9][A-Za-z0-9 _-]{0,29}$'){
        throw 'Unable to prepare your save. Open Saves and select another slot or restore a backup.'
    }
    # The working directory is .local/<base>/run. Use a short ASCII path
    # for the upstream runtime, including when the installation path is long.
    $env:PS3_GAMEDATA_ROOT="../../../saves/$slot"
}
$proc = Start-Process -FilePath "$gameRoot\$program" -ArgumentList ('"'+$elf+'"') -WorkingDirectory $run -WindowStyle $style -PassThru -RedirectStandardOutput "$log.out" -RedirectStandardError "$log.err"
if ($Interactive) {
 "pid=$($proc.Id) result=interactive" | Add-Content "$log.settings"
 "Running the offline game in its own window. PID $($proc.Id). Logs at $log"
 if ($env:TP_WAIT_FOR_GAME -eq '1') {
    # The library should back up the save after the game closes.
    $proc.WaitForExit()
    if ($null -ne $proc.ExitCode -and $proc.ExitCode -ne 0) {
        throw "The game exited with code $($proc.ExitCode). See the local game log."
    }
 }
 return
}
