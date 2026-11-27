from pathlib import Path
from zipfile import ZipFile
root=Path(__file__).resolve().parents[1]
build=root/"build"
build.mkdir(exist_ok=True)
assets=root/"assets"/"visualizer"
page=(assets/"index.html").read_text()
for name in ("butterchurn.min.js","presets.js"):
    page=page.replace(f'<script src="{name}"></script>',"<script>"+(assets/name).read_text()+"</script>")
(build/"visualizer.html").write_bytes(page.encode("utf-8"))
with ZipFile(root/"third_party/webview2/headers.zip") as sdk:
    (build/"WebView2.h").write_bytes(sdk.read("WebView2.h"))
