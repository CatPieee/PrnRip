"""1bpp 的独立验收：先写位流预期，再调用 CLI 与相邻 Reader 检查。"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from fractions import Fraction
from pathlib import Path
import struct
import subprocess
import tempfile
from acceptance import png, require
from halftone_acceptance import RANKS


def image(path, width, height, pixels):
    """写 8 位源灰度；输出位深与源图位深无关。"""
    png(path, width, height, b"".join(
        b"\0"+bytes(pixels[y*width:(y+1)*width]) for y in range(height)))


def run(cli, source, output, polarity="direct", method="legacy", extra=()):
    return subprocess.run([cli, "gray1", source, output, "--dpi-x", "600",
                           "--dpi-y", "1800", "--polarity", polarity,
                           "--halftone", method, *extra], capture_output=True, text=True)


def file_bytes(rows, bpp=1):
    """按整行 MSB 位流构造完整文件，不调用生产打包逻辑。"""
    height, width = len(rows), len(rows[0])
    stride = 4*((width*bpp+31)//32)
    header = struct.pack("<12I", 0x5555, 600, 1800, stride, height, width, 0, 1, bpp, 0, 0, 0)
    payload = bytearray()
    for row in rows:
        bits = "".join(f"{q:0{bpp}b}" for q in row).ljust(stride*8, "0")
        payload.extend(int(bits[i:i+8], 2) for i in range(0, len(bits), 8))
    return header+payload


def verify(path, rows, probe):
    require(path.read_bytes() == file_bytes(rows), "1bpp header/payload/padding mismatch")
    result = subprocess.run([probe, path, "1"], capture_output=True, text=True)
    require(result.returncode == 0, result.stderr)
    require(result.stdout.split() == [f"{q:02x}" for row in rows for q in row], "Reader codes mismatch")


def exercise(args, folder):
    source, output = folder/"source.png", folder/"output.prn"
    if args.case == "golden":
        # 第一行 100000011 → 81 80；其余图案跨过 127/128 阈值并检查尾部补零。
        values = [255, 0, 0, 0, 0, 0, 0, 255, 255, 0, 127, 128, 85, 170, 42, 213, 255, 0]
        image(source, 9, 2, values)
        for polarity in ("direct", "reverse"):
            path = folder/(polarity+".prn")
            result = run(args.cli, source, path, polarity)
            require(result.returncode == 0, result.stderr)
            rows = [[int((v if polarity == "direct" else 255-v) >= 128)
                     for v in values[y*9:(y+1)*9]] for y in range(2)]
            verify(path, rows, args.probe)
            require("1bpp" in result.stdout and "software-reference" in result.stdout,
                    "CLI must report encoding and reference-mode scope")
        require((folder/"direct.prn").read_bytes()[48:52] == bytes.fromhex("81800000"), "golden first row differs")
        for width in (1, 7, 8, 9, 31, 32, 33):
            values = [(x*31+y*17)%256 for y in range(257) for x in range(width)]
            image(source, width, 257, values)
            path = folder/f"w{width}.prn"
            require(run(args.cli, source, path).returncode == 0, "width case failed")
            verify(path, [[int(v>=128) for v in values[y*width:(y+1)*width]] for y in range(257)], args.probe)
    elif args.case == "levels":
        width, height = 2048, 8
        image(source, width, height, [x//8 for y in range(height) for x in range(width)])
        for method in ("legacy", "ordered8x8"):
            for polarity in ("direct", "reverse"):
                path = folder/(method+polarity+".prn")
                result = run(args.cli, source, path, polarity, method)
                require(result.returncode == 0, result.stderr)
                rows = [[int((x//8 if polarity == "direct" else 255-x//8) >= 128)
                         if method == "legacy" else
                         int(Fraction(x//8 if polarity == "direct" else 255-x//8, 255)
                             > Fraction(2*RANKS[y%8][x%8]+1, 128))
                         for x in range(width)] for y in range(height)]
                verify(path, rows, args.probe)
                if method == "ordered8x8":
                    for g in range(256):
                        average = Fraction(sum(rows[y][g*8+dx] for y in range(8) for dx in range(8)), 64)
                        target = Fraction(g if polarity == "direct" else 255-g, 255)
                        require(abs(average-target) <= Fraction(1, 128), "binary average error")
                repeat = folder/(method+polarity+"-repeat.prn")
                require(run(args.cli, source, repeat, polarity, method).returncode == 0, "repeat failed")
                require(repeat.read_bytes() == path.read_bytes(), "nondeterministic binary job")
    elif args.case == "curve-geometry":
        # [0,255] 面积平均成 127.5，连续请求恰为 0.5；两种极性都应保留半阶调。
        image(source, 16, 8, [0,255]*64)
        extra = ["--width-mm", str(8*25.4/600), "--height-mm", str(8*25.4/1800)]
        curve = folder/"curve.csv";curve.write_text("input,output\n0,0\n0.5,0.25\n1,1\n")
        for polarity in ("direct", "reverse"):
            for calibrated in (False, True):
                path = folder/f"{polarity}-{calibrated}.prn"
                options = extra+(["--tone-curve", str(curve)] if calibrated else [])
                result = run(args.cli, source, path, polarity, "ordered8x8", options)
                require(result.returncode == 0, result.stderr)
                threshold = 16 if calibrated else 32
                verify(path, [[int(RANKS[y][x]<threshold) for x in range(8)] for y in range(8)], args.probe)
    elif args.case == "reject":
        image(source, 9, 2, [128]*18)
        curve=folder/"curve.csv";curve.write_text("0,0\n1,1\n")
        for kwargs in ({"polarity":"guess"}, {"method":"unknown"},
                       {"extra":["--tone-curve",str(curve)]},
                       {"extra":["--bpp","3"]}, {"extra":["--width-mm","1"]},
                       {"extra":["--dpi-x","0"]}):
            require(run(args.cli,source,output,**kwargs).returncode != 0,"accepted invalid binary job")
            require(not output.exists(),"rejected binary job published output")
        with ThreadPoolExecutor(2) as pool:
            results=list(pool.map(lambda _:run(args.cli,source,output),range(2)))
        require(sum(r.returncode==0 for r in results)==1,"binary concurrent publish failed")
        original=output.read_bytes()
        require(run(args.cli,source,output,"reverse").returncode!=0,"binary overwrote file")
        require(output.read_bytes()==original,"binary modified existing output")


if __name__ == "__main__":
    p=argparse.ArgumentParser();p.add_argument("case",choices=["golden","levels","curve-geometry","reject"])
    p.add_argument("cli");p.add_argument("probe");a=p.parse_args()
    with tempfile.TemporaryDirectory() as folder:exercise(a,Path(folder))
