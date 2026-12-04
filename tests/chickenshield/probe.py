"""Exercise the same Windows socket and response parser used by the status menu."""
import ipaddress
import socket
import subprocess
import sys

client, index = sys.argv[1:]
for family, local, reported in [(socket.AF_INET, "127.0.0.1", "192.0.2.7"),
                                 (socket.AF_INET6, "::1", "2001:db8::7")]:
    for valid in (True, False):
        with socket.socket(family, socket.SOCK_DGRAM) as listener:
            listener.bind((local, 0))
            listener.settimeout(4)
            args = [client, index, local, str(listener.getsockname()[1]), reported]
            with subprocess.Popen(args) as proc:
                packet, addr = listener.recvfrom(1024)
                query_type = 1 if family == socket.AF_INET else 28
                assert packet[12:] == b"\x04myip\x07opendns\x03com\x00" + bytes([0, query_type, 0, 1])
                value = ipaddress.ip_address(reported).packed
                ident = int.from_bytes(packet[:2], "big") ^ int(not valid)
                answer = ident.to_bytes(2, "big") + bytes.fromhex("81800001000100000000") + packet[12:]
                answer += b"\xc0\x0c" + packet[-4:] + bytes(4) + len(value).to_bytes(2, "big") + value
                listener.sendto(answer, addr)
                assert proc.wait(timeout=5) == (0 if valid else 1)
