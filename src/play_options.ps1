# Settings shared by the controller build and release verification. Run
# from a fresh shell. The renderer reads many of these switches by presence.
param([Parameter(Mandatory)][bool]$Paired,[Parameter(Mandatory)][bool]$OptimiseSpu,[bool]$Paced=$Paired)
# CPU and command processing do not require an extra visual pose. Keep motion
# smoothing and cadence controls gated separately for native 30 Hz playback.
$ErrorActionPreference='Stop'
$env:TP_SHARED_CAMERA=if($Paired -and $env:TP_WORLD_MATCH -and $env:TP_LEGACY_SHARED_CAMERA -ne '1'){'1'}else{$null}
$env:TP_STATIC_FRAGMENT=if($env:TP_SHARED_CAMERA -and $env:TP_LEGACY_STATIC_FRAGMENT -ne '1'){'1'}else{$null}
$env:TP_SURFACE_CAMERA=if($env:TP_SHARED_CAMERA -and $env:TP_LEGACY_SURFACE_CAMERA -ne '1'){'1'}else{$null}
$env:TP_SCENERY_CAMERA=if($env:TP_SHARED_CAMERA -and $env:TP_LEGACY_SCENERY -ne '1'){'1'}else{$null}
$env:TP_SCORE_MOTION=if($Paired -and $env:TP_CAMERA_MATCH -and $env:TP_LEGACY_SCORE -ne '1'){'1'}else{$null}
$env:TP_COFFIN_MOTION=if($env:TP_SHARED_CAMERA -and $env:TP_LEGACY_COFFIN -ne '1'){'1'}else{$null}
$env:TP_RETURN_CAMERA=if($env:TP_SHARED_CAMERA -and $env:TP_LEGACY_RETURN -ne '1'){'1'}else{$null}
$env:TP_PHONE_MOTION=if($Paired -and $env:TP_DEFORM_SKIN -and $env:TP_LEGACY_PHONE -ne '1'){'1'}else{$null}
$env:TP_PHONE_SHAPE=if($env:TP_PHONE_MOTION -and $env:TP_LEGACY_PHONE_SHAPE -ne '1'){'1'}else{$null}
$env:TP_STAGE_PAIRS=if($Paired -and $env:TP_DISPLAY_GUARD -and $env:TP_LEGACY_STAGE_PAIRS -ne '1'){'1'}else{$null}
$env:TP_SIGN_SKIN=if($Paired -and $env:TP_LEGACY_SIGN -ne '1'){'1'}else{$null}
$env:TP_OIL_SNAPSHOT=if($Paired -and $env:TP_LEGACY_OIL -ne '1'){'1'}else{$null}
$env:TP_OIL_POINTS=$env:TP_OIL_SURFACE=$env:TP_OIL_SNAPSHOT
$env:TP_TEXTURE_AVX2=if($Paced -and $env:TP_LEGACY_TEXTURE_EQUAL -ne '1'){'1'}else{$null}
$env:SPU_MFC_LOOKUP_CACHE=if($Paced -and $OptimiseSpu -and $env:TP_LEGACY_MFC_REGISTRY -ne '1'){'1'}else{$null}
$env:TP_GRID_TEAM=if($Paced -and $OptimiseSpu -and $env:TP_LEGACY_GRID_TEAM -ne '1'){'1'}else{$null}
$env:TP_GRID_INTERIOR=if($Paced -and $OptimiseSpu -and $env:TP_LEGACY_GRID_INTERIOR -ne '1'){'1'}else{$null}
$env:TP_ADVECT_FAST=if($Paced -and $OptimiseSpu -and $env:TP_LEGACY_ADVECT -ne '1'){'1'}else{$null}
$env:TP_ROW_WIDE=if($Paced -and $OptimiseSpu -and $env:TP_LEGACY_ROW_WIDE -ne '1'){'1'}else{$null}
$env:TP_STALL_POSE=if($Paired -and $env:TP_DISPLAY_GUARD -and $env:TP_LEGACY_STALL_POSE -ne '1'){'1'}else{$null}
$env:TP_PANEL_VIEW=if($env:TP_SHARED_CAMERA -and $env:TP_SCORE_MOTION -and $env:TP_LEGACY_PANEL_VIEW -ne '1'){'1'}else{$null}
$env:TP_HK_DRAW_VP=if($Paced -and $env:TP_LEGACY_DRAW_VP -ne '1'){'1'}else{$null}
# Offline checks may request 2 to run reference comparisons or 0 to collect a control.
$useHavok=$Paced -and $OptimiseSpu -and $env:TP_LEGACY_HAVOK -ne '1'
# Share a small recovery correction between the two displayed poses.
# The guest deadline and end pose are unchanged.
$env:TP_RECOVER_SPLIT=if($Paired -and $env:TP_RECOVER_SPLIT -ne '0'){'1'}else{$null}
# Keep the per-lane half-step and display filter choices independent.
$env:TP_SMOOTH_DROPS=if($env:TP_LEGACY_DROPS -ne '1'){'1'}else{$null}
$env:TP_DROPS_EDGE=if($env:TP_SMOOTH_DROPS -and $env:TP_LEGACY_DROP_EDGE -ne '1'){'1'}else{$null}
$env:TP_WATERLINE=if($Paired -and $env:TP_DROPS_EDGE -and $env:TP_LEGACY_WATERLINE -ne '1'){'1'}else{$null}
$env:TP_HK_ATOMIC=if(!$useHavok){$null}elseif($env:TP_HK_ATOMIC -in @('0','2','3')){$env:TP_HK_ATOMIC}else{'1'}
# Use the reviewed SPU retry path automatically. The zero overrides are
# internal controls for comparing against the unmodified event handler.
$env:TP_HK_ZERO_ACK=if($useHavok -and $env:TP_HK_ZERO_ACK -ne '0'){'1'}else{$null}
$env:TP_HK_RETRY=if($env:TP_HK_ZERO_ACK -and $env:TP_HK_RETRY -ne '0'){'1'}else{$null}
foreach($flag in 'TP_HK_COLLISION','TP_HK_BLOCKS','TP_HK_PARAMS','TP_SETUP_UNREGISTER','TP_HK_GET'){
    $current=[Environment]::GetEnvironmentVariable($flag)
    $value=if(!$useHavok){$null}elseif($current -in @('0','2')){$current}else{'1'}
    [Environment]::SetEnvironmentVariable($flag,$value)
}
