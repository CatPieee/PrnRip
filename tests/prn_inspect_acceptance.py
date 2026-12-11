"""统一入口的 PRN 诊断验收：两种独立手写头、真实 raw 码统计与错误路径。"""
from pathlib import Path
import hashlib
import struct
import subprocess
import sys
import tempfile
from acceptance import require
cli=str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);path=root/'sample BYHX.prn'
    words=[0x58485942,4,5,2,2,2,360,600,0,4,1,3,2]+[0]*8
    data=struct.pack('<21I',*words)+bytes.fromhex('1b400000 c9800000 e4c00000 36000000')
    path.write_bytes(data)
    def run(*args):return subprocess.run([cli,'inspect',path,*args],capture_output=True,text=True,timeout=30)
    r=run();require(r.returncode==0,r.stderr)
    for text in ['BYHX84','Header bytes: 84','Size: 5 x 2','Channels: 2','Bpp: 2','DPI: 360 x 600',
                 'Version: 4','Pass: 3','Channel 0: 0=2 1=3 2=2 3=3','Channel 1: 0=3 1=2 2=3 3=2']:
        require(text in r.stdout,'missing diagnostic: '+text+'\n'+r.stdout)
    menu=subprocess.run([cli],input=f'8\n"{path}"\n\n0\n',capture_output=True,text=True,timeout=30)
    require(menu.returncode==0 and r.stdout in menu.stdout,'menu inspection differs')
    require(hashlib.sha256(path.read_bytes()).digest()==hashlib.sha256(data).digest(),'inspection modified input')
    require(run('--bpp','1').returncode!=0,'BYHX explicit depth conflict accepted')
    # 原 48 字节格式仍可从同一个入口查看。
    path.write_bytes(struct.pack('<12I',0x5555,600,1800,4,2,5,0,1,2,0,0,0)+bytes.fromhex('1b400000 e4c00000'))
    r=run();require(r.returncode==0 and 'Hoson48' in r.stdout and 'Header bytes: 48' in r.stdout,r.stderr)
    for field,value in [(8,1),(5,3),(1,99)]:
        bad=words.copy();bad[field]=value;path.write_bytes(struct.pack('<21I',*bad)+data[84:])
        require(run().returncode!=0,'unsupported BYHX accepted')
    path.write_bytes(data[:-1]);require(run().returncode!=0,'truncated input accepted')
    path.write_bytes(data+b'\0');require(run().returncode!=0,'trailing data accepted')
print('Unified BYHX/Hoson inspection, menu, stats and failure handling verified')
