"""CI-only authenticated SMB server for the two peers on a disposable runner."""
import logging
from pathlib import Path
import sys

from impacket import ntlm
from impacket.smbserver import SimpleSMBServer

logging.disable(logging.CRITICAL)
directory, share = sys.argv[1:]
password = sys.stdin.readline().rstrip("\r\n")
if not password:
    raise ValueError("Missing fixture credential")
server = SimpleSMBServer(listenAddress="127.0.0.1", listenPort=1445)
server.setSMB2Support(True)
server.addShare(share, str(Path(directory).resolve()), readOnly="yes")
server.addCredential("MANTRAfixture", 0, ntlm.compute_lmhash(password), ntlm.compute_nthash(password))
print("ready", flush=True)
server.start()
