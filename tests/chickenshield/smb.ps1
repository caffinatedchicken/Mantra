# SPDX-License-Identifier: GPL-3.0-or-later
# Negative control on disposable Windows CI: distinguish an application TCP
# rule from the actual Windows network-drive I/O path.
param($Guard,$Client,$Root,[int]$OtherIndex,$Listeners)
$ErrorActionPreference='Stop'
$share='MANTRAfixture'+$PID
$dir=Join-Path $Root 'share'
$expected='MANTRA network drive fixture'
$letter=(68..90 | ForEach-Object { [char]$_ } | Where-Object { !(Test-Path ("${_}:\")) } | Select-Object -Last 1)
if (!$letter) { throw 'No available test drive letter' }
$path="\\127.0.0.1\$share"
$drive="${letter}:"
$mapped=$false
$shared=$false
$smbServer=$null
New-Item -ItemType Directory $dir | Out-Null
Copy-Item tests/mix-silence.flac (Join-Path $dir 'track.flac')
$env:MANTRA_TEST_TRACK_HASH=(Get-FileHash tests/mix-silence.flac).Hash.ToLowerInvariant()
[IO.File]::WriteAllText((Join-Path $dir 'fixture.txt'),$expected)
try {
    $identity=[Security.Principal.WindowsIdentity]::GetCurrent().Name
    $password='Mn!'+[guid]::NewGuid().ToString('N')+'9'
    New-SmbShare -Name $share -Path $dir -ReadAccess $identity -ErrorAction Stop | Out-Null
    $shared=$true
    & net.exe use $drive $path /persistent:no
    if ($LASTEXITCODE) { throw 'Network drive mapping failed' }
    $mapped=$true
    $classify=Join-Path $Root 'source-check.exe'
    & cl.exe /nologo tests/chickenshield/source.c "/Fe:$classify"
    if ($LASTEXITCODE) { throw 'Source classification check failed to compile' }
    & $classify "$drive\track.flac" "$path\track.flac"
    if ($LASTEXITCODE) { throw 'Source classification disagrees with Windows test mapping' }
    & $Guard remove
    if ($LASTEXITCODE) { throw 'Could not clear previous fixture policy' }
    foreach ($file in ("$drive\fixture.txt","$path\fixture.txt")) {
        & $Client read-file $file
        if ($LASTEXITCODE) { throw "SMB fixture failed before installing any filters: $file" }
    }
    & $Guard $Client $OtherIndex
    if ($LASTEXITCODE) { throw 'Could not apply direct-socket policy' }
    foreach ($file in ("$drive\fixture.txt","$path\fixture.txt")) {
        & $Client read-file $file
        if ($LASTEXITCODE -eq 0) { Write-Output "Off-interface file remained readable: $file" }
        elseif ($LASTEXITCODE -eq 5) { Write-Output "File unavailable with the process filter applied: $file" }
        else { throw "Unexpected SMB test client exit $LASTEXITCODE" }
    }
    python -m pip install --quiet impacket==0.13.0
    if ($LASTEXITCODE) { throw 'Isolated SMB server dependency failed' }
    $python=(Get-Command python.exe).Source
    $si=[Diagnostics.ProcessStartInfo]::new($python,"`"$PSScriptRoot/share_fixture.py`" `"$dir`" $share")
    $si.UseShellExecute=$false
    $si.RedirectStandardInput=$true
    $si.RedirectStandardOutput=$true
    $smbServer=[Diagnostics.Process]::Start($si)
    $smbServer.StandardInput.WriteLine($password)
    $ready=$smbServer.StandardOutput.ReadLineAsync()
    if (!$ready.Wait(12000) -or $ready.Result -ne 'ready') { throw 'SMB test server did not start' }
    $bound=Join-Path $Root 'bound-smb.exe'
    Push-Location "$PSScriptRoot/smbclient"
    try {
        go build -mod=mod -o $bound .
        if ($LASTEXITCODE) { throw 'Bound SMB fixture build failed' }
    } finally { Pop-Location }
    $loop=(Get-NetIPAddress -IPAddress '127.0.0.1').InterfaceIndex
    & $Guard $bound $loop
    if ($LASTEXITCODE) { throw 'Could not restrict SMB client' }
    $password | & $bound $loop '127.0.0.1' 1445 $share
    if ($LASTEXITCODE) { throw 'Private bound SMB client did not read expected bytes' }
    & $Guard $bound $OtherIndex
    if ($LASTEXITCODE) { throw 'Could not switch test policy' }
    $password | & $bound $loop '127.0.0.1' 1445 $share
    if (!$LASTEXITCODE) { throw 'Private SMB read crossed the forbidden interface' }
    Write-Output 'Private SMB client read the test share on the allowed interface and failed under the alternate-interface policy.'
    & "$PSScriptRoot/wireguard.ps1" -Guard $Guard -Client $Client -Root $Root -Listeners $Listeners -Bound $bound -Password $password -Share $share
} finally {
    if ($mapped) { & net.exe use $drive /delete /y }
    if ($shared) { Remove-SmbShare -Name $share -Force }
    if ($smbServer) { if (!$smbServer.HasExited) { $smbServer.Kill(); $smbServer.WaitForExit() }; $smbServer.Dispose() }
}
