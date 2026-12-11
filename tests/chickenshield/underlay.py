"""Inspect short-lived fixture captures. Never print captured data."""
import sys
from collections import Counter
from scapy.all import Ether, IP, IPv6, UDP, RawPcapNgReader

def verify(path, marker, mac):
    mac = mac.replace("-", ":").lower()
    controls = set()
    observed = set()
    linktypes = Counter()
    matching_ethernet = 0
    targets = {"192.0.2.78", "192.0.2.79", "fd37:97c3::78"}
    dns_name = b"\x0amantra-nas\x07invalid\x00"
    with RawPcapNgReader(path) as capture:
        for frame, metadata in capture:
            linktypes[metadata.linktype] += 1
            for phase in ("before", "down", "after"):
                if (marker + phase).encode("ascii") in frame:
                    observed.add(phase)
            if metadata.linktype != 1:
                continue
            packet = Ether(frame)
            if packet.src.lower() != mac:
                continue
            matching_ethernet += 1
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
        raise RuntimeError(f"Alternate-adapter controls {sorted(controls)}; markers anywhere {sorted(observed)}; "
                           f"frames from selected MAC {matching_ethernet}; link types {dict(linktypes)}")
    print("Default-route adapter captured all three controls and no fixture endpoints or DNS name.")

if __name__ == "__main__":
    verify(*sys.argv[1:])
