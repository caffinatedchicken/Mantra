# SPDX-License-Identifier: GPL-3.0-or-later
# Negative control on disposable Windows CI: distinguish an application TCP
# rule from the actual Windows network-drive I/O path.
param($Guard,$Client,$Root,[int]$OtherIndex)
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
New-Item -ItemType Directory $dir | Out-Null
Set-Content -Encoding ascii -NoNewline (Join-Path $dir 'fixture.txt') $expected
try {
    $identity=[Security.Principal.WindowsIdentity]::GetCurrent().Name
    New-SmbShare -Name $share -Path $dir -ReadAccess $identity -ErrorAction Stop | Out-Null
    $shared=$true
    & net.exe use $drive $path /persistent:no
    if ($LASTEXITCODE) { throw 'Network drive mapping failed' }
    $mapped=$true
    & $Guard $Client $OtherIndex
    if ($LASTEXITCODE) { throw 'Could not apply direct-socket policy' }
    foreach ($file in ("$drive\fixture.txt","$path\fixture.txt")) {
        & $Client read-file $file
        if ($LASTEXITCODE -ne 0) { throw 'SMB negative control could not read fixture; investigate before changing release criteria' }
    }
    Write-Output 'Mapped drive and UNC reads succeeded even with the off-interface direct socket block. Parent-only WFP policy does not certify Windows share isolation.'
} finally {
    if ($mapped) { & net.exe use $drive /delete /y }
    if ($shared) { Remove-SmbShare -Name $share -Force }
}
