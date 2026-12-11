"""有序加网的 CLI 验收，网屏秩序由递归公式独立构造，PRN 由规格独立解包。"""
import argparse
from fractions import Fraction
from pathlib import Path
import subprocess
import tempfile
from geometry_acceptance import write_gray, unpack
from acceptance import require


def bayer8():
    """由 2×2 象限偏移递归生成 8×8 的秩序，覆盖 0～63。"""
    matrix = [[0]]
    quadrant = [[0, 3], [2, 1]]
    for size in (2, 4, 8):
        half = size//2
        matrix = [[4*matrix[y%half][x%half] + quadrant[y//half][x//half]
                   for x in range(size)] for y in range(size)]
    return matrix


RANKS = bayer8()


def expected(tone, x, y):
    """根据相邻档位的高档比例与中点阈值，独立求一个 2bpp raw 码。"""
    scaled = tone*3
    low = scaled.numerator//scaled.denominator
    return low + (scaled-low > Fraction(2*RANKS[y%8][x%8]+1, 128))


def run(cli, source, output, method="ordered8x8", polarity="direct", curve=None, extra=()):
    command = [cli, "s01-gray2", source, output, "--dpi-x", "600", "--dpi-y", "600",
               "--polarity", polarity, "--halftone", method]
    if curve is not None:
        command += ["--tone-curve", curve]
    return subprocess.run(command + list(extra), text=True, capture_output=True)


def exercise(args, folder):
    source, output = folder/"source.png", folder/"output.prn"
    if args.case == "levels":
        # 全部 256 灰阶分别占一个完整网屏，以验证每档图案与区域平均误差。
        w, h = 2048, 8
        pixels = bytes(x//8 for y in range(h) for x in range(w))
        write_gray(source, w, h, pixels)
        for polarity in ("direct", "reverse"):
            dst = folder/(polarity+".prn")
            result = run(args.cli, source, dst, polarity=polarity)
            require(result.returncode == 0, result.stderr)
            codes = unpack(dst, w, h)
            for gray in range(256):
                tone = Fraction(gray if polarity == "direct" else 255-gray, 255)
                actual = [codes[y][gray*8+dx] for y in range(8) for dx in range(8)]
                want = [expected(tone, gray*8+dx, y) for y in range(8) for dx in range(8)]
                require(actual == want, f"screen differs at gray {gray}, {polarity}")
                mean = Fraction(sum(actual), 64*3)
                require(abs(mean-tone) <= Fraction(1, 384), "tile mean error exceeded bound")
            repeat = folder/(polarity+"-repeat.prn")
            require(run(args.cli, source, repeat, polarity=polarity).returncode == 0, "repeat failed")
            require(repeat.read_bytes() == dst.read_bytes(), "nondeterministic output")
    elif args.case == "curve":
        w, h = 16, 8
        write_gray(source, w, h, bytes([85]*w)*h)
        curve = folder/"curve.csv"
        # 在输入恰好 1/3 处插值得到 1/6，高低档各半，较低输出在图案上直接可见。
        curve.write_text("# synthetic curve\ninput,output\n0,0\n0.5,0.25\n1,1\n")
        require(run(args.cli, source, output, curve=curve).returncode == 0, "calibrated job failed")
        codes = unpack(output, w, h)
        require(codes == [[expected(Fraction(1, 6), x, y) for x in range(w)]
                          for y in range(h)], "curve not applied before screening")
        # 非 8 倍数的宽度同时检查尾部 padding。
        write_gray(source, 5, 9, bytes([0, 85, 170, 255, 128])*9)
        dst = folder/"odd.prn"
        require(run(args.cli, source, dst).returncode == 0, "odd shape failed")
        unpack(dst, 5, 9)
    elif args.case == "fractional":
        # [0,85] 面积缩成一格后是 42.5。连续归一化给出 1/6，整个网屏各半使用码 0/1。
        w, h = 16, 8
        write_gray(source, w, h, bytes([0, 85]*8)*8)
        result = run(args.cli, source, output, extra=["--width-mm", str(8*25.4/600),
                                                    "--height-mm", str(8*25.4/600)])
        require(result.returncode == 0, result.stderr)
        require(unpack(output, 8, 8) == [[expected(Fraction(1, 6), x, y) for x in range(8)]
                                       for y in range(8)], "fractional gray lost before screening")
        # 非整数面积平均的浮点误差曾使纯白略高于 255，必须恢复到合法端点。
        for gray in (0, 255):
            write_gray(source, 37, 29, bytes([gray])*(37*29))
            for polarity in ("direct", "reverse"):
                dst = folder/f"endpoint-{gray}-{polarity}.prn"
                result = run(args.cli, source, dst, polarity=polarity,
                             extra=["--width-mm", str(17*25.4/600),
                                    "--height-mm", str(13*25.4/600)])
                require(result.returncode == 0, result.stderr)
                code = (gray if polarity == "direct" else 255-gray)//85
                require(unpack(dst, 17, 13) == [[code]*17 for _ in range(13)],
                        "constant endpoint changed under resampling")
    elif args.case == "reject":
        write_gray(source, 2, 2, bytes([0, 85, 170, 255]))
        invalid = ["input,output\n0,0\n", "0,0\n0.5,0.8\n1,0.7\n",
                   "0,0\n0.5,0.2\n0.5,0.3\n1,1\n", "0.1,0\n1,1\n",
                   "0,0\n1,1.1\n", "0,0\n1,nan\n", "0,0\n1,1 trailing\n"]
        curve = folder/"invalid.csv"
        for content in invalid:
            curve.write_text(content)
            result = run(args.cli, source, output, curve=curve)
            require(result.returncode != 0, "accepted invalid curve")
            require(not output.exists(), "invalid job published output")
        curve.write_text("0,0\n1,1\n")
        require(run(args.cli, source, output, method="legacy", curve=curve).returncode != 0,
                "accepted ambiguous legacy calibration")
        require(run(args.cli, source, output, method="unknown").returncode != 0, "accepted unknown method")
        require(run(args.cli, source, output, curve=folder/"missing.csv").returncode != 0,
                "accepted missing curve")
        require(not output.exists(), "invalid options published output")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("case", choices=["levels", "curve", "fractional", "reject"])
    parser.add_argument("cli")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(args, Path(tmp))
