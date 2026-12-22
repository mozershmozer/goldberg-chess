#!/usr/bin/env python3
"""Rebuild the computer opponent inside index.html.

Run this after changing the engine (../goldberg-deep/deep.c) or training a new network:

    python3 tools/update_ai.py --net ../goldberg-deep/net.bin

It regenerates tools/engine_wasm.c from deep.c, compiles it to WebAssembly with clang,
packs the network at half precision, and replaces both inside index.html.
Needs clang and lld with the WebAssembly target (in WSL: sudo apt install clang lld) and numpy.
"""
import argparse, base64, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--deep", default=os.path.join(ROOT, "..", "goldberg-deep"), help="the goldberg-deep folder")
    ap.add_argument("--net", help="network file from train.py (leave out to keep the current one)")
    a = ap.parse_args()
    deep = os.path.abspath(a.deep)
    src = os.path.join(HERE, "engine_wasm.c")
    old = open(src).read()
    head = old[:old.index("#ifdef OLD_LINES")]
    tail = old[old.index("\n/* ---------- interface for the page"):]
    d = open(os.path.join(deep, "deep.c")).read()
    core = d[d.index("#ifdef OLD_LINES"):d.index("/* ---------- training positions")]
    i = core.index("static double now_ms(void){")
    j = core.index("}\n", core.index("#endif", i)) + 2
    core = core[:i] + "extern double js_now(void);\nstatic double now_ms(void){return js_now();}\n" + core[j:]
    rel = os.path.relpath(deep, HERE).replace(os.sep, "/")
    core = re.sub(r'#include "(tables_[a-z_]+\.h)"', lambda m: '#include "%s/%s"' % (rel, m.group(1)), core)
    open(src, "w").write(head + core + tail)
    wasm = os.path.join(HERE, "engine.wasm")
    subprocess.check_call(["clang", "--target=wasm32", "-O3", "-nostdlib", "-ffreestanding", "-msimd128",
                           "-Wl,--no-entry", "-Wl,--export-dynamic", "-Wl,-z,stack-size=1048576",
                           "-Wl,--initial-memory=33554432", "-Wl,--allow-undefined", "-o", wasm, src])
    page = os.path.join(ROOT, "index.html")
    s = open(page, encoding="utf-8").read()
    w64 = base64.b64encode(open(wasm, "rb").read()).decode()
    s, n = re.subn(r"const ENGINE_WASM='[A-Za-z0-9+/=]*';", lambda m: "const ENGINE_WASM='%s';" % w64, s)
    if n != 1:
        sys.exit("ENGINE_WASM not found in index.html")
    if a.net:
        import numpy as np
        b = open(a.net, "rb").read()
        if b[:4] != b"GNN1":
            sys.exit("not a network from train.py: " + a.net)
        hd = np.frombuffer(b[4:20], np.int32)
        w = np.frombuffer(b[20:], np.float32).astype(np.float16)
        n64 = base64.b64encode(hd.tobytes() + w.tobytes()).decode()
        s, n = re.subn(r"const ENGINE_NET='[A-Za-z0-9+/=]*';", lambda m: "const ENGINE_NET='%s';" % n64, s)
        if n != 1:
            sys.exit("ENGINE_NET not found in index.html")
    open(page, "w", encoding="utf-8").write(s)
    print("Updated index.html (engine %d KB%s)" % (len(w64) * 3 // 4 // 1024, ", network replaced" if a.net else ""))


if __name__ == "__main__":
    main()
