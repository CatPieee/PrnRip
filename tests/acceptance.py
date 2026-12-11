"""从 CLI 验收灰度 RIP，每个用例使用独立目录。

用法：acceptance.py CASE CLI READER [--core-client CORE_CLIENT] [--output-dir NEW_DIR]
CASE 对应 CMake 注册的五组 rip 测试。常规运行使用临时目录；
指定 output-dir 可以保留测试图和 PRN，供人工查看。
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib


def png(path, width, height, scanlines, *, depth=8, color=0):
    """手写一个 PNG，避免测试输入由生产解码器反向生成。

    path 为新文件，width/height 为像素数，depth/color 为 PNG 头中的位深和颜色类型。
    scanlines 是未压缩的扫描行；每行先放一个滤波类型字节，测试使用 0，再放像素。
    """
    def chunk(tag, data):
        """封装 PNG 数据块，依次写长度、四字节类型、载荷以及类型和载荷的 CRC。"""
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data)))
    # PNG 头的宽高使用大端 uint32，随后五个单字节描述位深、颜色和压缩等选项。
    header = struct.pack(">IIBBBBB", width, height, depth, color, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                     + chunk(b"IDAT", zlib.compress(scanlines)) + chunk(b"IEND", b""))


def run(cli, src, dst, polarity="direct", dpi="600"):
    """运行 CLI，横向 DPI 由参数给出，纵向固定为 1800，返回退出码与标准输出/错误。"""
    return subprocess.run([cli, "s01-gray2", src, dst, "--dpi-x", dpi,
                           "--dpi-y", "1800", "--polarity", polarity],
                          capture_output=True, text=True)


def require(ok, message):
    """条件为假时中止当前用例，CTest 会把 message 作为失败原因显示。"""
    if not ok:
        raise RuntimeError(message)


def exercise(case, cli, reader, folder, core_client):
    """在 folder 中执行一个用例，cli/reader/core_client 是 CMake 构建出的程序路径。

    核心比较依赖手写的 48 字节头和预期载荷；Reader 对拍用于增加另一层检查。
    core_client 可省略，提供时还会核对旧内存入口和 CLI 是否给出相同文件。
    """
    src, dst = folder / "gray.png", folder / "gray.prn"
    png(src, 5, 2, bytes([0, 0, 85, 170, 255, 85, 0, 255, 128, 127, 42, 213]))
    # 每个 I 是一个小端 uint32，共 12 个字段。
    # 5 像素的 2bpp 行有效数据占 2 字节，补齐后占 4 字节，因此两行载荷为 8 字节。
    header = struct.pack("<12I", 0x5555, 600, 1800, 4, 2, 5, 0, 1, 2, 0, 0, 0)
    if case in ("direct", "reverse"):
        result = run(cli, src, dst, case)
        require(result.returncode == 0, result.stderr)
        payload = {"direct": "1b400000 e4c00000", "reverse": "e4800000 1b000000"}
        require(dst.read_bytes() == header + bytes.fromhex(payload[case]), "golden bytes differ")
        subprocess.run([reader, src, dst, case], check=True)
        if core_client:
            memory_output = folder / "memory.prn"
            subprocess.run([core_client, memory_output, case], check=True)
            require(memory_output.read_bytes() == dst.read_bytes(), "in-memory API differs")
    elif case == "ramp":
        # 宽 256 覆盖所有灰度值，高 257 越过 Writer 的 256 行分带边界。
        png(src, 256, 257, (b"\0" + bytes(range(256))) * 257)
        for polarity in ("direct", "reverse"):
            output = folder / (polarity + ".prn")
            result = run(cli, src, output, polarity)
            require(result.returncode == 0, result.stderr)
            subprocess.run([reader, src, output, polarity], check=True)
    elif case == "reject":
        for dpi in ("0", "-1", "600x", "4294967296"):
            require(run(cli, src, dst, dpi=dpi).returncode != 0, "accepted invalid DPI")
        require(run(cli, src, dst, "guess").returncode != 0, "accepted invalid polarity")
        for depth, color, data in [(1, 0, b"\0\x80"), (16, 0, b"\0\xab\xcd"),
                                   (8, 2, b"\0\xff\0\0"), (8, 4, b"\0\x80\x80")]:
            png(src, 1, 1, data, depth=depth, color=color)
            require(run(cli, src, dst).returncode != 0, "accepted wrong PNG type")
        src.write_bytes(b"not an image")
        require(run(cli, src, dst).returncode != 0, "accepted malformed input")
        require(not dst.exists(), "failed job left an output")
    elif case == "no-overwrite":
        # 两个进程同时争用一个目标路径，要求恰有一个成功，并保留完整的黄金文件。
        with ThreadPoolExecutor(2) as pool:
            jobs = [pool.submit(run, cli, src, dst) for _ in range(2)]
        require(sum(job.result().returncode == 0 for job in jobs) == 1, "expected one winner")
        expected = header + bytes.fromhex("1b400000 e4c00000")
        require(dst.read_bytes() == expected, "incomplete output")
        require(run(cli, src, dst, "reverse").returncode != 0, "overwrote an existing file")
        require(dst.read_bytes() == expected, "modified existing file")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("case", choices=["direct", "reverse", "ramp", "reject", "no-overwrite"])
    parser.add_argument("cli")
    parser.add_argument("reader")
    parser.add_argument("--core-client")
    parser.add_argument("--output-dir", type=Path, help="Keep fixtures in a new directory")
    args = parser.parse_args()
    if args.output_dir:
        args.output_dir.mkdir(parents=True, exist_ok=False)
        exercise(args.case, args.cli, args.reader, args.output_dir, args.core_client)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exercise(args.case, args.cli, args.reader, Path(tmp), args.core_client)
