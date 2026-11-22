$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/controller-samples-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-samples.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-samples.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller sample test compilation failed'}
    & "$out/test-controller-samples.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller sample tests failed'}
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-scheduling.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-scheduling.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller scheduling test compilation failed'}
    & "$out/test-controller-scheduling.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller scheduling tests failed'}
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-read.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-read.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller read test compilation failed'}
    & "$out/test-controller-read.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller read tests failed'}
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-wait.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-wait.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller wait test compilation failed'}
    & "$out/test-controller-wait.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller wait tests failed'}
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-timer-ties.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-timer-ties.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller timer tie test compilation failed'}
    & "$out/test-controller-timer-ties.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller timer tie tests failed'}
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-joint-event.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-joint-event.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller joint-event test compilation failed'}
    & "$out/test-controller-joint-event.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller joint-event tests failed'}
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-idle-read.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-idle-read.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller idle-read test compilation failed'}
    & "$out/test-controller-idle-read.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller idle-read tests failed'}
}finally{$env:PATH=$previous}
