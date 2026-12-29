# Shared by the launcher and the isolated benchmark. Keep comparisons independent.
param(
      [switch]$OriginalFocus,[switch]$NoTableReuse,[switch]$NoBindReuse,[switch]$NoVertexRemap,[switch]$HardClip,[ValidateSet("off","trace","1","2","3","4","5")][string]$MixerMode="5",
      [switch]$LegacyDepth,[switch]$LegacyAudio,[switch]$ReferenceCodec,[switch]$CheckCodec
)
$env:TP_DEPTH_ALIAS=if(!$LegacyDepth){'1'}else{$null}
$env:TP_AUDIO_CLOCK=if(!$LegacyAudio){'1'}else{$null}
$env:TP_AUDIO_GAIN=if(!$LegacyAudio){'0.5'}else{$null}
$env:TP_AUDIO_SPU=if($LegacyAudio -or $ReferenceCodec){$null}elseif($CheckCodec){'check'}else{'1'}
$env:TP_AUDIO_CHECK=$null
$env:AUDIO_RATE=$null
$env:AUDIO_PEAK=$null
$env:AUDIO_WAV=$null
$env:TP_PASS_TRACE=$null
$env:TP_DENSE_SCENES=$null
$env:TP_SMOOTH_FOCUS=if(!$OriginalFocus -and !$LegacyDepth){'1'}else{$null}
$env:TP_TABLE_REUSE=if(!$NoTableReuse){'1'}else{$null}
$env:TP_HEAVY_AUDIO=if($LegacyAudio -or $ReferenceCodec -or $CheckCodec -or $MixerMode -eq 'off'){$null}else{$MixerMode}
$env:TP_AUDIO_PEAK_GUARD=if($HardClip -or $LegacyAudio){$null}else{'1'}
$env:TP_BIND_REUSE=if(!$NoBindReuse){'1'}else{$null}
$env:TP_VERTEX_REMAP=if(!$NoVertexRemap){'1'}else{$null}
