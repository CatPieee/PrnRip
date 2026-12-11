"""彩色整链验收：原 ColorControl 色点参考 + 独立网屏公式、位打包和解包。"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from acceptance import png, require
from color_acceptance import pfm
from halftone_acceptance import RANKS

def f32(v):return struct.unpack('<f',struct.pack('<f',v))[0]
def gray_png(path):
    """独立解码交付的灰度 PNG，验证预览像素而非仅检查签名。"""
    data=path.read_bytes();require(data[:8]==b'\x89PNG\r\n\x1a\n','PNG signature')
    pos=8;compressed=b'';w=h=0
    while pos<len(data):
        n=struct.unpack_from('>I',data,pos)[0];tag=data[pos+4:pos+8];value=data[pos+8:pos+8+n]
        require(zlib.crc32(tag+value)&0xffffffff==struct.unpack_from('>I',data,pos+8+n)[0],'PNG CRC')
        if tag==b'IHDR':
            w,h,depth,color,compression,filter_,interlace=struct.unpack('>IIBBBBB',value)
            require((depth,color,compression,filter_,interlace)==(8,0,0,0,0),'Expected gray8 PNG')
        if tag==b'IDAT':compressed+=value
        pos+=12+n
    raw=zlib.decompress(compressed);require(len(raw)==h*(w+1),'PNG scan length')
    previous=[0]*w;rows=[]
    for y in range(h):
        kind=raw[y*(w+1)];require(kind<=4,'PNG filter');row=[]
        for x in range(w):
            left=row[x-1] if x else 0;up=previous[x];corner=previous[x-1] if x else 0
            p=left+up-corner;dist=[abs(p-v) for v in (left,up,corner)]
            paeth=(left,up,corner)[dist.index(min(dist))]
            predictor=(0,left,up,(left+up)//2,paeth)[kind]
            row.append((raw[y*(w+1)+1+x]+predictor)&255)
        rows.append(row);previous=row
    return rows
def code(v,x,y):
    scaled=f32(f32(v)*3);low=int(scaled)
    return low+(f32(scaled-low)>(RANKS[y%8][x%8]+0.5)/64)
def pack(planes,w,h):
    b=((w*2+31)//32)*4;payload=bytearray()
    for y in range(h):
        for plane in planes:
            row=bytearray(b)
            for x in range(w):row[x//4]|=plane[y][x]<<(6-2*(x%4))
            payload+=row
    return struct.pack('<12I',0x5555,600,600,b,h,w,0,4,2,0,0,0)+payload

def exercise(a,root):
    profiles=Path(a.profiles);reference={tuple(map(int,r[:3])):list(map(int,r[3:])) for r in csv.reader(Path(a.reference).open())}
    palette=[(255,0,0),(0,255,0),(0,0,255),(255,255,255),(0,0,0),(17,34,51)]
    w,h=9,257
    rgb=[[palette[(x+2*y)%len(palette)] for x in range(w)] for y in range(h)]
    source=root/'RGB input.png'
    png(source,w,h,b''.join(b'\0'+bytes(v for pixel in row for v in pixel) for row in rgb),color=2)
    def run(out,extra=()):
        return subprocess.run([a.cli,'cmyk-prn',source,out,'--printer-icc',profiles/'cmyk.icc',
                               '--source-icc',profiles/'srgb.icc','--dpi-x','600','--dpi-y','600',*extra],capture_output=True,text=True)
    if a.case=='order':
        curve=root/'c.csv';curve.write_text('0,0\n1,0\n')
        extra=['--curve-c',str(curve)]
        base=root/'base';r=run(base,extra);require(r.returncode==0,r.stderr)
        data=(base/'output.prn').read_bytes();b=((w*2+31)//32)*4
        logical=[]
        for c,name in enumerate('CMYK'):
            values=[]
            for y in range(h):
                row=data[48+(y*4+c)*b:48+(y*4+c+1)*b]
                values.append([(row[x//4]>>(6-2*(x%4)))&3 for x in range(w)])
            logical.append(values)
            require(gray_png(base/(name+'-codes.png'))==[[v*85 for v in row] for row in values],'Base preview is not actual PRN codes')
        for order in ['KCMY','YKCM','CMYK']:
            out=root/order;r=run(out,[*extra,'--output-order',order]);require(r.returncode==0,r.stderr)
            require('output order='+order in r.stdout,'CLI did not report actual output order')
            expected=bytearray(data[:48])
            for y in range(h):
                for name in order:
                    c='CMYK'.index(name);expected+=data[48+(y*4+c)*b:48+(y*4+c+1)*b]
            require((out/'output.prn').read_bytes()==expected,'Order must only permute channel byte segments')
            m=json.loads((out/'manifest.json').read_text())
            require(m['channels']==list('CMYK') and m['output_ink_order']==list(order),'Logical/output order confused')
            require(m['mode_revision']==1 and m['source_index_by_output_slot']==['CMYK'.index(c) for c in order],'Prepared mapping missing')
            require(m['output_slot_previews']==[c+'-codes.png' for c in order],'Slot preview labels differ')
            require(m['mode']==('cmyk2-reference' if order=='CMYK' else 'cmyk2-reference-'+order),'Mode ID differs')
            for name in 'CMYK':
                require((out/(name+'.pfm')).read_bytes()==(base/(name+'.pfm')).read_bytes(),'Ordering changed continuous values')
                require((out/(name+'-codes.png')).read_bytes()==(base/(name+'-codes.png')).read_bytes(),'Curve/preview follows wrong ink')
                require(m['effective_levels_by_ink'][name]==m['effective_levels'],'Effective levels evidence differs')
        for i,order in enumerate(['CCMY','CMY','CMYKGBRO','cmyk','CMYX','']):
            out=root/f'bad-order-{i}';r=run(out,['--output-order',order])
            require(r.returncode!=0 and not out.exists(),'Invalid order published output')
    elif a.case in ['golden','curves']:
        out=root/'result';extra=[]
        if a.case=='curves':
            for name,content in [('c','0,0\n1,0\n'),('m','0,0\n1,0.5\n'),('k','0,1\n1,1\n')]:
                curve=root/(name+'.csv');curve.write_text(content);extra+=['--curve-'+name,str(curve)]
        result=run(out,extra);require(result.returncode==0,result.stderr)
        planes=[[[0]*w for _ in range(h)] for _ in range(4)]
        for c,name in enumerate('CMYK'):
            ow,oh,values=pfm(out/(name+'.pfm'));require((ow,oh)==(w,h),'Continuous grid differs')
            for y in range(h):
                for x in range(w):
                    v=f32(reference[rgb[y][x]][c]/65535)
                    require(abs(values[y*w+x]-v)<1e-7,'ICC result differs from original reference')
                    corrected=v
                    if a.case=='curves':
                        if c==0:corrected=0
                        if c==1:corrected=f32(v*0.5)
                        if c==3:corrected=1
                    planes[c][y][x]=code(corrected,x,y)
            require((out/(name+'-codes.png')).read_bytes().startswith(b'\x89PNG'),'Code preview missing')
        expected=pack(planes,w,h);require((out/'output.prn').read_bytes()==expected,'PRN differs from independent expectation')
        readback=subprocess.run([a.probe,out/'output.prn','2','--all-channels'],capture_output=True,text=True)
        require(readback.returncode==0,readback.stderr)
        require([int(v,16) for v in readback.stdout.split()]==[planes[c][y][x] for y in range(h) for c in range(4) for x in range(w)],'Reader four-channel codes differ')
        manifest=json.loads((out/'manifest.json').read_text())
        require(manifest['mode']=='cmyk2-reference' and manifest['channels']==list('CMYK'),'Mode evidence missing')
        require(manifest['dpi']==[600,600] and manifest['bpp']==2 and manifest['halftone']=='ordered8x8','Raster settings missing')
        require(manifest['curves'][0]==([[0,0],[1,0]] if a.case=='curves' else []),'Curve settings missing')
        if a.case=='golden':
            repeat=root/'repeat';require(run(repeat).returncode==0,'Repeat failed')
            for f in out.iterdir():require(f.read_bytes()==(repeat/f.name).read_bytes(),'Nondeterministic delivery')
            with ThreadPoolExecutor(2) as pool:results=list(pool.map(lambda _:run(root/'race'),range(2)))
            require(sum(r.returncode==0 for r in results)==1,'Expected one output-directory winner')
            require((root/'race'/'output.prn').read_bytes()==expected,'Concurrent output incomplete')
    else:
        invalid=root/'invalid.csv';invalid.write_text('0,1\n1,0\n')
        for i,extra in enumerate([['--dpi-x','0'],['--curve-c',str(invalid)],['--halftone','legacy'],
                                   ['--width-mm','10'],['--curve-z',str(invalid)],['--dpi-y','3.5']]):
            out=root/f'bad-{i}';require(run(out,extra).returncode!=0,'Accepted invalid configuration')
            require(not out.exists(),'Invalid job created output')
        # 缺失 DPI 不能被静默猜测。
        out=root/'no-dpi'
        r=subprocess.run([a.cli,'cmyk-prn',source,out,'--printer-icc',profiles/'cmyk.icc','--source-icc',profiles/'srgb.icc'],capture_output=True,text=True)
        require(r.returncode!=0 and not out.exists(),'Missing DPI was accepted')
        out=root/'existing';out.mkdir();(out/'keep.txt').write_text('keep')
        require(run(out).returncode!=0 and (out/'keep.txt').read_text()=='keep','Existing directory modified')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('case',choices=['golden','curves','reject','order']);p.add_argument('cli');p.add_argument('probe');p.add_argument('profiles');p.add_argument('reference');a=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:exercise(a,Path(tmp))
