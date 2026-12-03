"""Check the commands used by the Windows encoder with actual FLAC/MP3 fixtures."""
import subprocess, sys, tempfile
from pathlib import Path
from mutagen import File

def ff(*args):
    return subprocess.check_output(['ffmpeg','-loglevel','error','-nostdin',*map(str,args)])

def main(root):
    src=root/'input.flac';mp3=root/'input.mp3';cover=root/'cover.png'
    ff('-f','lavfi','-i','sine=duration=2:sample_rate=48000',src)
    ff('-i',src,'-b:a','192k',mp3)
    ff('-f','lavfi','-i','color=blue:s=32x32','-frames:v','1','-threads','1',cover)
    for n,(mode,bitrate,rate,bits) in enumerate([(0,320,44100,16),(1,320,44100,16),(1,192,44100,16),(1,128,44100,16),(2,0,44100,16),(2,0,48000,24)]):
        for f in (src,mp3):
            ext=f.suffix if mode==0 else '.mp3' if mode==1 else '.flac'
            out=root/(str(n)+f.name+ext)
            args=subprocess.check_output([sys.argv[1],str(mode),str(bitrate),str(rate),str(bits),f,out,cover,'Fitness Vol. 1']).split(b'\0')[:-1]
            subprocess.run(args,check=True)
            tags=File(out,easy=True)
            assert tags['album']==['Fitness Vol. 1'] and tags['artist']==['Test Artist'] and tags['tracknumber'][0]=='2/12',dict(tags)
            raw=File(out)
            assert raw.pictures if ext=='.flac' else raw.tags.getall('APIC')
            if mode==0:
                def payload(p):return ff('-i',p,'-map','0:a:0','-c:a','copy','-f','hash','-')
                assert payload(f)==payload(out)
            elif mode==1:assert abs(raw.info.bitrate-bitrate*1000)<1000,(raw.info.bitrate,bitrate)
            else:assert raw.info.bits_per_sample==bits and raw.info.sample_rate==rate
        print('Passed FLAC and MP3 source checks for',mode,bitrate,rate,bits)
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:main(Path(tmp))
