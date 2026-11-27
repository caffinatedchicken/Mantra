"""Compare the production decoder and PCM packing to known signed samples."""
import pathlib
import random
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    tmp = pathlib.Path(temp)
    test = tmp / "decode"
    subprocess.run(["cc", "-O2", str(root/"tests/decode.c"), "-o", str(test)], check=True)
    queue = tmp / "queue"
    subprocess.run(["cc", "-O2", str(root/"tests/queue.c"), "-o", str(queue)],check=True)
    for bits, rate, channels in [(16,44100,1), (16,44100,2), (16,48000,2), (24,96000,2), (24,192000,2)]:
        rng = random.Random(1979)
        limit = 1 << (bits-1)
        samples = [-limit, limit-1, -1, 0, 1, 257] + [rng.randrange(-limit,limit) for _ in range(10040)]
        def reference(width):
            return b"".join((x << (width*8-bits)).to_bytes(width,"little",signed=True) for x in samples)
        path = tmp/"one.flac"
        subprocess.run(["ffmpeg","-v","error","-y","-f",f"s{bits}le","-ar",str(rate),
                        "-ac",str(channels),"-i","pipe:0","-c:a","flac",str(path)],
                       input=reference(bits//8),check=True)
        for width in range(bits//8,5):
            decoded = subprocess.check_output([test,path,str(width)])
            assert decoded == reference(width), (bits,rate,channels,width)
            assert subprocess.check_output([queue,path,str(width)]) == decoded
            print(f"PASS {bits}-bit/{rate} Hz, {channels} ch -> {width*8}-bit container")
