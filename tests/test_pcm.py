"""Compare the production decoder and PCM packing to known signed samples."""
import os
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
    subprocess.run(["cc", "-O2", str(root/"tests/queue.c"), "-DOUTSIDE_SPEEX","-DRANDOM_PREFIX=mantra","-DFLOATING_POINT",str(root/"third_party/speex/resample.c"),"-lm", "-o", str(queue)],check=True)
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
    # A 60 kHz component would alias to 36 kHz without low-pass filtering.
    import math
    for frames in [1, 511, 512, 513, 19201]:
        def signal(i,hz):
            return round(2000000*math.sin(2*math.pi*hz*i/192000))
        raw=b"".join(signal(i,hz).to_bytes(3,"little",signed=True)
                     for i in range(frames) for hz in [1000,60000])
        subprocess.run(["ffmpeg","-v","error","-y","-f","s24le","-ar","192000","-ac","2",
                        "-i","pipe:0","-c:a","flac",str(path)],input=raw,check=True)
        converted=subprocess.check_output([queue,path,"3","convert"])
        assert len(converted)==6*((frames+1)//2)
        if frames>1000:
            def at(i,ch):
                start=6*i+3*ch
                return int.from_bytes(converted[start:start+3],"little",signed=True)
            middle=range(512,frames//2-512)
            assert max(abs(at(i,0)-signal(2*i,1000)) for i in middle)<20
            assert max(abs(at(i,1)) for i in middle)<20
        print(f"PASS 192 -> 96 kHz, {frames} stereo input frames")

    frames_192 = frames
    parts = []
    expected = bytearray()
    for i, (frames, rate) in enumerate([(73,96000),(11,96000),(3,96000),(121,96000),(19,44100)]):
        raw = random.Random(i).randbytes(frames*6)
        part = tmp/f"part{i}.flac"
        subprocess.run(["ffmpeg","-v","error","-f","s24le","-ar",str(rate),"-ac","2",
                        "-i","pipe:0",str(part)],input=raw,check=True)
        parts.append(part)
        if rate==96000:
            expected.extend(raw)
    assert subprocess.check_output([queue,parts[0],"3","album",*parts[1:]]) == expected
    print("PASS contiguous album PCM across exact, partial and short blocks and stop at rate change")

    for fraction in (9999, 10000, 2500, 0):
        env = dict(os.environ, MANTRA_TEST_SEEK=str(fraction))
        start = 72*fraction//10000
        result = subprocess.check_output([queue,parts[0],"3","album",*parts[1:]],env=env)
        assert result == expected[start*6:]
        converted = subprocess.check_output([queue,path,"3","convert"],env=env)
        remaining = frames_192 - (frames_192-1)*fraction//10000
        assert len(converted) == 6*((remaining+1)//2)
    print("PASS seek forward, backward, end and beginning with native album continuation and 192 to 96 conversion")

    def encode192(path, data):
        subprocess.run(["ffmpeg","-v","error","-y","-f","s24le","-ar","192000","-ac","2",
                        "-i","pipe:0",str(path)],input=data,check=True)

    sizes = [13001, 7, 1, 7777, 12000]
    data = random.Random(28).randbytes(sum(sizes)*6)
    tracks = []
    offset = 0
    for i, size in enumerate(sizes):
        track = tmp/f"converted{i}.flac"
        encode192(track,data[6*offset:6*(offset+size)])
        tracks.append(track)
        offset += size
    for fraction in [0, 9988]:
        offset = (sizes[0]-1)*fraction//10000
        whole = tmp/"reference192.flac"
        encode192(whole,data[6*offset:])
        reference = subprocess.check_output([queue,whole,"3","convert"])
        joined = subprocess.check_output([queue,tracks[0],"3","convert",*tracks[1:],parts[0]],
                                         env=dict(os.environ,MANTRA_TEST_SEEK=str(fraction)))
        assert joined == reference
    print("PASS converted album and seek near boundary match uninterrupted conversion byte for byte")
