param([Parameter(Mandatory)]$Player)
# This smoke test uses a disposable Windows runner with a synthetic catalog.
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class MixUI {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint msg,int w,IntPtr l);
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
