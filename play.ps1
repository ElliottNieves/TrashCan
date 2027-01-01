# Start the visible local offline build in a child shell to isolate its environment.
param([switch]$TemplateRenderer,[switch]$XInputOnly,[switch]$Diagnostics,[switch]$RecordWork,[switch]$Fullscreen,[switch]$ProfileGrid,
      [switch]$LegacyHostTiming,[switch]$LegacySpu,[ValidateRange(0,4096)][int]$DrawChunk=0,
      [ValidateRange(30,1000)][int]$FrameRate=60,[switch]$UnlimitedFPS,
      [switch]$Pose120,[switch]$DetailedFPS,[switch]$VRR,[switch]$Stretch,
      [ValidateSet("Off","FXAA","SMAA","MSAA2x","MSAA4x")][string]$AntiAliasing="Off",
      [switch]$Unpaced,[switch]$Pose60,[switch]$Interpolate,[switch]$Practice,
      [switch]$BreakOnLanding,[switch]$PersistentFire,[switch]$DryDecomposition,[switch]$InvincibleMottainai,[switch]$UnlimitedMottainaiReach,[switch]$NoBlur,
      [switch]$UnlimitedDrops,[switch]$BossAssist,[switch]$HdArt,[switch]$LineArt,[switch]$Enhanced,[switch]$HighShadows,[switch]$Rumble,[switch]$SkipIntro,[switch]$CheckLaunch,
      [switch]$OriginalFocus,[switch]$NoTableReuse,[switch]$NoBindReuse,[switch]$NoVertexRemap,[switch]$HardClip,[ValidateSet("off","trace","1","2","3","4","5")][string]$MixerMode="5",
      [switch]$LegacyDepth,[switch]$LegacyAudio,[switch]$ReferenceCodec,
      [ValidateRange(540,2400)][int]$Height=2160,[ValidateRange(0,7680)][int]$Width=0,
      [ValidateRange(1,12)][int]$JobLanes=10)
$ErrorActionPreference='Stop'
if(($HdArt -and $LineArt) -or ($Enhanced -and ($HdArt -or $LineArt))){throw 'Choose only one UI pack.'}
if (!$CheckLaunch -and (Get-Process -Name TrashCan,TrashCanGame,TrashCanPlayer,TPPractice -ErrorAction SilentlyContinue)) {
    throw 'TrashCan is already running. Switch to the existing window.'
}
# Only the host display changes. The guest and simulation remain paced.
$env:TP_OUTPUT_RATE=$null
if($UnlimitedFPS -and $PSBoundParameters.ContainsKey('FrameRate')){throw 'Choose either -FrameRate or -UnlimitedFPS.'}
if($UnlimitedFPS){
    $env:TP_OUTPUT_RATE='0'
    $Pose120=$true
}elseif($PSBoundParameters.ContainsKey('FrameRate')){
    $env:TP_OUTPUT_RATE="$FrameRate"
    $Pose60=$FrameRate -gt 30
    $Pose120=$FrameRate -gt 30 -and $FrameRate -ne 60
}
if($Pose120){$Pose60=$true}
$env:TP_DETAILED_FPS=if($DetailedFPS){'1'}else{$null}
$env:TP_POSE120=if($Pose120){'1'}else{$null}
if($Stretch){Write-Verbose 'Legacy Stretch is ignored. The game always fits a centred 16:9 picture inside the display.'}
$env:TP_VRR=if($VRR){'1'}else{$null}
$env:TP_AA=$AntiAliasing
$options=@()
# Leave explicit JobLanes overrides alone on small CPUs.
if(!$PSBoundParameters.ContainsKey('JobLanes') -and !$LegacySpu){$options+='-AutoLanes'}
if($Practice){$options+='-Practice'}
if($UnlimitedDrops){$options+='-UnlimitedDrops'}
if($BossAssist){$options+='-BossAssist'}
if($NoBlur){$options+='-NoBlur'}
if($BreakOnLanding){$options+='-BreakOnLanding'}
if($PersistentFire){$options+='-PersistentFire'}
if($DryDecomposition){$options+='-DryDecomposition'}
if($InvincibleMottainai){$options+='-InvincibleMottainai'}
if($UnlimitedMottainaiReach){$options+='-UnlimitedMottainaiReach'}
if($HdArt){$options+='-HdArt'}
if($LineArt){$options+='-LineArt'}
if($Enhanced){$options+='-Enhanced'}
if($HighShadows){$options+='-HighShadows'}
if($SkipIntro){$options+='-SkipIntro'}
if($CheckLaunch){$options+='-CheckLaunch'}
if($Rumble){$options+='-Rumble'}
if($Pose60 -and ($Interpolate -or $Unpaced -or $LegacyHostTiming -or $TemplateRenderer)){
    throw 'Pose60 requires paced live rendering and its own geometry path.'
}
if($RecordWork){
    if(!$Pose60){throw 'Use -RecordWork with -Pose60 for paired geometry and SPU samples'}
    $options+='-RecordWork'
}
if($Pose60){$options+='-Pose60'}
if($Interpolate -and ($Unpaced -or $LegacyHostTiming -or $TemplateRenderer)){
    throw 'Interpolation requires the paced live renderer.'
}
if(!$Unpaced -and !$LegacyHostTiming -and !$PSBoundParameters.ContainsKey('DrawChunk')){
    $DrawChunk=160
    $options+='-AdaptiveChunk'
}
$options+='-MixerMode',$MixerMode
if($OriginalFocus){$options+='-OriginalFocus'}
if($HardClip){$options+='-HardClip'}
if($NoBindReuse){$options+='-NoBindReuse'}
if($NoVertexRemap){$options+='-NoVertexRemap'}
if($NoTableReuse){$options+='-NoTableReuse'}
if($LegacyDepth){$options+='-LegacyDepth'}
if($LegacyAudio){$options+='-LegacyAudio'}
if($ReferenceCodec){$options+='-ReferenceCodec'}
if($Unpaced){$options+='-Unpaced'}
if($Interpolate){$options+='-Interpolate'}
if (!$TemplateRenderer) {
    $options+='-LiveEngine','-Width',"$Width",'-Height',"$Height",'-DrawChunk',"$DrawChunk"
    if($Fullscreen) { $options+='-Fullscreen' }
}
if ($Diagnostics) { $options+='-CaptureJobs','-Sample' }
if ($XInputOnly) { $options+='-XInputOnly' }
if ($ProfileGrid) { $options+='-ProfileGrid' }
if ($LegacyHostTiming) { $options+='-LegacyHostTiming' }
if ($LegacySpu) { $options+='-LegacySpu' }
# Explorer may have no PowerShell 7 installation or developer PATH. Preserve
# the caller's host and keep the game-specific environment in its own shell.
$shell=if ($PSVersionTable.PSEdition -eq 'Core'){'pwsh.exe'}else{'powershell.exe'}
& (Join-Path $PSHOME $shell) -NoLogo -NoProfile -NonInteractive -File "$PSScriptRoot/smoke.ps1" -Interactive -Resc -Rec -Edge -Live -Quiet -JobLanes $JobLanes -Every 90 -Shots 60 @options
if ($LASTEXITCODE) {throw 'The launcher failed.'}
