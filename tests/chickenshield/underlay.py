"""Inspect short-lived fixture captures. Never print captured data."""
import sys
from scapy.all import Ether, IP, IPv6, UDP, RawPcapNgReader

def verify(path, marker, mac):
    mac = mac.replace("-", ":").lower()
    controls = set()
    targets = {"192.0.2.78", "192.0.2.79", "fd37:97c3::78"}
    dns_name = b"\x0amantra-nas\x07invalid\x00"
    with RawPcapNgReader(path) as capture:
        for frame, metadata in capture:
            if metadata.linktype != 1:
                continue
            packet = Ether(frame)
            if packet.src.lower() != mac:
                continue
            ip = packet.getlayer(IP) or packet.getlayer(IPv6)
            if ip is None:
                continue
            if ip.dst in targets or dns_name in frame.lower():
                raise RuntimeError("Fixture traffic appeared on the alternate adapter")
            if UDP in ip and ip[UDP].dport == 9:
                for phase in ("before", "down", "after"):
                    if bytes(ip[UDP].payload) == (marker + phase).encode("ascii"):
                        controls.add(phase)
    if controls != {"before", "down", "after"}:
        raise RuntimeError("Missing alternate-adapter positive control")
    print("Default-route adapter captured all three controls and no fixture endpoints or DNS name.")

if __name__ == "__main__":
    verify(*sys.argv[1:])
