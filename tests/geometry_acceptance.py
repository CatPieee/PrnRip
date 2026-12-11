"""物理尺寸与重采样验收，预期值由有理数计算和独立 PRN 解包得到。"""
import argparse
from fractions import Fraction
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from acceptance import png, require


def write_gray(path, width, height, pixels):
    """把逐行像素写成无滤波 PNG，避免引入测试用的缩放库。"""
    png(path, width, height, b"".join(
        b"\0" + pixels[y*width:(y+1)*width] for y in range(height)))


def job(cli, source, output, width=None, height=None, dpi=(600, 600), polarity="direct"):
    """毫米宽高可省略，此时沿用输入网格。"""
    command = [cli, "s01-gray2", source, output,
               "--dpi-x", str(dpi[0]), "--dpi-y", str(dpi[1]), "--polarity", polarity]
    if width is not None:
        command += ["--width-mm", str(width)]
    if height is not None:
        command += ["--height-mm", str(height)]
    return subprocess.run(command, text=True, capture_output=True)


def unpack(path, width, height, dpi=(600, 600)):
    """按规格独立检查头、2bpp 位序和全部行尾零填充，返回逐行 raw 码。"""
    data = path.read_bytes()
    fields = struct.unpack("<12I", data[:48])
    stride = ((width + 15)//16)*4
    require(fields == (0x5555, *dpi, stride, height, width, 0, 1, 2, 0, 0, 0),
            "header differs")
    require(len(data) == 48 + stride*height, "file size differs")
    result = []
    for y in range(height):
        row = data[48+y*stride:48+(y+1)*stride]
        codes = [(row[x//4] >> (6-2*(x%4))) & 3 for x in range(stride*4)]
        require(not any(codes[width:]), "nonzero padding")
        result.append(codes[:width])
    return result


def axis(values, count):
    """用 Fraction 表达一条线的重采样预期。

    缩小按源像素覆盖面积平均，放大按像素中心对齐的线性插值，边缘取最近源像素。
    """
    size = len(values)
    if count < size:
        output = []
        for i in range(count):
            left, right = Fraction(i*size, count), Fraction((i+1)*size, count)
            total = Fraction(0)
            for j, value in enumerate(values):
                overlap = max(Fraction(0), min(right, j+1) - max(left, j))
                total += value * overlap
            output.append(total/(right-left))
        return output
    output = []
    for i in range(count):
        position = max(Fraction(0), min(Fraction(size-1),
                       Fraction((2*i+1)*size, 2*count)-Fraction(1, 2)))
        left = position.numerator//position.denominator
        weight = position-left
        output.append(values[left]*(1-weight) + values[min(left+1, size-1)]*weight)
    return output


def expected(pixels, source_width, source_height, width, height, polarity):
    """先在两轴完成浮点等价的重采样，再舍入到 8 位灰度并套用独立阈值。"""
    horizontal = [axis([Fraction(v) for v in pixels[y*source_width:(y+1)*source_width]], width)
                  for y in range(source_height)]
    columns = [axis([horizontal[y][x] for y in range(source_height)], height)
               for x in range(width)]
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            v = round(columns[x][y])
            if polarity == "reverse":
                v = 255-v
            row.append((v >= 43) + (v >= 128) + (v >= 213))
        rows.append(row)
    return rows


def exercise(args, folder):
    source = folder/"source.png"
    pixels = bytes([0, 85, 170, 255, 85, 255, 128, 127, 42, 213])
    write_gray(source, 5, 2, pixels)
    output = folder/"output.prn"
    if args.case == "audit":
        # 两种位深、两条阶调路径都检查实际 DPI/毫米尺寸，并排除源密度元数据的隐式影响。
        white=folder/'white.png';tagged=folder/'tagged.png'
        write_gray(white,5,2,bytes([255]*10))
        data=white.read_bytes();density=struct.pack('>IIB',47233,5906,1)
        chunk=struct.pack('>I',len(density))+b'pHYs'+density+struct.pack('>I',zlib.crc32(b'pHYs'+density))
        tagged.write_bytes(data[:33]+chunk+data[33:])
        for mode,bits in [('gray1',1),('s01-gray2',2)]:
            for method in ['legacy','ordered8x8']:
                def run(src,dst,extra):
                    return subprocess.run([args.cli,mode,src,dst,'--dpi-x','720','--dpi-y','600',
                                           '--polarity','direct','--halftone',method,*extra],capture_output=True,text=True)
                out=folder/(mode+method+'.prn');other=folder/(mode+method+'-tagged.prn')
                extra=['--width-mm','25.4','--height-mm','25.4']
                r=run(white,out,extra);require(r.returncode==0,r.stderr)
                r=run(tagged,other,extra);require(r.returncode==0,r.stderr)
                require(out.read_bytes()==other.read_bytes(),'source DPI changed explicit geometry')
                fields=struct.unpack('<12I',out.read_bytes()[:48]);b=((720*bits+31)//32)*4
                require(fields==(0x5555,720,600,b,600,720,0,1,bits,0,0,0),'gray physical header')
                # 常白必须完整覆盖目标矩形；尾部位/字节为零，不能被灰度重采样污染。
                row=bytearray(b)
                for x in range(720):row[x*bits//8]|=((1<<bits)-1)<<(8-bits-(x*bits%8))
                require(out.read_bytes()[48:]==bytes(row)*600,'constant endpoint or padding differs')
                plain=folder/(mode+method+'-plain.prn');meta=folder/(mode+method+'-meta.prn')
                require(run(white,plain,[]).returncode==0 and run(tagged,meta,[]).returncode==0,'source-grid audit')
                require(plain.read_bytes()==meta.read_bytes(),'source DPI unexpectedly resized default grid')
        # 精确半格正数向上取整，并检查取整后物理误差不超过半个设备格。
        r=subprocess.run([args.cli,'s01-gray2',white,output,'--dpi-x','127','--dpi-y','127',
                          '--polarity','direct','--width-mm','0.5','--height-mm','0.9'],capture_output=True,text=True)
        require(r.returncode==0,r.stderr);unpack(output,3,5,(127,127))
        for pixels,mm in [(3,0.5),(5,0.9)]:
            require(abs(pixels*25.4/127-mm)<=12.7/127+1e-12,'rounding exceeds half a device pixel')
    elif args.case == "size":
        # 25.4 mm = 1 inch，横纵 DPI 分别决定宽高。
        result = job(args.cli, source, output, 25.4, 25.4, (600, 1800))
        require(result.returncode == 0, result.stderr)
        unpack(output, 600, 1800, (600, 1800))
        # 600 DPI 下，0.5334 mm 对应 12.6 格，0.3217333333333333 mm 对应 7.6 格。
        rounded = folder/"rounded.prn"
        result = job(args.cli, source, rounded, 0.5334, 0.3217333333333333)
        require(result.returncode == 0, result.stderr)
        unpack(rounded, 13, 8)
        require("13 x 8" in result.stdout, "CLI must show target grid")
    elif args.case == "identity":
        first, second = folder/"original.prn", folder/"physical.prn"
        require(job(args.cli, source, first).returncode == 0, "original job failed")
        result = job(args.cli, source, second, 5*25.4/600, 2*25.4/600)
        require(result.returncode == 0, result.stderr)
        require(first.read_bytes() == second.read_bytes(), "identity grid changed bytes")
    elif args.case == "resample":
        # 缩小条纹、放大、两个方向同时缩小，以及一轴缩小一轴放大的混合情况。
        cases = [(5, 3, 3, 2, bytes([0, 50, 110, 180, 255]*3)),
                 (3, 2, 7, 5, bytes([0, 85, 255, 213, 42, 128])),
                 (8, 2, 4, 2, bytes([0, 255]*8)),
                 (2, 2, 4, 4, bytes([0, 255, 170, 85])),
                 (6, 4, 3, 2, bytes([0, 40, 100, 140, 200, 240]*4)),
                 (8, 2, 4, 4, bytes([0, 60, 170, 230]*2+[230, 170, 60, 0]*2))]
        for i, (sw, sh, w, h, values) in enumerate(cases):
            write_gray(source, sw, sh, values)
            for polarity in ("direct", "reverse"):
                path = folder/f"sample-{i}-{polarity}.prn"
                result = job(args.cli, source, path, w*25.4/600, h*25.4/600, polarity=polarity)
                require(result.returncode == 0, result.stderr)
                require(unpack(path, w, h) == expected(values, sw, sh, w, h, polarity),
                        "resampled codes differ from rational reference")
    elif args.case == "reject":
        for width, height in [(1, None), (None, 1), (0, 1), (-1, 1),
                              ("nan", 1), ("inf", 1), ("1mm", 1), ("1e999", 1),
                              ("1,2", 1), (1e-20, 1), (1e100, 1)]:
            result = job(args.cli, source, output, width, height)
            require(result.returncode != 0, "accepted invalid physical size")
            require(not output.exists(), "invalid job created output")
        base = [args.cli, "s01-gray2", source, output, "--dpi-x", "600",
                "--dpi-y", "600", "--polarity", "direct"]
        for command in (base + ["--width-mm"],
                        base + ["--width-mm", "1", "--width-mm", "2", "--height-mm", "1"],
                        base[:4] + ["--dpi-x", "600", "--width-mm", "1", "--height-mm", "1"]):
            result = subprocess.run(command, text=True, capture_output=True)
            require(result.returncode != 0, "accepted incomplete or repeated options")
            require(not output.exists(), "invalid options created output")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("case", choices=["size", "identity", "resample", "reject", "audit"])
    parser.add_argument("cli")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(args, Path(tmp))
