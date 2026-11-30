param([Parameter(Mandatory)][string]$IsoPath,[switch]$MainProcess,[switch]$MainTail,[switch]$MainReady,[switch]$MemstickProcess,[switch]$MemstickRequest,[switch]$StorageCapacity,[switch]$StorageScan,[switch]$StorageMetadata,[switch]$WorkerInit,[switch]$WorkerConstruct,[switch]$ControllerConfig,[switch]$ControllerUpdate,[switch]$SystemPreferences,[switch]$ControllerInput,[switch]$ControllerRead,[switch]$ControllerOptional,[switch]$ControllerRoute,[switch]$ControllerManager,[switch]$ControllerManagerUpdate,[switch]$SoundStateUpdate,[switch]$SoundSelection,[switch]$SoundReconcile,[switch]$SoundTemporaryList,[switch]$SoundContainer,[switch]$SoundContainerLinks,[switch]$SoundListCleanup,[switch]$SoundRecordIteration,[switch]$SoundCollectionRoute,[switch]$SoundCollectionUpdate,[switch]$SoundCollectionClear,[switch]$SoundCollectionPrune,[switch]$SoundCollectionSweep,[switch]$SoundCollectionFinish,[switch]$NextObjectConstruct,[switch]$NextObjectConfigure,[switch]$GeInit,[switch]$GeEdramQuery,[switch]$GuStateReset,[switch]$GuEventFlagCreate,[switch]$GuCallbacks,[switch]$GuStateList,[switch]$GuListSync,[switch]$GuDrawSync,[switch]$GuListStart,[switch]$GuStalledEnqueue,[switch]$GuDither,[switch]$GuDefaults,[switch]$GuBuffers,[switch]$GuDisplayWait,[switch]$GuDisplayAudio,[switch]$GuIdleSemaphore,[switch]$GuNeutralInput,[switch]$MainSecondMetadata,[switch]$MainStorageReturn,[switch]$StorageProtection,[switch]$MainLoopWait,[switch]$MainIdleVblank,[switch]$DisplayReturn,[switch]$GuDepthBuffer,[switch]$GuDisableState,[switch]$GuDepthRange,[switch]$GuScreenOffset,[switch]$GuEnableState,[switch]$GuViewport,[switch]$GuNearFar,[switch]$GuScissor,[switch]$GuRasterDefaults,[switch]$GuTextureDefaults,[switch]$GuFinish,[switch]$GeStallUpdate,[switch]$GeFinishCallback,[switch]$GuFinishReturn,[switch]$GuCompletedSync,[switch]$GuUserCallbacks,[switch]$GuDisplayRequest,[switch]$DisplayFramebuffer,[switch]$MainAfterDisplay,[switch]$MainVblankInput,[switch]$DevModuleReturn,[switch]$SasModuleLoad,[switch]$FramebufferLatch,[switch]$GraphicsArena,[switch]$GraphicsArenaConstruct,[switch]$GraphicsArenaRange,[switch]$GraphicsGlobal,[switch]$GraphicsResourceInit,[switch]$GraphicsPool,[switch]$GraphicsPoolDimensions,[switch]$GraphicsAllocatorHooks,[switch]$GraphicsAllocatorConfig,[switch]$GraphicsObjectAllocate,[switch]$GraphicsObjectDefaults,[switch]$GraphicsVectorSetup,[switch]$GraphicsAngleLibrary,[switch]$GraphicsTangent,[switch]$GraphicsMatrixStore,[switch]$GraphicsOrthographic,[switch]$GraphicsBufferResume,[switch]$DisplayModePeerWait,[switch]$MainAfterModeWait,[switch]$SascoreReturn,[switch]$AtracModuleLoad,[switch]$DisplayModeBufferRequest,[switch]$GraphicsContext4Setup)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
if((Get-FileHash -LiteralPath $IsoPath).Hash -ne '87280DDA6EA5901BABC6025D208254117D03D4F69F1CCFD847531F1FDE8F0E3F'){throw 'Unexpected disc image'}
$out=Join-Path $root 'local/avcodec-load-probe'
if($MainProcess){$out=Join-Path $root 'local/main-process-probe'}
if($GraphicsContext4Setup){$DisplayModeBufferRequest=$true}
if($DisplayModeBufferRequest){$AtracModuleLoad=$true}
if($AtracModuleLoad){$SascoreReturn=$true}
if($SascoreReturn){$MainAfterModeWait=$true}
if($MainAfterModeWait){$DisplayModePeerWait=$true}
if($DisplayModePeerWait){$GraphicsBufferResume=$true}
if($GraphicsBufferResume){$GraphicsOrthographic=$true}
if($GraphicsOrthographic){$GraphicsMatrixStore=$true}
if($GraphicsMatrixStore){$GraphicsTangent=$true}
if($GraphicsTangent){$GraphicsAngleLibrary=$true}
if($GraphicsAngleLibrary){$GraphicsVectorSetup=$true}
if($GraphicsVectorSetup){$GraphicsObjectDefaults=$true}
if($GraphicsObjectDefaults){$GraphicsObjectAllocate=$true}
if($GraphicsObjectAllocate){$GraphicsAllocatorConfig=$true}
if($GraphicsAllocatorConfig){$GraphicsAllocatorHooks=$true}
if($GraphicsAllocatorHooks){$GraphicsPoolDimensions=$true}
if($GraphicsPoolDimensions){$GraphicsPool=$true}
if($GraphicsPool){$GraphicsResourceInit=$true}
if($GraphicsResourceInit){$GraphicsGlobal=$true}
if($GraphicsGlobal){$GraphicsArenaRange=$true}
if($GraphicsArenaRange){$GraphicsArenaConstruct=$true}
if($GraphicsArenaConstruct){$GraphicsArena=$true}
if($GraphicsArena){$FramebufferLatch=$true}
if($FramebufferLatch){$SasModuleLoad=$true}
if($SasModuleLoad){$DevModuleReturn=$true}
if($DevModuleReturn){$MainVblankInput=$true}
if($MainVblankInput){$MainAfterDisplay=$true}
if($MainAfterDisplay){$DisplayFramebuffer=$true}
if($DisplayFramebuffer){$GuDisplayRequest=$true}
if($GuDisplayRequest){$GuUserCallbacks=$true}
if($GuUserCallbacks){$GuCompletedSync=$true}
if($GuCompletedSync){$GuFinishReturn=$true}
if($GuFinishReturn){$GeFinishCallback=$true}
if($GeFinishCallback){$GeStallUpdate=$true}
if($GeStallUpdate){$GuFinish=$true}
if($GuFinish){$GuTextureDefaults=$true}
if($GuTextureDefaults){$GuRasterDefaults=$true}
if($GuRasterDefaults){$GuScissor=$true}
if($GuScissor){$GuNearFar=$true}
if($GuNearFar){$GuViewport=$true}
if($GuViewport){$GuEnableState=$true}
if($GuEnableState){$GuScreenOffset=$true}
if($GuScreenOffset){$GuDepthRange=$true}
if($GuDepthRange){$GuDisableState=$true}
if($GuDisableState){$GuDepthBuffer=$true}
if($GuDepthBuffer){$DisplayReturn=$true}
if($DisplayReturn){$MainIdleVblank=$true}
if($MainIdleVblank){$MainLoopWait=$true}
if($MainLoopWait){$StorageProtection=$true}
if($StorageProtection){$MainStorageReturn=$true}
if($MainStorageReturn){$MainSecondMetadata=$true}
if($MainSecondMetadata){$GuNeutralInput=$true}
if($GuNeutralInput){$GuIdleSemaphore=$true}
if($GuIdleSemaphore){$GuDisplayAudio=$true}
if($GuDisplayAudio){$GuDisplayWait=$true}
if($GuDisplayWait){$GuBuffers=$true}
if($GuBuffers){$GuDefaults=$true}
if($GuDefaults){$GuDither=$true}
if($GuDither){$GuStalledEnqueue=$true}
if($GuStalledEnqueue){$GuListStart=$true}
if($GuListStart){$GuDrawSync=$true}
if($GuDrawSync){$GuListSync=$true}
if($GuListSync){$GuStateList=$true}
if($GuStateList){$GuCallbacks=$true}
if($GuCallbacks){$GuEventFlagCreate=$true}
if($GuEventFlagCreate){$GuStateReset=$true}
if($GuStateReset){$GeEdramQuery=$true}
if($GeEdramQuery){$GeInit=$true}
if($GeInit){$NextObjectConfigure=$true}
if($NextObjectConfigure){$NextObjectConstruct=$true}
if($NextObjectConstruct){$SoundCollectionFinish=$true}
if($SoundCollectionFinish){$SoundCollectionSweep=$true}
if($SoundCollectionSweep){$SoundCollectionPrune=$true}
if($SoundCollectionPrune){$SoundCollectionClear=$true}
if($SoundCollectionClear){$SoundCollectionUpdate=$true}
if($SoundCollectionUpdate){$SoundCollectionRoute=$true}
if($SoundCollectionRoute){$SoundRecordIteration=$true}
if($SoundRecordIteration){$SoundListCleanup=$true}
if($SoundListCleanup){$SoundContainerLinks=$true}
if($SoundContainerLinks){$SoundContainer=$true}
if($SoundContainer){$SoundTemporaryList=$true}
if($SoundTemporaryList){$SoundReconcile=$true}
if($SoundReconcile){$SoundSelection=$true}
if($SoundSelection){$SoundStateUpdate=$true}
if($SoundStateUpdate){$ControllerManagerUpdate=$true}
if($ControllerManagerUpdate){$ControllerManager=$true}
if($ControllerManager){$ControllerRoute=$true}
if($ControllerRoute){$ControllerOptional=$true}
if($ControllerOptional){$ControllerRead=$true}
if($ControllerRead){$ControllerInput=$true}
if($ControllerInput){$SystemPreferences=$true}
if($SystemPreferences){$ControllerUpdate=$true}
if($ControllerUpdate){$ControllerConfig=$true}
if($ControllerConfig){$WorkerConstruct=$true}
if($WorkerConstruct){$WorkerInit=$true}
if($WorkerInit){$StorageMetadata=$true}
if($StorageMetadata){$StorageScan=$true}
if($StorageScan){$StorageCapacity=$true}
if($StorageCapacity){$MemstickRequest=$true}
if($MemstickRequest){$MemstickProcess=$true}
if($MemstickProcess){$MainReady=$true}
if($MainReady){$MainTail=$true}
if($MainTail){$MainProcess=$true;$out=Join-Path $root 'local/main-tail-probe'}
if($MainReady){$out=Join-Path $root 'local/main-ready-probe'}
if($MemstickProcess){$out=Join-Path $root 'local/memstick-process-probe'}
if($MemstickRequest){$out=Join-Path $root 'local/memstick-request-probe'}
if($StorageCapacity){$out=Join-Path $root 'local/storage-capacity-native'}
if($StorageScan){$out=Join-Path $root 'local/storage-scan-native'}
if($StorageMetadata){$out=Join-Path $root 'local/storage-metadata-native'}
if($WorkerInit){$out=Join-Path $root 'local/worker-init-native'}
if($WorkerConstruct){$out=Join-Path $root 'local/worker-construct-native'}
if($ControllerConfig){$out=Join-Path $root 'local/controller-config-native'}
if($ControllerUpdate){$out=Join-Path $root 'local/controller-update-native'}
if($SystemPreferences){$out=Join-Path $root 'local/system-preferences-native'}
if($ControllerInput){$out=Join-Path $root 'local/controller-input-native'}
if($ControllerRead){$out=Join-Path $root 'local/controller-read-native'}
if($ControllerOptional){$out=Join-Path $root 'local/controller-optional-native'}
if($ControllerRoute){$out=Join-Path $root 'local/controller-route-native'}
if($ControllerManager){$out=Join-Path $root 'local/controller-manager-native'}
if($ControllerManagerUpdate){$out=Join-Path $root 'local/controller-manager-update-native'}
if($SoundStateUpdate){$out=Join-Path $root 'local/sound-state-update-native'}
if($SoundSelection){$out=Join-Path $root 'local/sound-selection-native'}
if($SoundReconcile){$out=Join-Path $root 'local/sound-reconcile-native'}
if($SoundTemporaryList){$out=Join-Path $root 'local/sound-temporary-list-native'}
if($SoundContainer){$out=Join-Path $root 'local/sound-container-native'}
if($SoundContainerLinks){$out=Join-Path $root 'local/sound-container-links-native'}
if($SoundListCleanup){$out=Join-Path $root 'local/sound-list-cleanup-native'}
if($SoundRecordIteration){$out=Join-Path $root 'local/sound-record-iteration-native'}
if($SoundCollectionRoute){$out=Join-Path $root 'local/sound-collection-route-native'}
if($SoundCollectionUpdate){$out=Join-Path $root 'local/sound-collection-update-native'}
if($SoundCollectionClear){$out=Join-Path $root 'local/sound-collection-clear-native'}
if($SoundCollectionPrune){$out=Join-Path $root 'local/sound-collection-prune-native'}
if($SoundCollectionSweep){$out=Join-Path $root 'local/sound-collection-sweep-native'}
if($SoundCollectionFinish){$out=Join-Path $root 'local/sound-collection-finish-native'}
if($NextObjectConstruct){$out=Join-Path $root 'local/next-object-construct-native'}
if($NextObjectConfigure){$out=Join-Path $root 'local/next-object-configure-native'}
if($GeInit){$out=Join-Path $root 'local/ge-init-native'}
if($GeEdramQuery){$out=Join-Path $root 'local/ge-edram-query-native'}
if($GuStateReset){$out=Join-Path $root 'local/gu-state-reset-native'}
if($GuEventFlagCreate){$out=Join-Path $root 'local/gu-event-flag-create-native'}
if($GuCallbacks){$out=Join-Path $root 'local/gu-callback-native'}
if($GuStateList){$out=Join-Path $root 'local/gu-state-list-native'}
if($GuListSync){$out=Join-Path $root 'local/gu-list-sync-native'}
if($GuDrawSync){$out=Join-Path $root 'local/gu-draw-sync-native'}
if($GuListStart){$out=Join-Path $root 'local/gu-list-start-native'}
if($GuStalledEnqueue){$out=Join-Path $root 'local/gu-stalled-enqueue-native'}
if($GuDither){$out=Join-Path $root 'local/gu-dither-native'}
if($GuDefaults){$out=Join-Path $root 'local/gu-defaults-native'}
if($GuBuffers){$out=Join-Path $root 'local/gu-buffers-native'}
if($GuDisplayWait){$out=Join-Path $root 'local/gu-display-wait-native'}
if($GuDisplayAudio){$out=Join-Path $root 'local/gu-display-audio-native'}
if($GuIdleSemaphore){$out=Join-Path $root 'local/gu-idle-semaphore-native'}
if($GuNeutralInput){$out=Join-Path $root 'local/gu-neutral-input-native'}
if($MainSecondMetadata){$out=Join-Path $root 'local/main-second-metadata-native'}
if($MainStorageReturn){$out=Join-Path $root 'local/main-storage-return-native'}
if($StorageProtection){$out=Join-Path $root 'local/storage-protection-native'}
if($MainLoopWait){$out=Join-Path $root 'local/main-loop-wait-native'}
if($MainIdleVblank){$out=Join-Path $root 'local/main-idle-vblank-native'}
if($DisplayReturn){$out=Join-Path $root 'local/display-return-native'}
if($GuDepthBuffer){$out=Join-Path $root 'local/gu-depth-buffer-native'}
if($GuDisableState){$out=Join-Path $root 'local/gu-disable-state-native'}
if($GuDepthRange){$out=Join-Path $root 'local/gu-depth-range-native'}
if($GuScreenOffset){$out=Join-Path $root 'local/gu-screen-offset-native'}
if($GuEnableState){$out=Join-Path $root 'local/gu-enable-state-native'}
if($GuViewport){$out=Join-Path $root 'local/gu-viewport-native'}
if($GuNearFar){$out=Join-Path $root 'local/gu-near-far-native'}
if($GuScissor){$out=Join-Path $root 'local/gu-scissor-native'}
if($GuRasterDefaults){$out=Join-Path $root 'local/gu-raster-defaults-native'}
if($GuTextureDefaults){$out=Join-Path $root 'local/gu-texture-defaults-native'}
if($GuFinish){$out=Join-Path $root 'local/gu-finish-native'}
if($GeStallUpdate){$out=Join-Path $root 'local/ge-stall-update-native'}
if($GeFinishCallback){$out=Join-Path $root 'local/ge-finish-callback-native'}
if($GuFinishReturn){$out=Join-Path $root 'local/gu-finish-return-native'}
if($GuCompletedSync){$out=Join-Path $root 'local/gu-completed-sync-native'}
if($GuUserCallbacks){$out=Join-Path $root 'local/gu-user-callbacks-native'}
if($GuDisplayRequest){$out=Join-Path $root 'local/gu-display-request-native'}
if($DisplayFramebuffer){$out=Join-Path $root 'local/display-framebuffer-native'}
if($MainAfterDisplay){$out=Join-Path $root 'local/main-after-display-native'}
if($MainVblankInput){$out=Join-Path $root 'local/main-vblank-input-native'}
if($DevModuleReturn){$out=Join-Path $root 'local/devmodule-return-native'}
if($SasModuleLoad){$out=Join-Path $root 'local/sas-module-load-native'}
if($FramebufferLatch){$out=Join-Path $root 'local/framebuffer-latch-native'}
if($GraphicsArena){$out=Join-Path $root 'local/graphics-arena-native'}
if($GraphicsArenaConstruct){$out=Join-Path $root 'local/graphics-arena-construct-native'}
if($GraphicsArenaRange){$out=Join-Path $root 'local/graphics-arena-range-native'}
if($GraphicsGlobal){$out=Join-Path $root 'local/graphics-global-native'}
if($GraphicsResourceInit){$out=Join-Path $root 'local/graphics-resource-init-native'}
if($GraphicsPool){$out=Join-Path $root 'local/graphics-pool-native'}
if($GraphicsPoolDimensions){$out=Join-Path $root 'local/graphics-pool-dimensions-native'}
if($GraphicsAllocatorHooks){$out=Join-Path $root 'local/graphics-allocator-hooks-native'}
if($GraphicsAllocatorConfig){$out=Join-Path $root 'local/graphics-allocator-config-native'}
if($GraphicsObjectAllocate){$out=Join-Path $root 'local/graphics-object-allocate-native'}
if($GraphicsObjectDefaults){$out=Join-Path $root 'local/graphics-object-defaults-native'}
if($GraphicsVectorSetup){$out=Join-Path $root 'local/graphics-vector-setup-native'}
if($GraphicsAngleLibrary){$out=Join-Path $root 'local/graphics-angle-library-native'}
if($GraphicsTangent){$out=Join-Path $root 'local/graphics-tangent-native'}
if($GraphicsMatrixStore){$out=Join-Path $root 'local/graphics-matrix-store-native'}
if($GraphicsOrthographic){$out=Join-Path $root 'local/graphics-orthographic-native'}
if($GraphicsBufferResume){$out=Join-Path $root 'local/graphics-buffer-resume-native'}
if($DisplayModePeerWait){$out=Join-Path $root 'local/display-mode-peer-native'}
if($MainAfterModeWait){$out=Join-Path $root 'local/main-after-mode-wait-native'}
if($SascoreReturn){$out=Join-Path $root 'local/sascore-return-native'}
if($AtracModuleLoad){$out=Join-Path $root 'local/atrac-module-load-native'}
if($DisplayModeBufferRequest){$out=Join-Path $root 'local/display-mode-buffer-request-native'}
if($GraphicsContext4Setup){$out=Join-Path $root 'local/graphics-context4-setup-native'}
$bin=Join-Path $root 'tools/w64devkit/bin'
$previousPath=$env:PATH;$previousIso=$env:FF4_ISO_PATH
$previousStorage=$env:FF4_MEMSTICK_ROOT
try{
    $env:PATH="$bin;$env:PATH";$env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    New-Item -ItemType Directory -Force $out | Out-Null
    & "$PSScriptRoot/Test-UtilityModules.ps1"
    $extraFlags=@()
    if($StorageCapacity){
        & "$PSScriptRoot/Test-StorageCapacity.ps1"
        $env:FF4_MEMSTICK_ROOT=Join-Path $root 'local/memstick'
        $extraFlags=@('-DFF4_STORAGE_CAPACITY_PROBE')
    }
    if($StorageMetadata){
        & "$PSScriptRoot/Test-StorageMetadata.ps1"
        $extraFlags += '-DFF4_STORAGE_METADATA_PROBE'
    }
    if($ControllerConfig){
        & "$PSScriptRoot/Test-ControllerConfig.ps1"
        $extraFlags += '-DFF4_CONTROLLER_CONFIG_PROBE'
    }
    if($SystemPreferences){
        & "$PSScriptRoot/Test-SystemPreferences.ps1"
        $extraFlags += '-DFF4_SYSTEM_PREFERENCES_PROBE'
    }
    if($ControllerInput){ & "$PSScriptRoot/Test-ControllerSamples.ps1" }
    if($ControllerRead){
        & "$PSScriptRoot/Build-KeyboardInputProbe.ps1"
        $extraFlags += '-DFF4_CONTROLLER_READ_PROBE'
    }
    if($GeEdramQuery){ & "$PSScriptRoot/Test-GeEdram.ps1"; $extraFlags += '-DFF4_GE_EDRAM_QUERY_PROBE' }
    if($GuEventFlagCreate){ & "$PSScriptRoot/Test-EventFlagCreate.ps1"; $extraFlags += '-DFF4_GE_EVENT_FLAG_PROBE' }
    if($GuCallbacks){ & "$PSScriptRoot/Test-GeCallbacks.ps1"; $extraFlags += '-DFF4_GE_CALLBACK_PROBE' }
    if($GuStateList){ & "$PSScriptRoot/Test-GeStateList.ps1"; $extraFlags += '-DFF4_GE_STATE_LIST_PROBE' }
    if($GuListSync){ $extraFlags += '-DFF4_GE_LIST_SYNC_PROBE' }
    if($GuDrawSync){ $extraFlags += '-DFF4_GE_DRAW_SYNC_PROBE' }
    if($GuStalledEnqueue){ & "$PSScriptRoot/Test-GeStalledList.ps1"; $extraFlags += '-DFF4_GE_STALLED_ENQUEUE_PROBE' }
    if($GuDisplayWait){ & "$PSScriptRoot/Test-DisplayMode.ps1"; $extraFlags += '-DFF4_DISPLAY_MODE_WAIT_PROBE' }
    if($GuDisplayAudio){ $extraFlags += '-DFF4_DISPLAY_AUDIO_PROBE' }
    if($GuIdleSemaphore){ & "$PSScriptRoot/Test-IdleSemaphore.ps1"; $extraFlags += '-DFF4_IDLE_SEMAPHORE_PROBE' }
    if($GuNeutralInput){ & "$PSScriptRoot/Test-SemaphoreInputEvent.ps1"; $extraFlags += '-DFF4_NEUTRAL_INPUT_PROBE' }
    if($MainSecondMetadata){ $extraFlags += '-DFF4_SECOND_METADATA_PROBE' }
    if($MainStorageReturn){ $extraFlags += '-DFF4_STORAGE_RETURN_PROBE' }
    if($StorageProtection){ & "$PSScriptRoot/Test-WriteProtection.ps1"; $extraFlags += '-DFF4_STORAGE_PROTECTION_PROBE' }
    if($MainIdleVblank){ & "$PSScriptRoot/Test-IdleVblank.ps1"; $extraFlags += '-DFF4_IDLE_VBLANK_PROBE' }
    if($DisplayReturn){ $extraFlags += '-DFF4_DISPLAY_RETURN_PROBE' }
    $units=Import-Csv -LiteralPath "$root/local/dev-resume-probe/functions.csv"
    if($units.Count -ne 190){throw 'Expected the checked 190-routine DevModule corpus; run Build-DevResumeProbe.ps1 first'}
    Get-Content -LiteralPath "$root/local/dev-resume-probe/functions.csv" | Set-Content -LiteralPath "$out/functions.csv"
    'main_root_object_get,0x088F6A84,0x10' | Add-Content -LiteralPath "$out/functions.csv"
    if($MainProcess){'main_root_process,0x088F74CC,0x1EC' | Add-Content -LiteralPath "$out/functions.csv"}
    if($MainTail){'main_root_tail,0x088F70F0,0x88' | Add-Content -LiteralPath "$out/functions.csv"}
    if($MainReady){
        'main_root_state_zero,0x088F6B30,0x60' | Add-Content -LiteralPath "$out/functions.csv"
        'memstick_device_get,0x088FE4B4,0x10' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($MemstickProcess){'memstick_device_process,0x088FEB8C,0x1DC' | Add-Content -LiteralPath "$out/functions.csv"}
    if($MemstickRequest){'memstick_start_request,0x088FE5AC,0xA0' | Add-Content -LiteralPath "$out/functions.csv"}
    if($StorageScan){
        'memstick_file_scan,0x088FE844,0x348' | Add-Content -LiteralPath "$out/functions.csv"
        'storage_path_build,0x08902310,0x8C' | Add-Content -LiteralPath "$out/functions.csv"
        'string_copy,0x089FFEA8,0x44' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($WorkerInit){'main_worker_flag_set,0x0892B02C,0x10' | Add-Content -LiteralPath "$out/functions.csv"}
    if($WorkerConstruct){
        'worker_object_init,0x0891E60C,0x84' | Add-Content -LiteralPath "$out/functions.csv"
        'worker_object_construct,0x0891E530,0x4C' | Add-Content -LiteralPath "$out/functions.csv"
        'worker_object_base,0x0891DAD8,0x34' | Add-Content -LiteralPath "$out/functions.csv"
        'worker_object_reset,0x0891E500,0x30' | Add-Content -LiteralPath "$out/functions.csv"
        'worker_object_configure,0x0891DBCC,0xD0' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($ControllerConfig){
        'worker_field34_set,0x0891DBAC,0x10' | Add-Content -LiteralPath "$out/functions.csv"
        'worker_field36_set,0x0891DBBC,0x10' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($ControllerUpdate){
        'worker_object_update,0x0891E348,0x1B8' | Add-Content -LiteralPath "$out/functions.csv"
        'worker_system_preferences,0x0891E2C0,0x88' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($ControllerInput){'worker_input_update,0x0891DCFC,0x5C4' | Add-Content -LiteralPath "$out/functions.csv"}
    if($ControllerOptional){
        'system_optional_object_exists,0x0880CC74,0x1C' | Add-Content -LiteralPath "$out/functions.csv"
        'input_optional_object_exists,0x08926828,0x1C' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($ControllerRoute){
        'secondary_optional_object_get,0x08926844,0xC' | Add-Content -LiteralPath "$out/functions.csv"
        'additional_optional_object_exists,0x08928AA0,0x1C' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($ControllerManager){'additional_manager_get,0x08928ABC,0x10' | Add-Content -LiteralPath "$out/functions.csv"}
    if($ControllerManagerUpdate){'additional_manager_update,0x08928ACC,0xC0' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundStateUpdate){'sound_state_update,0x08926FAC,0x6D4' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundSelection){'sound_record_selection,0x0892F52C,0x164' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundReconcile){'sound_record_reconcile,0x08926D00,0x2AC' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundTemporaryList){'sound_temporary_list_construct,0x08A28DCC,0x148' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundContainer){'sound_container_update,0x08A2B480,0x22C' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundContainerLinks){
        'sound_link_next_get,0x08A2B368,0x8' | Add-Content -LiteralPath "$out/functions.csv"
        'sound_container_has_records,0x08A2B370,0x70' | Add-Content -LiteralPath "$out/functions.csv"
        'sound_link_next_set,0x08A2B3FC,0x8' | Add-Content -LiteralPath "$out/functions.csv"
        'sound_container_cursor_reset,0x08A2B45C,0x24' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($SoundListCleanup){
        'sound_temporary_list_clear,0x08A28F14,0xA0' | Add-Content -LiteralPath "$out/functions.csv"
        'sound_temporary_list_cleanup,0x08A28FBC,0xD0' | Add-Content -LiteralPath "$out/functions.csv"
        'manager_free,0x08931530,0x180' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($SoundRecordIteration){'sound_record_iteration,0x08A2B6B4,0x64' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundCollectionRoute){
        'sound_collection_exists,0x08927A00,0x28' | Add-Content -LiteralPath "$out/functions.csv"
        'sound_collection_get,0x08927A28,0x10' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($SoundCollectionUpdate){'sound_collection_update,0x08927E20,0x2F4' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundCollectionClear){'sound_collection_container_clear,0x08A2BED0,0xA0' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundCollectionPrune){'sound_collection_first_prune,0x08A2C230,0xC8' | Add-Content -LiteralPath "$out/functions.csv"}
    if($SoundCollectionSweep){
        'sound_collection_first_record_get,0x08A2BEA0,0x18' | Add-Content -LiteralPath "$out/functions.csv"
        'sound_collection_third_prune,0x08A2C5B0,0xC8' | Add-Content -LiteralPath "$out/functions.csv"
        'sound_collection_second_prune,0x08A2C680,0xC8' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($SoundCollectionFinish){'sound_collection_second_record_get,0x08A2BEB8,0x18' | Add-Content -LiteralPath "$out/functions.csv"}
    if($NextObjectConstruct){
        'next_worker_object_initialize,0x0891EAD0,0xB0' | Add-Content -LiteralPath "$out/functions.csv"
        'next_worker_object_construct,0x0891E724,0x44' | Add-Content -LiteralPath "$out/functions.csv"
    }
    if($NextObjectConfigure){'next_worker_object_configure,0x0891EA0C,0xC4' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GeInit){'ge_initialize,0x08A0E960,0x13C' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuStateReset){'gu_reset_globals,0x08A0FF1C,0x10C' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuListStart){'gu_list_start,0x08A0EA9C,0x268' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuDither){'gu_set_dither,0x08A0F208,0x12C' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuDefaults){ @('gu_patch_divide,0x08A0F334,0x2C','gu_color_material,0x08A0F360,0x28','gu_specular,0x08A0F388,0x2C','gu_texture_scale,0x08A0F3B4,0x44') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GuBuffers){ @('graphics_object_buffer_configure,0x0891E7E4,0x124','gu_draw_buffer,0x08A0F0F0,0x118','gu_display_buffer,0x08A0F578,0x74','gu_display_configure,0x08A0EF4C,0xDC') | Add-Content -LiteralPath "$out/functions.csv" }
    if($MainLoopWait){'main_loop_flag_get,0x088F0CD8,0xC' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuDepthBuffer){'gu_depth_buffer,0x08A0F5EC,0x54' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuDisableState){ @('gu_disable_state,0x08A0F698,0x5C','gu_write_state_command,0x08A0F9D8,0x20C') | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuDepthRange){'gu_screen_offset,0x08A0F7E4,0x3C' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuEnableState){'gu_enable_state,0x08A0F640,0x58' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuViewport){'gu_viewport,0x08A0F714,0xA4' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuNearFar){ @('gu_near_far,0x08A0F7B8,0x2C','gu_write_near_far,0x08A0FBE4,0xA8') | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuScissor){ @('gu_scissor,0x08A0F944,0x3C','gu_write_scissor,0x08A0FDBC,0x80') | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuRasterDefaults){ @('gu_blend_func,0x08A0F980,0x58','gu_depth_func,0x08A0F920,0x24','gu_shade_model,0x08A0F848,0x28','gu_write_shade_model,0x08A0FE3C,0x2C') | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuTextureDefaults){ @('gu_tex_level_mode,0x08A0F89C,0x58','gu_tex_slope,0x08A0F8F4,0x2C','gu_context_field_d4,0x08A0F704,0x10','gu_context_field_d0,0x08A0F6F4,0x10','gu_tex_filter,0x08A0F870,0x2C','gu_front_face,0x08A0F820,0x28','gu_write_front_face,0x08A0FC8C,0x2C') | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuFinish){ @('gu_finish,0x08A0F3F8,0x1C','gu_finish_id,0x08A0ED04,0x248','gu_update_stall,0x08A10028,0x58') | Add-Content -LiteralPath "$out/functions.csv"}
    if($GeStallUpdate){ & "$PSScriptRoot/Test-GeStallUpdate.ps1"; $extraFlags += '-DFF4_GE_STALL_UPDATE_PROBE' }
    if($GeFinishCallback){ & "$PSScriptRoot/Test-GeFinishDispatch.ps1"; $extraFlags += '-DFF4_GE_FINISH_CALLBACK_PROBE'; 'gu_finish_callback,0x08A0FEE8,0x34' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuFinishReturn){ $extraFlags += '-DFF4_GU_FINISH_RETURN_PROBE' }
    if($GuCompletedSync){'gu_sync,0x08A0F49C,0x6C' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuUserCallbacks){'gu_set_callback,0x08A0F460,0x3C' | Add-Content -LiteralPath "$out/functions.csv"}
    if($GuDisplayRequest){'gu_display,0x08A0F508,0x70' | Add-Content -LiteralPath "$out/functions.csv"}
    if($DisplayFramebuffer){ & "$PSScriptRoot/Test-DisplayFramebuffer.ps1"; $extraFlags += '-DFF4_DISPLAY_FRAMEBUFFER_PROBE' }
    if($MainAfterDisplay){ $extraFlags += '-DFF4_MAIN_AFTER_DISPLAY_PROBE' }
    if($MainVblankInput){ & "$PSScriptRoot/Test-VblankInputEvent.ps1"; $extraFlags += '-DFF4_MAIN_VBLANK_INPUT_PROBE' }
    if($DevModuleReturn){ $extraFlags += '-DFF4_DEVMODULE_RETURN_PROBE' }
    if($SasModuleLoad){ $extraFlags += '-DFF4_SAS_MODULE_LOAD_PROBE' }
    if($FramebufferLatch){ $extraFlags += '-DFF4_FRAMEBUFFER_LATCH_PROBE' }
    if($GraphicsArena){ $extraFlags += '-DFF4_GRAPHICS_ARENA_PROBE'; 'graphics_arena_initialize,0x0891E908,0x104' | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsArenaConstruct){ 'graphics_arena_construct,0x08930298,0x118' | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsArenaRange){ @('graphics_arena_range_initialize,0x08930188,0x110','graphics_arena_record_find,0x08930124,0x64','list_head_initialize,0x08930E6C,0x14') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsGlobal){ $extraFlags += '-DFF4_GRAPHICS_GLOBAL_PROBE'; @('graphics_global_initialize,0x08907D5C,0x2B0','graphics_global_cleanup,0x08907C88,0xD4','graphics_global_reset,0x08907C40,0x48','graphics_resource_destroy,0x0891C370,0x4C') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsResourceInit){ @('graphics_resource_initialize,0x0890EF04,0xBC','graphics_resource_list_clear,0x0890EED8,0x2C','resource_list_destroy,0x0892F690,0x4C') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsPool){ 'graphics_pool_construct,0x0890EA74,0x1BC' | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsPoolDimensions){ @('graphics_pool_width,0x0890DAAC,0xC','graphics_dimension_round,0x0890DAB8,0x80','graphics_pool_height,0x0890DB38,0xC','integer_popcount,0x088F8D5C,0x74') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsAllocatorHooks){ @('graphics_allocator_hooks,0x08A100E8,0x44','graphics_aligned_allocator_hooks,0x08A1012C,0x34') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsAllocatorConfig){ @('graphics_allocator_configure_first,0x08A10248,0x3C','graphics_allocator_configure_second,0x08A10284,0x3C','graphics_allocator_configure_record,0x08A10170,0x80','graphics_allocator_inherit_record,0x08A101F0,0x58') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsObjectAllocate){ 'graphics_object_initialize,0x0891C270,0xF8' | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsObjectDefaults){ @('graphics_object_construct,0x0891BD5C,0x40','graphics_object_defaults,0x0891BC40,0x11C') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsVectorSetup){ @('graphics_vector_setup,0x0891B744,0x4FC','graphics_view_angle,0x0891B654,0xF0') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsAngleLibrary){ & "$PSScriptRoot/Test-AngleLibrary.ps1"; @('math_atan2_wrapper,0x08A08BBC,0x164','math_atan2_core,0x08A0966C,0x394','math_isnan_float,0x08A0C320,0x20') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsTangent){ & "$PSScriptRoot/Test-TangentProjection.ps1"; @('math_tan_wrapper,0x08A08B28,0x94','math_tan_core,0x08A0BA24,0x260') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsMatrixStore){ & "$PSScriptRoot/Test-MatrixStorage.ps1"; @('graphics_matrix_store,0x08A17FF8,0x104','graphics_matrix_callback_set,0x08918938,0xC') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsOrthographic){ @('graphics_orthographic,0x0891C08C,0x6C','gu_command_cursor_query,0x08A0F414,0x3C') | Add-Content -LiteralPath "$out/functions.csv" }
    if($GraphicsBufferResume){ 'gu_command_cursor_set,0x08A0F450,0x10' | Add-Content -LiteralPath "$out/functions.csv" }
    if($DisplayModePeerWait){ & "$PSScriptRoot/Test-DisplayModePeer.ps1"; $extraFlags += '-DFF4_DISPLAY_MODE_PEER_PROBE' }
    if($MainAfterModeWait){ $extraFlags += '-DFF4_MAIN_AFTER_MODE_WAIT_PROBE' }
    if($SascoreReturn){ $extraFlags += '-DFF4_SASCORE_RETURN_PROBE' }
    if($AtracModuleLoad){ $extraFlags += '-DFF4_ATRAC_MODULE_LOAD_PROBE' }
    if($DisplayModeBufferRequest){ $extraFlags += '-DFF4_DISPLAY_MODE_BUFFER_REQUEST_PROBE' }
    if($GraphicsContext4Setup){ & "$PSScriptRoot/Test-GuContextSetup.ps1"; $extraFlags += '-DFF4_GRAPHICS_CONTEXT4_SETUP_PROBE' }
    $selected=Import-Csv -LiteralPath "$out/functions.csv"
    if(@($selected | Group-Object name | Where-Object Count -gt 1).Count -or
       @($selected | Group-Object { [Convert]::ToUInt32($_.address.Substring(2),16) } | Where-Object Count -gt 1).Count){
        throw 'Duplicate function name/address in continuation corpus'
    }
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'AVCODEC continuation generation failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE -DFF4_MODULE_CONTRACT -DFF4_AVCODEC_LOAD_PROBE @extraFlags "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/avcodec-load-probe.exe"
    if($LASTEXITCODE -ne 0){throw 'AVCODEC load compilation failed'}
    & "$out/avcodec-load-probe.exe" $elf --dev-resume
    if($LASTEXITCODE -ne 10){throw 'AVCODEC load checkpoint failed'}
}finally{$env:PATH=$previousPath;$env:FF4_ISO_PATH=$previousIso;$env:FF4_MEMSTICK_ROOT=$previousStorage}
