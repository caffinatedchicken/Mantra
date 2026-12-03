# SPDX-License-Identifier: GPL-3.0-or-later
# Exercise real WFP enforcement against two live, local TCP listeners, without DNS.
$ErrorActionPreference = 'Stop'
$root = Join-Path $env:RUNNER_TEMP ('mantra-wfp-' + [guid]::NewGuid())
New-Item -ItemType Directory $root | Out-Null
$guard = Join-Path $root 'guard.exe'
$client = Join-Path $root 'direct-client.exe'
$listeners = @()
try {
    & cl.exe /nologo /W4 /DUNICODE /D_UNICODE tests/chickenshield/guard.c "/Fe:$guard" fwpuclnt.lib iphlpapi.lib ws2_32.lib
    if ($LASTEXITCODE) { throw 'WFP fixture did not build' }
    Add-Type -TypeDefinition @'
using System;
using System.Net;
using System.Net.Sockets;
public class DirectClient {
    public static int Main(string[] args) {
        if (args.Length == 2 && args[0] == "read-file") {
            try { return System.IO.File.ReadAllText(args[1]) == "MANTRA network drive fixture" ? 0 : 2; }
            catch (System.IO.IOException e) { Console.Error.WriteLine(e.Message); return 5; }
            catch (UnauthorizedAccessException e) { Console.Error.WriteLine(e.Message); return 5; }
        }
        if (args.Length == 3 && args[2] == "hold") {
            using (var socket = new TcpClient(IPAddress.Parse(args[0]).AddressFamily)) {
                socket.Connect(IPAddress.Parse(args[0]), int.Parse(args[1]));
                Console.WriteLine("ready");
                if (Console.ReadLine() != "send") return 2;
                try { socket.GetStream().WriteByte(99); } catch (System.IO.IOException) {}
                return 0;
            }
        }
        if (args.Length == 3) {
            var start = new System.Diagnostics.ProcessStartInfo(args[2], args[0] + " " + args[1]);
            start.UseShellExecute = false;
            using (var child = System.Diagnostics.Process.Start(start)) {
                if (!child.WaitForExit(5000)) { child.Kill(); return 2; }
                return child.ExitCode;
            }
        }
        IPAddress address = IPAddress.Parse(args[0]);
        using (var socket = new Socket(address.AddressFamily, SocketType.Stream, ProtocolType.Tcp)) {
            try { socket.Connect(address, int.Parse(args[1])); return 0; }
            catch (SocketException e) { Console.Error.WriteLine(e.SocketErrorCode); return e.SocketErrorCode == SocketError.AccessDenied ? 5 : 2; }
        }
    }
}
'@ -OutputAssembly $client -OutputType ConsoleApplication
    $loop = (Get-NetIPAddress -IPAddress '127.0.0.1').InterfaceIndex
    $other = Get-NetAdapter | Where-Object { $_.Status -eq 'Up' -and $_.ifIndex -ne $loop } | Select-Object -First 1
    if (!$other) { throw 'Second network adapter required' }
    foreach ($ip in '127.0.0.1','::1') {
        $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Parse($ip),0)
        $listener.Start()
        $listeners += $listener
    }
    function Check-Clients([int]$expected) {
        foreach ($listener in $listeners) {
            $endpoint = $listener.LocalEndpoint
            & $client $endpoint.Address.ToString() $endpoint.Port
            if ($LASTEXITCODE -ne $expected) { throw "Expected $expected for $endpoint, got $LASTEXITCODE" }
        }
    }
    function Use-Adapter([int]$index) {
        & $guard $client $index
        if ($LASTEXITCODE) { throw 'Could not commit WFP policy' }
    }
    $probe = Join-Path $root 'bound-probe.exe'
    & cl.exe /nologo /DUNICODE /D_UNICODE tests/chickenshield/probe.c "/Fe:$probe" iphlpapi.lib ws2_32.lib bcrypt.lib user32.lib advapi32.lib
    if ($LASTEXITCODE) { throw 'Probe test build failed' }
    python tests/chickenshield/probe.py $probe $loop
    if ($LASTEXITCODE) { throw 'Bound IP diagnostic failed' }
    Check-Clients 0
    foreach ($listener in $listeners) {
        Use-Adapter $loop
        while ($listener.Pending()) { $listener.AcceptTcpClient().Close() }
        $endpoint=$listener.LocalEndpoint
        $start=[Diagnostics.ProcessStartInfo]::new($client,"$($endpoint.Address) $($endpoint.Port) hold")
        $start.UseShellExecute=$false
        $start.RedirectStandardInput=$true
        $start.RedirectStandardOutput=$true
        $active=[Diagnostics.Process]::Start($start)
        $accepted=$null
        try {
            $ready=$active.StandardOutput.ReadLineAsync()
            if (!$ready.Wait(5000) -or $ready.Result -ne 'ready') { throw 'Pre-existing connection did not open' }
            $accepted=$listener.AcceptTcpClient()
            Use-Adapter $other.ifIndex
            $active.StandardInput.WriteLine('send')
            if (!$active.WaitForExit(5000) -or $active.ExitCode) { throw 'Sender did not finish' }
            $accepted.ReceiveTimeout=2500
            $byte=-1
            try { $byte=$accepted.GetStream().ReadByte() } catch [System.IO.IOException] {}
            if ($byte -ge 0) { throw "Payload crossed existing off-interface connection at $endpoint" }
        } finally {
            if ($accepted) { $accepted.Close() }
            if (!$active.HasExited) { $active.Kill() }
            $active.Dispose()
        }
    }
    Use-Adapter $other.ifIndex
    Check-Clients 5
    $helper=Join-Path $root 'network-helper.exe'
    Copy-Item $client $helper
    function Check-Helper([int]$expected) {
        foreach ($listener in $listeners) {
            $endpoint=$listener.LocalEndpoint
            & $client $endpoint.Address.ToString() $endpoint.Port $helper
            if ($LASTEXITCODE -ne $expected) { throw "Child expected $expected for $endpoint, got $LASTEXITCODE" }
        }
    }
    # Establish the blind spot before asserting that including the helper closes it.
    Check-Helper 0
    & $guard $client $other.ifIndex $helper
    if ($LASTEXITCODE) { throw 'Multi-process policy failed' }
    Check-Helper 5
    Check-Clients 5
    Use-Adapter $loop
    Check-Clients 0
    & "$PSScriptRoot/smb.ps1" -Guard $guard -Client $client -Root $root -OtherIndex $other.ifIndex
    & "$PSScriptRoot/wireguard.ps1" -Guard $guard -Client $client -Root $root -Listeners $listeners
} finally {
    foreach ($listener in $listeners) { $listener.Stop() }
    if (Test-Path $guard) { & $guard remove; if ($LASTEXITCODE) { throw 'WFP cleanup failed' } }
    Remove-Item -LiteralPath $root -Recurse -Force
}
