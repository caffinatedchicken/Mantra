// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.IO;
using System.Net;
using SMBLibrary;
using SMBLibrary.Authentication.GSSAPI;
using SMBLibrary.Authentication.NTLM;
using SMBLibrary.Server;
using SMBLibrary.Win32;

// This independent SMB endpoint is reachable only from the disposable runner.
// The WireGuard peer forwards its NAS address here. Windows' own 445 listener
// remains available for the existing operating-system control tests.
sealed class TestNas : SMBServer
{
    TestNas(SMBShareCollection shares, GSSProvider provider) : base(shares, provider) { }

    static int Main(string[] args)
    {
        if (args.Length != 3) return 2;
        string password = Console.ReadLine()?.TrimStart('\uFEFF');
        if (string.IsNullOrEmpty(password)) return 2;
        var auth = new IndependentNTLMAuthenticationProvider(
            name => String.Equals(name, args[2], StringComparison.OrdinalIgnoreCase) ? password : null);
        var share = new FileSystemShare(args[1], new NTDirectoryFileSystem(args[0]));
        share.AccessRequested += (_, request) => request.Allow = request.RequestedAccess == FileAccess.Read;
        var server = new TestNas(new SMBShareCollection { share }, new GSSProvider(auth));
        server.Start(IPAddress.Loopback, SMBTransportType.DirectTCPTransport, 1446, false, true, true, null);
        Console.WriteLine("ready");
        Console.ReadLine();
        server.Stop();
        return 0;
    }
}
