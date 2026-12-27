#!/usr/bin/env python3
"""Build a fixed CPU-only subset of the vendored whisper.cpp source, without downloads."""
import os, pathlib, subprocess, sys, concurrent.futures
root=pathlib.Path(__file__).resolve().parents[1]
os.chdir(root)
win="--windows" in sys.argv
base=pathlib.Path("third_party/whisper.cpp")
gg=base/"ggml/src"
cpu=gg/"ggml-cpu"
sources=[gg/x for x in ("ggml.c","ggml-alloc.c","ggml-quants.c","ggml.cpp","ggml-backend.cpp","ggml-opt.cpp","ggml-threading.cpp","gguf.cpp","ggml-backend-reg.cpp")]
sources += [cpu/x for x in ("ggml-cpu.c","quants.c","arch/x86/quants.c","ggml-cpu.cpp","repack.cpp","hbm.cpp","traits.cpp","amx/amx.cpp","amx/mmq.cpp","binary-ops.cpp","unary-ops.cpp","vec.cpp","ops.cpp","arch/x86/repack.cpp")]
sources += [base/"src/whisper.cpp",pathlib.Path("src/story_hearing_worker.cpp")]
out=pathlib.Path("build/hearing-objects");out.mkdir(parents=True,exist_ok=True)
def compiler(cpp):
    return [os.environ.get("ZIG","zig"),"c++" if cpp else "cc","-target","x86_64-windows-gnu"] if win else [os.environ.get("CXX" if cpp else "CC","g++" if cpp else "gcc")]
flags=["-O2","-DNDEBUG","-DGGML_USE_CPU",'-DGGML_VERSION="0.9.4"','-DGGML_COMMIT="vendored"','-DWHISPER_VERSION="1.8.2"']+["-I"+str(x) for x in (base/"include",base/"ggml/include",gg,cpu)]
flags+=["-D_CRT_SECURE_NO_WARNINGS","-D_USE_MATH_DEFINES","-DM_PI=3.14159265358979323846"] if win else ["-D_GNU_SOURCE","-pthread"]
def compile_one(item):
    i,p=item;cpp=p.suffix==".cpp";obj=out/(str(i)+".o")
    subprocess.run(compiler(cpp)+["-std=c++17" if cpp else "-std=gnu11"]+flags+["-c",str(p),"-o",str(obj)],check=True)
    return str(obj)
with concurrent.futures.ThreadPoolExecutor(max_workers=min(4,os.cpu_count() or 1)) as ex:
    objects=list(ex.map(compile_one,enumerate(sources)))
subprocess.run(compiler(True)+objects+["-o","build/MANTRA-Hearing.exe" if win else "build/MANTRA-Hearing"]+(["-s","-static","-lpsapi"] if win else ["-pthread","-ldl","-lm"]),check=True)
