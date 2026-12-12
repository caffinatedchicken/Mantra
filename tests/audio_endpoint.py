"""Install the signed VB-CABLE playback endpoint on the disposable Windows CI VM."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import re
import subprocess
import sys
import uuid

root = Path(sys.argv[1])
candidates = []
for inf in root.rglob("*.inf"):
    raw = inf.read_bytes()
    source = raw.decode("utf-16" if raw.startswith(b"\xff\xfe") else "latin1")
    if "64" not in inf.name.lower() and "ntamd64" not in source.lower():
        continue
    section = ""
    for line in source.splitlines():
        header = re.match(r"^\s*\[([^]]+)\]",line)
        if header:
            section = header[1].casefold()
        if section == "manufacturer":
            continue
        # Manufacturer model entry: %device% = install-section, hardware-id
        model = re.match(r'^\s*%[^%]+%\s*=\s*[\w.]+\s*,\s*([^,;\s]+)', line)
        if model and "cable" in (inf.name + model[1]).lower():
            ident = model[1].strip('"')
            if ident.startswith("%") and ident.endswith("%"):
                label = re.escape(ident.strip("%"))
                entry = re.search(r'^\s*'+label+r'\s*=\s*"?([^";\r\n]+)', source, re.I | re.M)
                if not entry:
                    raise ValueError(f"{inf}: missing string {ident}")
                ident = entry[1].strip()
            candidates.append((inf, ident))
            break
if not candidates:
    raise RuntimeError(f"No x64 driver model in {[f.name for f in root.rglob('*.inf')]}")
inf, hwid = max(candidates, key=lambda x: ("win10" in x[0].name.lower(), "win7" in x[0].name.lower(), x[0].name))
print("Install audio fixture", inf, hwid, flush=True)
subprocess.run(["pnputil", "/add-driver", str(inf)], check=True)
api = c.WinDLL("setupapi", use_last_error=True)
guid = (c.c_ubyte * 16).from_buffer_copy(uuid.UUID("4d36e96c-e325-11ce-bfc1-08002be10318").bytes_le)
class Device(c.Structure):
    _fields_ = [("size", w.DWORD), ("guid", c.c_ubyte * 16), ("devinst", w.DWORD), ("reserved", c.c_size_t)]

def call(name, *args):
    if not getattr(api, name)(*args):
        raise c.WinError(c.get_last_error())

api.SetupDiCreateDeviceInfoList.restype = w.HANDLE
devices = w.HANDLE(api.SetupDiCreateDeviceInfoList(c.byref(guid), None))
dev = Device()
dev.size = c.sizeof(dev)
try:
    call("SetupDiCreateDeviceInfoW", devices, "MEDIA", c.byref(guid), None, None, 1, c.byref(dev))
    ids = c.create_unicode_buffer(hwid + "\0")
    call("SetupDiSetDeviceRegistryPropertyW", devices, c.byref(dev), 1, ids, c.sizeof(ids))
    call("SetupDiCallClassInstaller", 0x19, devices, c.byref(dev))
    restart = w.BOOL()
    install = c.WinDLL("newdev", use_last_error=True).UpdateDriverForPlugAndPlayDevicesW
    if not install(None, hwid, str(inf.resolve()), 1, c.byref(restart)):
        raise c.WinError(c.get_last_error())
finally:
    api.SetupDiDestroyDeviceInfoList(devices)
