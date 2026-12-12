param([Parameter(Mandatory)]$Player,[switch]$Fixture,[switch]$LiveOnly)
# This smoke test uses a disposable Windows runner with a synthetic catalog.
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class MixUI {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint msg,int w,IntPtr l);
    [DllImport("user32.dll",EntryPoint="SendMessageW")] public static extern IntPtr Number(IntPtr h,uint msg,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,string text);
    [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="SendMessageW")] public static extern IntPtr Read(IntPtr h,uint msg,IntPtr w,StringBuilder text);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern uint GetDlgItemText(IntPtr h,int id,StringBuilder text,int count);
}
'@
function Await-Dialog($title) {
    $end = [DateTime]::UtcNow.AddSeconds(12)
    do {
        $h = [MixUI]::FindWindow('#32770',$title)
        if ($h -ne [IntPtr]::Zero) { return $h }
        Start-Sleep -Milliseconds 150
    } until ([DateTime]::UtcNow -gt $end)
    throw "Missing window $title"
}
function Click($h,$id) { [void][MixUI]::PostMessage($h,273,$id,[IntPtr]::Zero) }
# Derive the player menu command from the build's enum instead of duplicating its value.
$source = Get-Content src/main.c -Raw
$commands = ([regex]::Match($source,'ID_OPEN_FLAC=100,([^}]+)').Groups[1].Value -split ',').Trim()
$index = [Array]::IndexOf($commands,'RABBIT')
if ($index -lt 0) { throw 'Missing Rabbit Hole menu command' }
Click $Player.MainWindowHandle (101+$index)
$rabbit = Await-Dialog 'MANTRA · Rabbit Hole'
$provider = [MixUI]::GetDlgItem($rabbit,2614)
if ([MixUI]::Number($provider,327,0,0).ToInt32() -ne 0) { throw 'Expected keyless ListenBrainz default' }
if ($Fixture) {
    Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class UiPing {
    [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeout(IntPtr h,uint msg,IntPtr wp,IntPtr lp,uint flags,uint timeout,out IntPtr result);
}
'@
    function Ping($h) {
        $result=[IntPtr]::Zero
        if ([UiPing]::SendMessageTimeout($h,0,0,0,2,1500,[ref]$result) -eq [IntPtr]::Zero) { throw 'Player UI stopped responding during discovery' }
    }
    function Lookup($artist,$expected) {
        [void][MixUI]::SendMessage([MixUI]::GetDlgItem($rabbit,2601),12,0,$artist)
        # Deliver Explore synchronously, so an earlier result cannot satisfy the next assertion.
        [void][MixUI]::Number($rabbit,273,2602,0)
        $end=[DateTime]::UtcNow.AddSeconds(35)
        do {
            Ping $Player.MainWindowHandle
            Ping $rabbit
            $status=[Text.StringBuilder]::new(300)
            [void][MixUI]::Read([MixUI]::GetDlgItem($rabbit,2610),13,300,$status)
            if ($status.ToString() -like $expected) { break }
            Start-Sleep -Milliseconds 150
        } until ([DateTime]::UtcNow -gt $end)
        if ($status.ToString() -notlike $expected) { throw "Expected $expected for $artist, got $status" }
        $rows=[MixUI]::Number([MixUI]::GetDlgItem($rabbit,2604),395,0,0).ToInt32()
        if ($rows -ne [int]($expected -like 'ListenBrainz*')) { throw "Unexpected result count $rows for $artist" }
    }
    Lookup 'Unavailable' '*HTTP 503*'
    Lookup 'Unavailable' 'ListenBrainz*'
    Lookup 'Slow artist' '*Could not reach musicbrainz.org*'
    Lookup 'Slow artist' 'ListenBrainz*'
}
[void][MixUI]::SendMessage([MixUI]::GetDlgItem($rabbit,2601),12,0,'Portishead')
Click $rabbit 2602
$deadline = [DateTime]::UtcNow.AddSeconds(45)
$similar = [MixUI]::GetDlgItem($rabbit,2604)
do {
    Start-Sleep -Milliseconds 250
    $count = [MixUI]::Number($similar,395,0,0).ToInt32()
} until ($count -gt 0 -or [DateTime]::UtcNow -gt $deadline)
if ($count -le 0) {
    $status = [Text.StringBuilder]::new(300)
    [void][MixUI]::Read([MixUI]::GetDlgItem($rabbit,2610),13,300,$status)
    throw "ListenBrainz lookup: $status"
}
Write-Output "Provider lookup returned $count similar artists for Portishead."
if ($LiveOnly) {
    Click $rabbit 2
    return
}
Click $rabbit 2613
$freeMix = Await-Dialog 'MANTRA · Mix Lab'
Click $freeMix 2803
$deadline = [DateTime]::UtcNow.AddSeconds(45)
do {
    Start-Sleep -Milliseconds 250
    $status = [Text.StringBuilder]::new(300)
    [void][MixUI]::Read([MixUI]::GetDlgItem($freeMix,2805),13,300,$status)
} until ($status.ToString() -like '*of 10 matched*' -or [DateTime]::UtcNow -gt $deadline)
if ($status.ToString() -notmatch '\b1 of 10 matched') { throw "ListenBrainz ranking: $status" }
Write-Output "Provider ranking resolved and checked the test library: $status"
Click $freeMix 2806
$deadline = [DateTime]::UtcNow.AddSeconds(5)
do {
    Start-Sleep -Milliseconds 150
    $queue = [Microsoft.Win32.Registry]::GetValue('HKEY_CURRENT_USER\Software\MANTRA\Phase1','Playlist',$null)
} until (($queue -match 'mix-silence\.flac$') -or [DateTime]::UtcNow -gt $deadline)
if (!($queue -match 'mix-silence\.flac$')) { throw 'Fixture track missing from saved queue' }
Write-Output 'Confirmed the generated match was saved to the queue.' 
Click $freeMix 2
$deadline = [DateTime]::UtcNow.AddSeconds(5)
while ([MixUI]::FindWindow('#32770','MANTRA · Mix Lab') -ne [IntPtr]::Zero) {
    if ([DateTime]::UtcNow -gt $deadline) { throw 'Mix Lab failed to close' }
    Start-Sleep -Milliseconds 100
}
[void][MixUI]::Number($provider,334,1,0)
Click $rabbit (2614 + 65536)
[void][MixUI]::SendMessage([MixUI]::GetDlgItem($rabbit,2601),12,[IntPtr]::Zero,'Fixture Artist')
Click $rabbit 2602
# The album index is built asynchronously.
$deadline = [DateTime]::UtcNow.AddSeconds(12)
do {
    Click $rabbit 2613
    Start-Sleep -Milliseconds 200
    $mix = [MixUI]::FindWindow('#32770','MANTRA · Mix Lab')
} until ($mix -ne [IntPtr]::Zero -or [DateTime]::UtcNow -gt $deadline)
if ($mix -eq [IntPtr]::Zero) {
    foreach ($id in 2601,2610) {
        $text = [Text.StringBuilder]::new(500)
        [void][MixUI]::Read([MixUI]::GetDlgItem($rabbit,$id),13,500,$text)
        Write-Output "Control $id displayed '$text'"
    }
    throw 'Missing Mix Lab for indexed fixture artist'
}
Click $mix 2803
$deadline = [DateTime]::UtcNow.AddSeconds(12)
do {
    $status = [Text.StringBuilder]::new(300)
    [void][MixUI]::Read([MixUI]::GetDlgItem($mix,2805),13,300,$status)
    if ($status.ToString() -like 'Save your Last.fm key*') { break }
    Start-Sleep -Milliseconds 200
} until ([DateTime]::UtcNow -gt $deadline)
if ($status.ToString() -notlike 'Save your Last.fm key*') { throw "Unexpected Mix Lab response: $status" }
Click $mix 2
Click $rabbit 2
Write-Output 'Opened indexed artist in Mix Lab and exercised Generate without credentials.'
$deadline = [DateTime]::UtcNow.AddSeconds(5)
while ([MixUI]::FindWindow('#32770','MANTRA · Rabbit Hole') -ne [IntPtr]::Zero) {
    if ([DateTime]::UtcNow -gt $deadline) { throw 'Discovery dialog failed to close' }
    Start-Sleep -Milliseconds 100
}
