"""Bundle the SMB module sources selected by Go and their upstream licenses."""
import os
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
env = dict(os.environ, GOOS="windows", GOARCH="amd64", CGO_ENABLED="1")
module = root / "src/sharesmb"
with tempfile.TemporaryDirectory() as temp:
    vendor = Path(temp) / "vendor"
    subprocess.run(["go", "mod", "tidy"], cwd=module, env=env, check=True)
    subprocess.run(["go", "mod", "vendor", "-o", str(vendor)], cwd=module, env=env, check=True)
    goroot = Path(subprocess.check_output(["go", "env", "GOROOT"], text=True).strip())
    with ZipFile(root / "build/share-source.zip", "w", ZIP_DEFLATED) as archive:
        archive.write(goroot / "LICENSE", "Go-LICENSE")
        for path in sorted(vendor.rglob("*")):
            if path.is_file():
                archive.write(path, "vendor/" + path.relative_to(vendor).as_posix())
        for name in ("go.mod", "go.sum"):
            archive.write(module / name, name)
