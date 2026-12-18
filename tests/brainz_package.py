"""Run packaged discovery through a local TLS service on the disposable Windows runner."""
import collections
from contextlib import contextmanager
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading
import time
from urllib.parse import parse_qs, urlsplit

hosts = ("musicbrainz.org", "labs.api.listenbrainz.org", "api.listenbrainz.org")
artist_id = "12345678-4321-4321-abcd-123456789abc"
counts = collections.Counter()
unexpected = []

class Service(BaseHTTPRequestHandler):
    def do_GET(self):
        target = urlsplit(self.path)
        host = self.headers["Host"].split(":")[0]
        if host == hosts[0] and target.path == "/ws/2/artist/":
            query = parse_qs(target.query).get("query", [""])[0]
            counts[query] += 1
            if query == 'artist:"Unavailable"' and counts[query] <= 3:
                self.send_error(503)
                return
            if query == 'artist:"Slow artist"' and counts[query] == 1:
                # A stalled body exercises the production WinHTTP receive timeout.
                self.send_response(200)
                self.send_header("Content-Length", "100")
                self.end_headers()
                time.sleep(25)
                return
            if query == 'artist:"Portishead"' and counts[query] == 1:
                self.send_error(502)
                return
            name = {"artist:\"Unavailable\"":"Unavailable", 'artist:"Slow artist"':"Slow artist",
                    'artist:"Portishead"':"Portishead"}.get(query)
            if name:
                return self.json({"artists":[{"name": name, "id": artist_id}]})
        elif host == hosts[1] and target.path == "/similar-artists/json" and parse_qs(target.query).get("artist_mbids") == [artist_id]:
            counts["similar"] += 1
            return self.json([{"name":"Fixture Artist"}])
        elif host == hosts[2] and target.path == "/1/popularity/top-recordings-for-artist/" + artist_id:
            counts["ranking"] += 1
            return self.json([{"recording_name":"Glory Box"}]+[{"recording_name":f"Unavailable track {i}"} for i in range(9)])
        unexpected.append((host,self.path))
        self.send_error(404)

    def json(self, data):
        body = json.dumps(data).encode()
        self.send_response(200)
        self.send_header("Content-Type","application/json")
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        self.wfile.write(body)

@contextmanager
def local_service(hosts,handler):
    if os.environ.get("GITHUB_ACTIONS")!="true" or os.environ.get("RUNNER_ENVIRONMENT")!="github-hosted":
        raise RuntimeError("Requires a disposable GitHub-hosted desktop")
    hosts_path = Path(os.environ["SystemRoot"], "System32/drivers/etc/hosts")
    original = hosts_path.read_bytes()
    with tempfile.TemporaryDirectory() as work:
        cert, key = (Path(work) / name for name in ("fixture.pem","test.key"))
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-keyout",key,"-out",cert,
                        "-days","1","-subj","/CN=MANTRA CI fixture","-addext","basicConstraints=critical,CA:FALSE",
                        "-addext","subjectAltName="+",".join("DNS:"+h for h in hosts)],check=True)
        thumb = hashlib.sha1(ssl.PEM_cert_to_DER_cert(cert.read_text())).hexdigest()
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(cert,key)
        with ThreadingHTTPServer(("127.0.0.1",443),handler) as server:
            server.socket = ctx.wrap_socket(server.socket,server_side=True)
            threading.Thread(target=server.serve_forever,daemon=True).start()
            subprocess.run(["certutil","-f","-addstore","Root",cert],check=True)
            try:
                hosts_path.write_bytes(original + ("\r\n127.0.0.1 "+" ".join(hosts)+"\r\n").encode())
                subprocess.run(["ipconfig","/flushdns"],check=True)
                yield
            finally:
                hosts_path.write_bytes(original)
                subprocess.run(["ipconfig","/flushdns"],check=True)
                subprocess.run(["certutil","-delstore","Root",thumb],check=True)
                server.shutdown()

def main(package, version):
    with local_service(hosts,Service):
        subprocess.run(["pwsh","-NoProfile","-File","tools/test-package-launch.ps1",package,version,
                        "-TestMix","-Fixture"],check=True,timeout=180)
        assert not unexpected, unexpected
        assert counts == {'artist:"Unavailable"':4,'artist:"Slow artist"':2,'artist:"Portishead"':2,
                          'similar':3,'ranking':1}, counts

if __name__ == "__main__":
    main(*sys.argv[1:])
