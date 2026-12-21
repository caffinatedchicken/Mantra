"""Package an already-tested Windows build, with its source and third-party notices."""
import io
import re
import subprocess
import sys
import zipfile
from pathlib import Path

def write(z,name,data):
    info=zipfile.ZipInfo(name,(1980,1,1,0,0,0))
    info.compress_type=zipfile.ZIP_DEFLATED
    z.writestr(info,data)

def main(out):
    version=re.search(r'#define MANTRA_BUILD L"([\d.]+)"',Path('src/main.c').read_text(encoding='utf8'))[1]
    names=sorted(n for n in subprocess.check_output(['git','ls-files','-z']).decode().split('\0') if n and not n.startswith(('downloads/','build/')))
    src=io.BytesIO()
    with zipfile.ZipFile(src,'w') as archive:
        for name in names:write(archive,name,Path(name).read_bytes())
    out.mkdir(parents=True,exist_ok=True)
    file=out/f'MANTRA-{version}-Windows-x64.zip'
    with zipfile.ZipFile(file,'w') as archive:
        for name in ('MANTRA.exe','MantraShare.dll','share-source.zip','WebView2Loader.dll','ffmpeg.exe'):write(archive,name,(Path('build')/name).read_bytes())
        for source in sorted((Path('build')/'ffmpeg-source').iterdir()):
            write(archive,'ffmpeg-source/'+source.name,source.read_bytes())
        for name in names:
            if name=="experiments/bawk/Start-BAWK.cmd":
                write(archive,"BAWK/Start-BAWK.cmd",Path(name).read_text(encoding="utf-8").replace("\n","\r\n").encode())
            elif name.startswith("experiments/bawk/") and name.endswith((".py",".md",".json")):
                write(archive,"BAWK/"+Path(name).name,Path(name).read_bytes())
            if name in ('LICENSE','START-HER.txt') or (name.startswith(('assets/sources/','third_party/')) and any(tok in Path(name).name for tok in ('LICENSE','NOTICE','UPSTREAM','COPYING'))):
                write(archive,name,Path(name).read_bytes())
        write(archive,'source.zip',src.getvalue())
    with zipfile.ZipFile(file) as archive:assert archive.testzip() is None
    print(file)
if __name__=='__main__':main(Path(sys.argv[1]))
