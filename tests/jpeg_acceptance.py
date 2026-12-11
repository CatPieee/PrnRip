"""JPEG 像素/元数据与有损解码后的等价 PNG RIP 对照。"""
from pathlib import Path
import subprocess
import sys
import tempfile
case,client,cli,resources=sys.argv[1:]
with tempfile.TemporaryDirectory(prefix='prnrip-jpeg-') as tmp:
    root=Path(tmp);resources=Path(resources)
    subprocess.run([client,'fixtures' if case=='rip' else case,tmp,str(resources/'icc/srgb.icc')],check=True)
    if case=='rip':
        for command,a,b in [('cmyk-prn','rgb.jpg','reference.png'),('gray1','gray.jpg','gray.png'),('s01-gray2','gray.jpg','gray.png')]:
            for i,name in enumerate([a,b]):
                output=root/(command+str(i));args=[cli,command,str(root/name),str(output),'--dpi-x','600','--dpi-y','600']
                if command=='cmyk-prn':
                    args+=['--printer-icc',str(resources/'icc/cmyk.icc')]
                    if name.endswith('png'):args+=['--source-icc',str(resources/'icc/srgb.icc')]
                else:args+=['--polarity','direct','--halftone','ordered8x8']
                subprocess.run(args,check=True,capture_output=True)
            p=root/(command+'0');q=root/(command+'1')
            if command=='cmyk-prn':
                for name in ['output.prn','C.pfm','M.pfm','Y.pfm','K.pfm','source.icc']:
                    assert (p/name).read_bytes()==(q/name).read_bytes(),name
            else:assert p.read_bytes()==q.read_bytes()
