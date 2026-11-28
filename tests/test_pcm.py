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
    pitch = tmp / "pitch.o"
    subprocess.run(["c++","-std=c++17","-O2","-c",str(root/"src/pitch.cpp"),"-o",str(pitch)],check=True)
    queue = tmp / "queue"
    subprocess.run(["cc", "-O2", str(root/"tests/queue.c"), "-DOUTSIDE_SPEEX","-DRANDOM_PREFIX=mantra","-DFLOATING_POINT",str(root/"third_party/speex/resample.c"),str(pitch),"-lstdc++","-lm", "-o", str(queue)],check=True)
    import array
    import math
    for bitrate, rate, channels in [(320,44100,2),(128,48000,1)]:
        mp3 = tmp/"sample.mp3"
        subprocess.run(["ffmpeg","-v","error","-y","-f","lavfi","-i",f"sine=frequency=701:duration=2:sample_rate={rate}",
                        "-ac",str(channels),"-codec:a","libmp3lame","-b:a",f"{bitrate}k",str(mp3)],check=True)
        reference = array.array("h",subprocess.check_output(["ffmpeg","-v","error","-i",str(mp3),"-f","s16le","-"]))
        actual = array.array("h",subprocess.check_output([queue,mp3,"2","mp3"]))
        assert len(actual)==len(reference)==2*rate*channels
        rms = math.sqrt(sum((a-b)**2 for a,b in zip(actual,reference))/len(actual))
        assert rms < 3, rms
        print(f"PASS {bitrate} kbps MP3, {rate} Hz, {channels} channels vs FFmpeg")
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

    for rate, convert in [(44100,False),(96000,False),(192000,True)]:
        import array
        # Four seconds permit live bypass -> 432 -> bypass in one worker.
        tone=array.array("h",(round(8000*math.sin(2*math.pi*440*i/rate)) for i in range(rate*4)))
        audio=tmp/"tuning.flac"
        subprocess.run(["ffmpeg","-v","error","-y","-f","s16le","-ar",str(rate),"-ac","1",
                        "-i","pipe:0",str(audio)],input=tone.tobytes(),check=True)
        args=[queue,audio,"2"]+(["convert"] if convert else [])
        original=subprocess.check_output(args)
        def pitched(mode):
            return subprocess.check_output(args,env=dict(os.environ,MANTRA_TEST_HZ=mode))
        assert pitched("440")==original
        pcm=pitched("live")
        assert len(pcm)==len(original)
        output_rate=96000 if convert else rate
        assert pcm[7*output_rate:]==original[7*output_rate:]
        samples=array.array("h");samples.frombytes(pcm)
        for second,want in enumerate([440,432,432,440]):
            begin=round((second+.25)*output_rate)
            end=round((second+.85)*output_rate)
            crossings=[i for i in range(begin,end) if samples[i]<=0<samples[i+1]]
            measured=(len(crossings)-1)*output_rate/(crossings[-1]-crossings[0])
            assert abs(measured-want)<1,(rate,second,want,measured)
        print(f"PASS live 440/432/440, {rate} Hz input, exact duration and bypass")
