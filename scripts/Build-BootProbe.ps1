$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
if ((Get-FileHash $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D') { throw 'Unreviewed executable' }
$out = Join-Path $root 'local/boot-probe'
New-Item -ItemType Directory -Force $out | Out-Null
# Reviewed entry routine, user thread through its tail blocks, and first heap
# helper. This remains a narrow diagnostic translation, not a full corpus.
@(
    'name,address,size'
    'module_start,0x089FE9B0,0x120'
    'user_main,0x089FEAD0,0x2E8'
    'startup_heap,0x089FEED0,0xF0'
    'byte_fill,0x089FFD2C,0x34'
    'callback_register,0x089FF368,0xA4'
    'startup_leaf,0x08A0C804,0x8'
    'game_entry,0x088F0DB8,0x20C'
    'startup_wrapper,0x08A06AA0,0x1C'
    'startup_callbacks,0x08A06974,0x12C'
    'initializer_08809350,0x08809350,0x8C'
    'initializer_088158A4,0x088158A4,0x8C'
    'initializer_0881F204,0x0881F204,0x84'
    'object_setup_0892F794,0x0892F794,0x48'
    'object_link_0892F750,0x0892F750,0x44'
    'startup_link_08A067C8,0x08A067C8,0x54'
    'initializer_0882BF50,0x0882BF50,0x64'
    'initializer_0888FC38,0x0888FC38,0x30'
    'array_wrapper_08A06DB0,0x08A06DB0,0x44'
    'array_setup_08A06B5C,0x08A06B5C,0x20C'
    'array_element_08A2842C,0x08A2842C,0x10'
    'initializer_088EA740,0x088EA740,0x64'
    'initializer_088ECDB8,0x088ECDB8,0x9C'
    'initializer_088EDE68,0x088EDE68,0x13C'
    'initializer_0890F65C,0x0890F65C,0x4C'
    'initializer_08905CCC,0x08905CCC,0xD60'
    'initializer_089FA4C0,0x089FA4C0,0x54'
    'format_wrapper,0x089FF284,0x7C'
    'format_select,0x08A00AA0,0xF0'
    'format_integer,0x08A02530,0x14E8'
    'decode_character,0x08A05C38,0x604'
    'byte_copy,0x089FFA28,0x40'
    'string_length,0x089FFEEC,0x24'
    'format_emit,0x08A023D4,0x15C'
    'string_append,0x089FFE18,0x5C'
    'print_wrapper,0x089FF224,0x60'
    'write_adapter,0x089FEFC0,0xA4'
    'game_memory_setup,0x089310D4,0x120'
    'aligned_alloc_wrapper,0x089FF4B8,0x28'
    'aligned_alloc,0x08A04790,0x1CC'
    'libc_alloc,0x08A03D00,0x634'
    'allocator_lock,0x08A04988,0x3C'
    'allocator_unlock,0x08A049C4,0x34'
    'heap_extend,0x08A03A18,0x2E8'
    'sbrk_wrapper,0x08A05BE4,0x54'
    'manager_enable,0x0893109C,0x38'
    'manager_block_init,0x08930E54,0x18'
    'manager_block_link,0x08930E80,0x178'
    'manager_lock_init,0x08931920,0x3C'
    'malloc_wrapper,0x089FF4E0,0x24'
    'game_memory_check,0x089311F4,0x70'
    'manager_lock,0x089319DC,0x38'
    'manager_unlock,0x0893195C,0x34'
    'startup_objects,0x088F68C4,0x15C'
    'startup_object_construct,0x088F6774,0x150'
    'manager_allocation_mode,0x089312C0,0x2C'
    'manager_allocate,0x089312EC,0x244'
    'manager_block_unlink,0x08930FF8,0x70'
    'object_node_pool,0x08A285A4,0x148'
    'pool_initialize,0x0893088C,0x11C'
    'pool_take,0x08930A6C,0xA0'
    'object_mutex_construct,0x08931E08,0x8C'
    'object_lwmutex_construct,0x089322EC,0x4C'
    'startup_sample_buffer,0x088F8A58,0xAC'
    'startup_device_objects,0x088FE328,0x164'
    'device_callback_construct,0x088FE26C,0xBC'
    'startup_system_callbacks,0x088F0D0C,0xAC'
    'startup_thread_group,0x089324E0,0x6C'
    'startup_thread_create,0x0893241C,0xC4'
    'device_worker_entry,0x08932CD4,0x30'
    'device_worker_initialize,0x0891D470,0x84'
    'device_worker_construct,0x0891D358,0x118'
    'object_semaphore_construct,0x0893213C,0x3C'
    'device_worker_get,0x0891D510,0xC'
    'device_worker_process,0x0891D784,0x354'
    'object_sync_lock,0x08931F54,0x68'
    'object_sync_unlock,0x08931FBC,0x68'
    'object_semaphore_lock,0x08932194,0x44'
    'object_semaphore_unlock,0x089321D8,0x40'
    'worker_sleep_wrapper,0x0893276C,0x80'
    'sound_worker_entry,0x08932DCC,0x9C'
    'sound_state_initialize,0x0892C2F8,0xEC'
    'sound_object_construct,0x0892BF90,0x368'
    'sound_slot_construct,0x088F7D5C,0x50'
    'sound_slot_base_construct,0x0892FAE4,0x50'
    'sound_slot_link,0x0892FA6C,0x78'
    'sound_slot_reset,0x0892FC64,0x80'
    'sound_volume_set,0x0892BE40,0xB0'
    'sound_stream_volume_set,0x0892BEF0,0xA0'
    'sound_stream_present,0x0892AFAC,0x68'
    'object_lwmutex_lock,0x089323DC,0x40'
    'object_lwmutex_unlock,0x08932338,0x40'
    'sound_subworker_setup,0x08928E98,0xE0'
    'sound_subworker_construct,0x08928D60,0x138'
    'sound_subworker_mode,0x08928CA8,0xB8'
    'object_kernel_mutex_construct,0x0893202C,0x40'
    'object_kernel_mutex_lock,0x089320AC,0x48'
    'object_kernel_mutex_unlock,0x089320F4,0x48'
    'sound_pool_initialize,0x0892666C,0x1BC'
    'sound_vector_state_construct,0x0892661C,0x50'
    'sound_node_container_construct,0x08A2B210,0x158'
    'sound_node_container_pool,0x08A2B144,0xB0'
    'sound_pool_node_construct,0x08A2B1F4,0x1C'
    'sound_record_state_initialize,0x08928930,0x170'
    'sound_index_pool_initialize,0x0892811C,0xBC'
    'sound_record_object_construct,0x0892FE14,0x44'
    'sound_collection_initialize,0x08927910,0xF0'
    'sound_collection_construct,0x08927680,0x290'
    'sound_collection_a_construct,0x08A2BAC8,0x148'
    'sound_collection_b_construct,0x08A2BC10,0x148'
    'sound_collection_c_construct,0x08A2BD58,0x148'
    'sound_main_get,0x0892DBA8,0xC'
    'sound_main_process,0x0892D8BC,0xDC'
    'sound_process_device_requests,0x0892C3E4,0x88'
    'device_worker_present,0x0891D4F4,0x1C'
    'device_worker_request,0x0891D51C,0xB4'
    'thread_table_id,0x08932610,0x28'
    'startup_thread_status_group,0x089325B0,0x60'
    'startup_thread_status,0x0893254C,0x64'
) | Set-Content "$out/functions.csv"
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/discover-leaf-initializers.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/discover-leaf-initializers.exe"
if ($LASTEXITCODE -ne 0) { throw 'Leaf discovery build failed' }
& "$out/discover-leaf-initializers.exe" --self-test
if ($LASTEXITCODE -ne 0) { throw 'Leaf discovery tests failed' }
& "$out/discover-leaf-initializers.exe" $elf "$out/leaf-initializers.csv"
if ($LASTEXITCODE -ne 0) { throw 'Leaf discovery failed' }
$existing = @{}
Import-Csv "$out/functions.csv" | ForEach-Object { $existing[[Convert]::ToUInt32($_.address,16)] = $true }
Import-Csv "$out/leaf-initializers.csv" | ForEach-Object {
    if (-not $existing.ContainsKey([Convert]::ToUInt32($_.address,16))) {
        "$($_.name),$($_.address),$($_.size)" | Add-Content "$out/functions.csv"
    }
}
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/boot-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Probe compilation failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-version-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-version-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Version test compilation failed' }
& "$out/test-version-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Version tests failed' }
& "$out/boot-probe.exe" $elf --baseline
if ($LASTEXITCODE -ne 10) { throw 'Baseline execution changed' }
& "$out/boot-probe.exe" $elf
$result = $LASTEXITCODE
if ($result -ne 10) { throw "Unexpected diagnostic exit: $result" }
Write-Output 'Diagnostic stopped. Exit 10 means incomplete execution, never title-screen success.'
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread test compilation failed' }
& "$out/test-thread-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread tests failed' }
& "$out/boot-probe.exe" $elf --threads
if ($LASTEXITCODE -ne 10) { throw 'Dormant-thread probe changed unexpectedly' }
& "$out/boot-probe.exe" $elf --run-thread
if ($LASTEXITCODE -ne 10) { throw 'Thread execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-start.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-start.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread start test compilation failed' }
& "$out/test-thread-start.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread start tests failed' }
& "$out/boot-probe.exe" $elf --heap
if ($LASTEXITCODE -ne 10) { throw 'Heap probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-user-memory.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-user-memory.exe"
if ($LASTEXITCODE -ne 0) { throw 'Allocator test compilation failed' }
& "$out/test-user-memory.exe"
if ($LASTEXITCODE -ne 0) { throw 'Allocator tests failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-stdio-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-stdio-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Stdout test compilation failed' }
& "$out/test-stdio-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Stdout tests failed' }
& "$out/boot-probe.exe" $elf --stdout
if ($LASTEXITCODE -ne 10) { throw 'Stdout probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-interrupt-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-interrupt-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Interrupt test compilation failed' }
& "$out/test-interrupt-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Interrupt tests failed' }
& "$out/boot-probe.exe" $elf --allocator
if ($LASTEXITCODE -ne 10) { throw 'Allocator execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-lwmutex-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-lwmutex-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Lightweight mutex test compilation failed' }
& "$out/test-lwmutex-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Lightweight mutex tests failed' }
& "$out/boot-probe.exe" $elf --mutex
if ($LASTEXITCODE -ne 10) { throw 'Mutex execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-callback-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-callback-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback test compilation failed' }
& "$out/test-callback-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback tests failed' }
& "$out/boot-probe.exe" $elf --callbacks
if ($LASTEXITCODE -ne 10) { throw 'Callback execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-memstick-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-memstick-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Memory Stick test compilation failed' }
& "$out/test-memstick-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Memory Stick tests failed' }
& "$out/boot-probe.exe" $elf --memstick
if ($LASTEXITCODE -ne 10) { throw 'Memory Stick execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-system-callback-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-system-callback-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'System callback test compilation failed' }
& "$out/test-system-callback-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'System callback tests failed' }
& "$out/boot-probe.exe" $elf --system-callbacks
if ($LASTEXITCODE -ne 10) { throw 'System callback execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-worker-threads.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-worker-threads.exe"
if ($LASTEXITCODE -ne 0) { throw 'Worker test compilation failed' }
& "$out/test-worker-threads.exe"
if ($LASTEXITCODE -ne 0) { throw 'Worker tests failed' }
& "$out/boot-probe.exe" $elf --workers
if ($LASTEXITCODE -ne 10) { throw 'Worker execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-priority-handoff.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-priority-handoff.exe"
if ($LASTEXITCODE -ne 0) { throw 'Priority handoff test compilation failed' }
& "$out/test-priority-handoff.exe"
if ($LASTEXITCODE -ne 0) { throw 'Priority handoff tests failed' }
& "$out/boot-probe.exe" $elf --handoff
if ($LASTEXITCODE -ne 10) { throw 'Priority handoff execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-semaphore-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-semaphore-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Semaphore test compilation failed' }
& "$out/test-semaphore-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Semaphore tests failed' }
& "$out/boot-probe.exe" $elf --semaphores
if ($LASTEXITCODE -ne 10) { throw 'Semaphore execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-kernel-mutex-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-kernel-mutex-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Kernel mutex test compilation failed' }
& "$out/test-kernel-mutex-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Kernel mutex tests failed' }
& "$out/boot-probe.exe" $elf --kernel-mutexes
if ($LASTEXITCODE -ne 10) { throw 'Kernel mutex execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-arguments.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-arguments.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread argument test compilation failed' }
& "$out/test-thread-arguments.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread argument tests failed' }
& "$out/boot-probe.exe" $elf --thread-args
if ($LASTEXITCODE -ne 10) { throw 'Thread argument execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-wakeup.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-wakeup.exe"
if ($LASTEXITCODE -ne 0) { throw 'Wakeup test compilation failed' }
& "$out/test-thread-wakeup.exe"
if ($LASTEXITCODE -ne 0) { throw 'Wakeup tests failed' }
& "$out/boot-probe.exe" $elf --wakeups
if ($LASTEXITCODE -ne 10) { throw 'Wakeup execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-delay.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-delay.exe"
if ($LASTEXITCODE -ne 0) { throw 'Delay test compilation failed' }
& "$out/test-thread-delay.exe"
if ($LASTEXITCODE -ne 0) { throw 'Delay tests failed' }
& "$out/boot-probe.exe" $elf --timed-waits
if ($LASTEXITCODE -ne 10) { throw 'Timed wait execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-vblank-wait.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-vblank-wait.exe"
if ($LASTEXITCODE -ne 0) { throw 'Vblank test compilation failed' }
& "$out/test-vblank-wait.exe"
if ($LASTEXITCODE -ne 0) { throw 'Vblank tests failed' }
& "$out/boot-probe.exe" $elf --vblank-waits
if ($LASTEXITCODE -ne 10) { throw 'Vblank execution probe failed' }
& "$PSScriptRoot/Build-VfpuProbe.ps1"
& "$out/boot-probe.exe" $elf --vfpu-threads
if ($LASTEXITCODE -ne 10) { throw 'VFPU thread execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-exit-status.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-exit-status.exe"
if ($LASTEXITCODE -ne 0) { throw 'Exit-status test compilation failed' }
& "$out/test-thread-exit-status.exe"
if ($LASTEXITCODE -ne 0) { throw 'Exit-status tests failed' }
& "$out/boot-probe.exe" $elf --exit-status
if ($LASTEXITCODE -ne 10) { throw 'Exit-status execution probe failed' }
