"""彩色几何验收：独立有理数滤波、原 ColorControl 色点和原始 PRN 解包。"""
import argparse
import csv
from fractions import Fraction
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from acceptance import png, require
from color_acceptance import pfm
from geometry_acceptance import axis
from cmyk_prn_acceptance import code, f32


def exercise(a, root):
    profiles = Path(a.profiles)
    reference = {tuple(map(int, r[:3])): list(map(int, r[3:]))
                 for r in csv.reader(Path(a.reference).open())}
    source = root/'source.png'
    palette = [(0, 0, 0), (255, 255, 255), (255, 0, 0), (0, 255, 0), (0, 0, 255), (17, 34, 51)]

    def make(sw, sh):
        pixels = [[palette[(x + 2*y) % len(palette)] for x in range(sw)] for y in range(sh)]
        png(source, sw, sh, b''.join(b'\0'+bytes(v for p in row for v in p) for row in pixels), color=2)
        return pixels

    def run(out, extra=(), command='cmyk-prn'):
        return subprocess.run([a.cli, command, source, out, '--printer-icc', profiles/'cmyk.icc',
                               '--source-icc', profiles/'srgb.icc', *extra], capture_output=True, text=True)

    def check_prn(out, w, h, dpi, expected=None):
        b = ((w*2+31)//32)*4
        data = (out/'output.prn').read_bytes()
        require(struct.unpack('<12I', data[:48]) == (0x5555, *dpi, b, h, w, 0, 4, 2, 0, 0, 0), 'header geometry')
        require(len(data) == 48+h*4*b, 'file length')
        for y in range(h):
            for c in range(4):
                row = data[48+(y*4+c)*b:48+(y*4+c+1)*b]
                raw = [(row[x//4] >> (6-2*(x%4))) & 3 for x in range(b*4)]
                require(not any(raw[w:]), 'padding')
                if expected is not None:
                    require(raw[:w] == [code(expected[c][y][x], x, y) for x in range(w)], 'resample/curve/screen order')

    if a.case == 'size':
        make(5, 2)
        out = root/'inch'
        r = run(out, ['--dpi-x', '720', '--dpi-y', '600', '--width-mm', '25.4', '--height-mm', '25.4'])
        require(r.returncode == 0, r.stderr)
        check_prn(out, 720, 600, (720, 600))
        m = json.loads((out/'manifest.json').read_text())
        require(m['source_size'] == [5, 2] and m['requested_size_mm'] == [25.4, 25.4], 'geometry evidence')
        require(m['actual_size_mm'] == [25.4, 25.4], 'actual physical size')
        require('720 x 600' in r.stdout and '25.4 x 25.4 mm' in r.stdout, 'CLI geometry report')
        # 不指定毫米时不读取/猜测源 DPI；显式相同设备网格必须保持 PRN 原字节。
        original, identity = root/'original', root/'identity'
        require(run(original, ['--dpi-x', '720', '--dpi-y', '600']).returncode == 0, 'source-grid job')
        require(run(identity, ['--dpi-x', '720', '--dpi-y', '600', '--width-mm', str(5*25.4/720),
                               '--height-mm', str(2*25.4/600)]).returncode == 0, 'identity job')
        require((original/'output.prn').read_bytes() == (identity/'output.prn').read_bytes(), 'identity changed bytes')
        # 源密度仅追溯：即便有非等轴源 DPI，默认网格也不被静默缩放。
        data=source.read_bytes();value=struct.pack('>IIB',47233,5906,1)
        chunk=struct.pack('>I',len(value))+b'pHYs'+value+struct.pack('>I',zlib.crc32(b'pHYs'+value))
        source.write_bytes(data[:33]+chunk+data[33:])
        tagged=root/'tagged'
        require(run(tagged,['--dpi-x','720','--dpi-y','600']).returncode==0,'tagged color job')
        require((tagged/'output.prn').read_bytes()==(original/'output.prn').read_bytes(),'source DPI silently resized color')
        tagged_manifest=json.loads((tagged/'manifest.json').read_text())
        require(abs(tagged_manifest['source_dpi'][0]-1199.7182)<1e-6,'source DPI not recorded')
        continuous=root/'continuous-no-dpi'
        require(run(continuous,command='cmyk').returncode==0,'default continuous geometry')
        cm=json.loads((continuous/'manifest.json').read_text())
        require(cm['dpi'] is None and cm['actual_size_mm'] is None and [cm['width'],cm['height']]==[5,2],
                'continuous command guessed output DPI')
        # 恰好半格按正数 round 向上取整；小于半格差额保留实际尺寸证据。
        out = root/'round'
        require(run(out, ['--dpi-x', '127', '--dpi-y', '127', '--width-mm', '0.5', '--height-mm', '0.9']).returncode == 0, 'half-grid round')
        check_prn(out, 3, 5, (127, 127))
        for command in ('cmyk', 'cmyk-prn'):
            out = root/(command+'-sized')
            require(run(out, ['--dpi-x', '720', '--dpi-y', '600', '--width-mm', str(7*25.4/720),
                              '--height-mm', str(3*25.4/600)], command).returncode == 0, 'continuous/raster size')
            require(pfm(out/'C.pfm')[:2] == (7, 3), 'PFM not on device grid')
    elif a.case == 'resample':
        for i, (sw, sh, w, h) in enumerate([(5, 3, 3, 2), (3, 2, 7, 5), (5, 2, 3, 5), (2, 5, 7, 3), (5, 3, 5, 3)]):
            rgb = make(sw, sh)
            out = root/f'case-{i}'
            extra = ['--dpi-x', '720', '--dpi-y', '600', '--width-mm', str(w*25.4/720), '--height-mm', str(h*25.4/600)]
            r = run(out, extra)
            require(r.returncode == 0, r.stderr)
            expected = []
            for c, name in enumerate('CMYK'):
                # 先 ICC 后空间滤波；源连续值来自独立的原整数参考。
                rows = [[Fraction.from_float(f32(reference[rgb[y][x]][c]/65535)) for x in range(sw)] for y in range(sh)]
                horizontal = [axis(row, w) for row in rows]
                columns = [axis([horizontal[y][x] for y in range(sh)], h) for x in range(w)]
                values = [[float(columns[x][y]) for x in range(w)] for y in range(h)]
                pw, ph, actual = pfm(out/(name+'.pfm'))
                require((pw, ph) == (w, h), 'PFM dimensions')
                require(max(abs(actual[y*w+x]-values[y][x]) for y in range(h) for x in range(w)) < 2e-6,
                        'continuous CMYK differs from rational filter')
                # 用交付的 float 精确检查后续曲线/网屏与全局相位，避免容差掩盖码差异。
                expected.append([actual[y*w:(y+1)*w] for y in range(h)])
            check_prn(out, w, h, (720, 600), expected)
            m = json.loads((out/'manifest.json').read_text())
            require(m['resampling']['space'] == 'continuous-ink', 'sampling space missing')
            require(m['resampling']['x_filter'] == ('area' if w < sw else 'linear' if w > sw else 'identity'), 'x filter')
            require(m['resampling']['y_filter'] == ('area' if h < sh else 'linear' if h > sh else 'identity'), 'y filter')
    else:
        make(3, 2)
        invalid = [['--width-mm', '1'], ['--height-mm', '1'], ['--width-mm', '0', '--height-mm', '1'],
                   ['--width-mm', '-1', '--height-mm', '1'], ['--width-mm', 'nan', '--height-mm', '1'],
                   ['--width-mm', 'inf', '--height-mm', '1'], ['--width-mm', '1mm', '--height-mm', '1'],
                   ['--width-mm', '1e100', '--height-mm', '1'], ['--width-mm', '1e-20', '--height-mm', '1'],
                   ['--width-mm', '1', '--height-mm', '1', '--width-mm', '2']]
        for command in ('cmyk', 'cmyk-prn'):
            for i, args in enumerate(invalid):
                out = root/f'{command}-{i}'
                r = run(out, ['--dpi-x', '720', '--dpi-y', '600', *args], command)
                require(r.returncode != 0 and not out.exists(), 'invalid size created output')
        for args in [['--dpi-x', '720'], ['--width-mm', '1', '--height-mm', '1'],
                     ['--dpi-x', '0', '--dpi-y', '600']]:
            out = root/'missing-dpi'
            r = run(out, args, 'cmyk')
            require(r.returncode != 0 and not out.exists(), 'incomplete continuous geometry accepted')


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('case', choices=['size', 'resample', 'reject'])
    p.add_argument('cli'); p.add_argument('profiles'); p.add_argument('reference')
    a = p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(a, Path(tmp))
