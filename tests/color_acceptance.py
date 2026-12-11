"""彩色输入与连续输出验收。手写源文件，PFM 按公开头与小端 float 独立读回。"""
import argparse
import csv
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from acceptance import png,require

RGB=bytes([255,0,0, 0,255,0, 0,0,255, 255,255,255, 0,0,0, 17,34,51])
def chunk(tag,data):return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
def make_png(path,icc=None,alpha=False):
    pixels=RGB if not alpha else b''.join(RGB[i:i+3]+b'\xff' for i in range(0,len(RGB),3))
    n=12 if alpha else 9
    png(path,3,2,b'\0'+pixels[:n]+b'\0'+pixels[n:],color=6 if alpha else 2)
    if icc:
        data=path.read_bytes();path.write_bytes(data[:33]+chunk(b'iCCP',b'profile\0\0'+zlib.compress(icc))+data[33:])
def make_bmp(path,icc=None,top=False):
    size=124 if icc else 40;offset=14+size;data=bytearray()
    for y in ([0,1] if top else [1,0]):
        row=RGB[y*9:(y+1)*9];data+=b''.join(row[i:i+3][::-1] for i in range(0,9,3))+b'\0'*3
    dib=bytearray(size);struct.pack_into('<IiiHHIIiiII',dib,0,size,3,-2 if top else 2,1,24,0,24,0,0,0,0)
    if icc:
        struct.pack_into('<I',dib,56,0x4d424544);struct.pack_into('<II',dib,112,size+24,len(icc))
    path.write_bytes(struct.pack('<2sIHHI',b'BM',offset+24+len(icc or b''),0,0,offset)+dib+data+(icc or b''))
def make_tiff(path,icc=None,orientation=1,endian='<',compressed=False,planar=1,rgba=None,extra_type=2):
    pixels=RGB if rgba is None else rgba
    channels=3 if rgba is None else 4
    raw=zlib.compress(pixels) if compressed else pixels
    entries=[(256,4,1,3),(257,4,1,2),(258,3,channels,struct.pack(endian+str(channels)+'H',*([8]*channels))),
             (259,3,1,8 if compressed else 1),(262,3,1,2),(273,4,1,None),
             (274,3,1,orientation),(277,3,1,channels),(278,4,1,2),(279,4,1,len(raw)),(284,3,1,planar)]
    if rgba is not None and extra_type is not None:entries.append((338,3,1,extra_type))
    if icc:entries.append((34675,7,len(icc),icc))
    entries.sort();base=8+2+12*len(entries)+4
    pixel=base+sum(len(v) for _,_,_,v in entries if isinstance(v,bytes) and len(v)>4)
    extra=bytearray();encoded=bytearray()
    for tag,kind,count,value in entries:
        if isinstance(value,bytes):
            field=(struct.pack(endian+'I',base+len(extra)) if len(value)>4 else value.ljust(4,b'\0'))
            if len(value)>4:extra+=value
        elif value is None:field=struct.pack(endian+'I',pixel)
        else:field=struct.pack(endian+('H' if kind==3 else 'I'),value).ljust(4,b'\0')
        encoded+=struct.pack(endian+'HHI',tag,kind,count)+field
    path.write_bytes((b'II' if endian=='<' else b'MM')+struct.pack(endian+'HI',42,8)+
                     struct.pack(endian+'H',len(entries))+encoded+struct.pack(endian+'I',0)+extra+raw)
def orient(orientation):
    w,h=(2,3) if orientation>=5 else (3,2);result=bytearray(18)
    for y in range(2):
        for x in range(3):
            ox,oy={1:(x,y),2:(2-x,y),3:(2-x,1-y),4:(x,1-y),5:(y,x),6:(1-y,x),7:(1-y,2-x),8:(y,2-x)}[orientation]
            result[(oy*w+ox)*3:(oy*w+ox+1)*3]=RGB[(y*3+x)*3:(y*3+x+1)*3]
    return w,h,bytes(result)
def pfm(path):
    with path.open('rb') as f:
        require(f.readline()==b'Pf\n','PFM type');w,h=map(int,f.readline().split());require(f.readline()==b'-1.0\n','PFM endian')
        data=f.read();require(len(data)==w*h*4,'PFM length');raw=struct.unpack('<'+'f'*(w*h),data)
    return w,h,[v for y in reversed(range(h)) for v in raw[y*w:(y+1)*w]]
def run(cli,source,output,profiles,extra=()):
    prefix=[cli] if isinstance(cli,str) else cli
    return subprocess.run([*prefix,source,output,'--printer-icc',profiles/'cmyk.icc',*extra],capture_output=True,text=True)
def exercise(a,folder):
    data=Path(a.data);profiles=Path(a.icc_dir);icc=(profiles/'srgb.icc').read_bytes();source=folder/'input.dat'
    if a.case=='formats':
        samples=[]
        make_png(source,icc);samples.append((source.read_bytes(),1))
        for top in [False,True]:make_bmp(source,icc,top);samples.append((source.read_bytes(),1 if top else 4))
        for end in ['<','>']:
            for orientation in range(1,9):make_tiff(source,icc,orientation,end,True);samples.append((source.read_bytes(),orientation))
        reference={tuple(map(int,r[:3])):list(map(int,r[3:])) for r in csv.reader((data/'reference.csv').open())}
        for i,(bytes_,ori) in enumerate(samples):
            source.write_bytes(bytes_);p=subprocess.run([a.probe,source],capture_output=True,text=True)
            require(p.returncode==0,p.stderr);fields=p.stdout.split();w,h,rgb=orient(ori if i>=3 else 1)
            require(list(map(int,fields[:3]))==[w,h,ori],'source geometry/orientation')
            require(bytes.fromhex(fields[3])==rgb,'RGB order/orientation');require(bytes.fromhex(fields[4])==icc,'ICC bytes lost')
            output=folder/f'out-{i}';result=run(a.cli,source,output,profiles);require(result.returncode==0,result.stderr)
            manifest=json.loads((output/'manifest.json').read_text());require(manifest['source_origin']=='embedded','source origin')
            require((output/'source.icc').read_bytes()==icc,'selected ICC not saved')
            for c,name in enumerate('CMYK'):
                ow,oh,values=pfm(output/(name+'.pfm'));require((ow,oh)==(w,h),'output grid')
                expected=[reference[tuple(rgb[j:j+3])][c]/65535 for j in range(0,len(rgb),3)]
                require(all(abs(x-y)<1e-7 for x,y in zip(values,expected)),'continuous reference mismatch')
                require((output/(name+'.png')).read_bytes().startswith(b'\x89PNG'),'missing preview')
    elif a.case=='policy':
        make_png(source)
        result=run(a.cli,source,folder/'missing',profiles);require(result.returncode!=0,'silent sRGB');require(not (folder/'missing').exists(),'invalid output exists')
        for i,extra in enumerate([['--assume-srgb','yes'],['--source-icc',str(profiles/'srgb.icc')]]):
            result=run(a.cli,source,folder/f'yes-{i}',profiles,extra);require(result.returncode==0,result.stderr)
        make_tiff(source,b'bad profile')
        result=run(a.cli,source,folder/'broken',profiles,['--assume-srgb','yes']);require(result.returncode!=0,'broken embedded fallback')
        result=run(a.cli,source,folder/'override',profiles,['--source-icc',str(profiles/'srgb.icc')]);require(result.returncode==0,result.stderr)
        dst=folder/'repeat';make_png(source,icc);require(run(a.cli,source,dst,profiles).returncode==0,'first publish')
        before=(dst/'C.pfm').read_bytes();require(run(a.cli,source,dst,profiles).returncode!=0,'overwrote directory');require((dst/'C.pfm').read_bytes()==before,'changed original')
    elif a.case=='reject':
        make_png(source,icc)
        for i,extra in enumerate([['--intent','wrong'],['--source-icc','missing.icc'],['--bpc','guess'],['--width-mm','10'],['--intent','relative','--intent','relative']]):
            dst=folder/f'bad-{i}';require(run(a.cli,source,dst,profiles,extra).returncode!=0,'accepted invalid options');require(not dst.exists(),'invalid options wrote output')
        make_tiff(source,icc,planar=2);require(run(a.cli,source,folder/'planar',profiles).returncode!=0,'accepted planar TIFF')
        make_png(source,icc);source.write_bytes(source.read_bytes()[:-10]);require(run(a.cli,source,folder/'truncated',profiles).returncode!=0,'accepted truncated')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('case',choices=['formats','policy','reject']);p.add_argument('cli');p.add_argument('probe');p.add_argument('data');p.add_argument('--icc-dir',required=True,help='Shared resource/icc directory');p.add_argument('--unified',action='store_true');a=p.parse_args()
    if a.unified:a.cli=[a.cli,'cmyk']
    with tempfile.TemporaryDirectory() as folder:exercise(a,Path(folder))
