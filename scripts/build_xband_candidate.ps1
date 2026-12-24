param([ValidatePattern('^DoomSNESRecomp-[a-z0-9-]+-test\.exe$')][string]$Name='DoomSNESRecomp-ingame-vote-test.exe',
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='xband-ingame-vote-20261024',
      [string]$ExpectedVersion='')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment'
$evidence=Join-Path $root "build-evidence/$EvidenceName"
New-Item -ItemType Directory -Force $evidence | Out-Null
$candidate=Join-Path $build $Name
if(Get-Process -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $candidate}){throw 'Close the candidate before rebuilding it'}
$env:PATH='C:\msys64\mingw64\bin;'+$env:PATH
# Refresh generated rules without linking/replacing the playable executable.
& cmake -S $root -B $build *> (Join-Path $evidence 'candidate-configure.log')
if($LASTEXITCODE -ne 0){throw 'Candidate configuration failed'}
$cacheLines=Get-Content (Join-Path $build 'CMakeCache.txt')
$versionEntry=$cacheLines | Where-Object {$_ -match '^SNESRECOMP_BUILD_VERSION:STRING='} | Select-Object -First 1
$version=if($versionEntry){($versionEntry -split '=',2)[1]}else{''}
if($ExpectedVersion -and $version -ne $ExpectedVersion){throw "Candidate version is '$version', expected '$ExpectedVersion'"}
$iceEnabled=($cacheLines | Where-Object {$_ -eq 'RNET_ENABLE_ICE:BOOL=ON'}).Count -gt 0
$fixtureEntry=$cacheLines | Where-Object {$_ -match '^DOOM_XBAND_TEST_IDENTITY_FILE:FILEPATH=.+$'} | Select-Object -First 1
if($fixtureEntry -and $Name -notlike '*-fixture-*-test.exe'){throw 'A fixture identity requires an explicitly named fixture executable'}
$lines=Get-Content (Join-Path $build 'build.ninja')
$rule=@($lines | Where-Object {$_ -match '^build DoomSNESRecomp.exe:'})
if($rule.Count -ne 1){throw 'Expected one executable link rule'}
$objects=(($rule[0] -replace '^build DoomSNESRecomp.exe: \S+ ','') -split '\s\|\s',2)[0]
$index=[Array]::IndexOf($lines,$rule[0])
$libraries=($lines[($index+1)..($index+8)] | Where-Object {$_ -match '^  LINK_LIBRARIES = '}) -replace '^  LINK_LIBRARIES = ',''
if(-not $objects -or -not $libraries -or $objects.Contains('$')){throw 'Unsupported candidate link rule'}
$targets=@($objects -split '\s+')+@($libraries -split '\s+' | Where-Object {$_ -match '\.a$'} | Select-Object -Unique)
& cmake --build $build --target @targets -j 3 *> (Join-Path $evidence 'candidate-objects.log')
if($LASTEXITCODE -ne 0){throw 'Candidate object/library build failed'}
$response=Join-Path $evidence 'candidate-link.rsp'
[IO.File]::WriteAllText($response,$objects+"`n"+$libraries)
Push-Location $build
try {
    # Compiler warnings on stderr must not replace the actual linker exit code.
    $ErrorActionPreference='Continue'
    & C:\msys64\mingw64\bin\c++.exe -O3 -DNDEBUG '-flto=3' -fno-fat-lto-objects -mwindows -static ('@'+$response) -o $Name 1> (Join-Path $evidence 'candidate-link.log') 2> (Join-Path $evidence 'candidate-link.stderr.log')
    $linkCode=$LASTEXITCODE
    $ErrorActionPreference='Stop'
    $linkCode | Set-Content (Join-Path $evidence 'candidate-link.exit.txt')
    if($linkCode -ne 0){throw "Candidate link failed: $linkCode"}
} finally {Pop-Location}
@{candidate=$candidate;version=$version;iceEnabled=$iceEnabled;sha256=(Get-FileHash -LiteralPath $candidate).Hash;defaultPlayableSha256=(Get-FileHash (Join-Path $build 'DoomSNESRecomp.exe')).Hash} |
    ConvertTo-Json | Tee-Object (Join-Path $evidence 'candidate-build.json')
