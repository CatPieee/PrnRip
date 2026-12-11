"""多格式输入验收，输入图和预期像素由标准库手工构造。

用法：input_acceptance.py CASE CLI PROBE
CASE 为 formats、metadata、orientation 或 reject；CLI 和 PROBE 由 CMake 传入。
探针先检查解码像素与元数据，CLI 再检查这些输入生成的 PRN 是否一致。
"""
import argparse
import base64
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from acceptance import png, run, require

PIXELS = bytes([0, 43, 127, 212, 255, 85, 170, 128, 42, 213])
# 用 LittleCMS 为测试生成并固定保存的灰度 gamma-2.2 profile，供三种格式检查 ICC 字节传递。
ICC = base64.b64decode(
    "AAABXGxjbXMEQAAAbW50ckdSQVlYWVogB+oADAAIAA0ADgA1YWNzcEFQUEwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPbWAAEAAAAA0y1sY21zAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAEZGVzYwAAALQAAAA2Y3BydAAAAOwAAABMd3RwdAAAATgAAAAUa1RSQwAAAUwAAAAQbWx1YwAAAAAAAAABAAAADGVuVVMAAAAaAAAAHABnAHIAYQB5ACAAYgB1AGkAbAB0AC0AaQBuAABtbHVjAAAAAAAAAAEAAAAMZW5VUwAAADAAAAAcAE4AbwAgAGMAbwBwAHkAcgBpAGcAaAB0ACwAIAB1AHMAZQAgAGYAcgBlAGUAbAB5WFlaIAAAAAAAAPbcAAEAAAAA0zpwYXJhAAAAAAAAAAAAAjMz"
)


def bmp(path, *, top=False, reversed_palette=False, v5=False, colored=False):
    """写入一个 5×2、每行八字节的无压缩索引 BMP。

    top 控制存行方向；reversed_palette 用反序灰度表但仍表达相同像素。
    v5 增加嵌入 ICC，colored 制造彩色调色板以检查错误返回。path 为写出路径。
    """
    width, height = 5, 2
    dib_size = 124 if v5 else 40
    # 文件头 14 字节，DIB 头之后紧跟 256 个四字节调色板项。
    offset = 14 + dib_size + 1024
    data = bytearray(16)
    for row in range(2):
        y = row if top else 1 - row
        for x in range(5):
            v = PIXELS[y * 5 + x]
            data[row * 8 + x] = 255 - v if reversed_palette else v
    dib = bytearray(dib_size)
    struct.pack_into("<IiiHHIIiiII", dib, 0, dib_size, width, -height if top else height,
                     1, 8, 0, 16, 11811, 23622, 256, 0)
    if v5:
        struct.pack_into("<I", dib, 56, 0x4D424544)  # V5 头中的 PROFILE_EMBEDDED 标识
        struct.pack_into("<II", dib, 112, offset + 16 - 14, len(ICC))
    palette = bytearray()
    for i in range(256):
        v = 255 - i if reversed_palette else i
        palette += bytes([v, v, (v + 1) % 256 if colored else v, 0])
    payload = ICC if v5 else b""
    path.write_bytes(struct.pack("<2sIHHI", b"BM", offset + 16 + len(payload), 0, 0, offset)
                     + dib + palette + data + payload)


def tiff(path, *, orientation=1, white=False, bits=8, pages=False,
         tiled=False, endian="<", unit=2, compressed=False):
    """写经典 TIFF 测试文件，以标签显式描述像素和元数据。

    orientation 是源方向 1～8，white 表示使用 WhiteIsZero，endian 选择大小端。
    unit 控制源分辨率单位，compressed 控制是否用 Deflate；默认只有一个条带。
    bits/pages/tiled 可故意生成当前入口拒绝的子类型，path 为写出路径。
    """
    # 每项依次是标签号、TIFF 字段类型、元素数、值或外部数据。
    # 其中宽高为 256/257，光度解释为 262，方向为 274，ICC 为 34675。
    values = bytes(255 - v for v in PIXELS) if white else PIXELS
    if compressed:
        values = zlib.compress(values)
    entries = [(256, 4, 1, 5), (257, 4, 1, 2), (258, 3, 1, bits),
               (259, 3, 1, 8 if compressed else 1), (262, 3, 1, 0 if white else 1),
               (273, 4, 1, None), (274, 3, 1, orientation), (277, 3, 1, 1),
               (278, 4, 1, 2), (279, 4, 1, len(values)),
               (282, 5, 1, (300, 1)), (283, 5, 1, (600, 1)),
               (296, 3, 1, unit), (34675, 7, len(ICC), ICC)]
    if tiled:
        entries += [(322, 4, 1, 16), (323, 4, 1, 16),
                    (324, 4, 1, None), (325, 4, 1, len(values))]
    entries.sort()
    extra = bytearray()
    # 文件头占 8 字节；IFD 包含两字节条目数、每项 12 字节和四字节下一页指针。
    # 超过四字节的有理数、ICC 放到 extra 中，IFD 中只保存其绝对文件偏移。
    start = 8 + 2 + len(entries) * 12 + 4
    encoded = bytearray()
    pixel_offset = start + 16 + len(ICC)  # 两个八字节有理数和 ICC 之后，才是像素载荷
    for tag, kind, count, value in entries:
        if value is None:
            field = struct.pack(endian + "I", pixel_offset)
        elif kind == 5:
            field = struct.pack(endian + "I", start + len(extra))
            extra += struct.pack(endian + "II", *value)
        elif kind == 7:
            field = struct.pack(endian + "I", start + len(extra))
            extra += value
        elif kind == 3:
            field = struct.pack(endian + "H", value) + b"\0\0"
        else:
            field = struct.pack(endian + "I", value)
        encoded += struct.pack(endian + "HHI", tag, kind, count) + field
    next_dir = pixel_offset + len(values) if pages else 0
    path.write_bytes((b"II" if endian == "<" else b"MM") + struct.pack(endian + "HI", 42, 8)
                     + struct.pack(endian + "H", len(entries)) + encoded
                     + struct.pack(endian + "I", next_dir) + extra + values)
    if pages:
        # 增加第二个有效 IFD，共享同一条带，检查多页输入是否被明确拒绝。
        with path.open("ab") as stream:
            stream.write(struct.pack(endian + "H", len(entries)) + encoded
                         + struct.pack(endian + "I", 0))


def oriented(values, orientation):
    """按坐标公式生成 TIFF 扶正后的预期像素，独立于生产代码使用的 OpenCV 旋转操作。

    values 为 5×2 文件存储顺序的像素，orientation 为方向标签。
    返回扶正后的宽、高、逐行像素 bytes。
    """
    width, height = (2, 5) if orientation >= 5 else (5, 2)
    result = bytearray(width * height)
    for y in range(2):
        for x in range(5):
            ox, oy = {1: (x, y), 2: (4-x, y), 3: (4-x, 1-y), 4: (x, 1-y),
                      5: (y, x), 6: (1-y, x), 7: (1-y, 4-x), 8: (y, 4-x)}[orientation]
            result[oy * width + ox] = values[y * 5 + x]
    return width, height, bytes(result)


def probe(exe, path, pixels=PIXELS, width=5, height=2, ori=1, dpi=None, icc=None):
    """调用解码探针并核对预期；width/height 是扶正后的尺寸，ori 是源方向标签。

    pixels 和 icc 用字节精确比较，dpi 用 0.01 DPI 容差适应探针的浮点文本输出。
    dpi/icc 为 None 时，要求探针给出缺失标记。
    """
    result = subprocess.run([exe, path], capture_output=True, text=True, check=True)
    fields = result.stdout.split()
    require(fields[:3] == list(map(str, (width, height, ori))), result.stdout)
    require(bytes.fromhex(fields[6]) == pixels, "decoded pixels differ")
    require(fields[5] == (icc.hex() if icc else "-"), "ICC payload differs: " + result.stderr)
    if dpi:
        require(all(abs(float(fields[i+3]) - dpi[i]) < 0.01 for i in range(2)),
                "DPI differs")
    else:
        require(fields[3:5] == ["-", "-"], "absent DPI is invented")


def exercise(args, folder):
    """按 args.case 在独立 folder 中执行验收，args.cli/probe 为待测程序路径。"""
    base = folder / "base.png"
    png(base, 5, 2, b"\0" + PIXELS[:5] + b"\0" + PIXELS[5:])
    probe(args.probe, base)
    reference = folder / "base.prn"
    require(run(args.cli, base, reference).returncode == 0, "base job failed")

    if args.case == "formats":
        paths = [base]
        for i, options in enumerate(({}, {"top": True}, {"reversed_palette": True},
                                     {"v5": True})):
            path = folder / f"bmp-{i}.dat"
            bmp(path, **options)
            probe(args.probe, path, ori=1 if options.get("top") else 4,
                  dpi=(299.9994, 599.9988), icc=ICC if options.get("v5") else None)
            paths.append(path)
        for i, options in enumerate(({}, {"white": True}, {"endian": ">"}, {"compressed": True})):
            path = folder / f"tiff-{i}.dat"
            tiff(path, **options)
            probe(args.probe, path, dpi=(300, 600), icc=ICC)
            paths.append(path)
        for i, path in enumerate(paths):
            output = folder / f"format-{i}.prn"
            result = run(args.cli, path, output)
            require(result.returncode == 0, result.stderr)
            require(output.read_bytes() == reference.read_bytes(), "equivalent files differ")
    elif args.case == "metadata":
        # pHYs 与 iCCP 写在像素 IDAT 前。原图像素保持原值，检查元数据能否独立传递。
        data = base.read_bytes()
        def chunk(tag, payload):
            """写入 PNG 附加数据块及其 CRC，tag 为四字节块类型。"""
            return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag+payload))
        base.write_bytes(data[:33] + chunk(b"pHYs", struct.pack(">IIB", 11811, 23622, 1))
                         + chunk(b"iCCP", b"profile\0\0" + zlib.compress(ICC)) + data[33:])
        probe(args.probe, base, dpi=(299.9994, 599.9988), icc=ICC)
        output = folder / "metadata.prn"
        require(run(args.cli, base, output).returncode == 0, "tagged PNG failed")
        require(output.read_bytes() == reference.read_bytes(), "source metadata changed device job")
        for unit, dpi in [(3, (762, 1524)), (1, None)]:
            path = folder / f"unit-{unit}.tif"
            tiff(path, unit=unit)
            probe(args.probe, path, dpi=dpi, icc=ICC)
    elif args.case == "orientation":
        for orientation in range(1, 9):
            path = folder / f"orientation-{orientation}.tiff"
            tiff(path, orientation=orientation, white=True)
            w, h, expected = oriented(PIXELS, orientation)
            dpi = (600, 300) if orientation >= 5 else (300, 600)
            probe(args.probe, path, expected, w, h, orientation, dpi, ICC)
            canonical = folder / f"canonical-{orientation}.png"
            scan = b"".join(b"\0"+expected[y*w:(y+1)*w] for y in range(h))
            png(canonical, w, h, scan)
            # 将方向归一后的像素写成标准方向 PNG，两种极性下分别要求完整 PRN 相同。
            for polarity in ("direct", "reverse"):
                a, b = folder / f"a-{orientation}-{polarity}.prn", folder / f"b-{orientation}-{polarity}.prn"
                require(run(args.cli, path, a, polarity).returncode == 0, "oriented TIFF job failed")
                require(run(args.cli, canonical, b, polarity).returncode == 0, "canonical job failed")
                require(a.read_bytes() == b.read_bytes(), "orientation changed PRN")
    elif args.case == "reject":
        path = folder / "bad.dat"
        for options in ({"colored": True},):
            bmp(path, **options)
            require(run(args.cli, path, folder / "bad.prn").returncode != 0, "accepted color BMP")
        for options in ({"bits": 16}, {"pages": True}, {"tiled": True}, {"orientation": 9}):
            tiff(path, **options)
            require(run(args.cli, path, folder / "bad.prn").returncode != 0, "accepted unsupported TIFF")
        bmp(path)
        path.write_bytes(path.read_bytes()[:-1])
        require(run(args.cli, path, folder / "bad.prn").returncode != 0, "accepted truncated BMP")
        tiff(path)
        path.write_bytes(path.read_bytes()[:-1])
        require(run(args.cli, path, folder / "bad.prn").returncode != 0, "accepted truncated TIFF")
        require(not (folder / "bad.prn").exists(), "failed job left output")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("case", choices=["formats", "metadata", "orientation", "reject"])
    parser.add_argument("cli")
    parser.add_argument("probe")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(args, Path(tmp))
