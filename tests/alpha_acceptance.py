"""透明输入与手算白底 RGB 对拍；不依赖图像工具库生成参考。"""
import sys
import subprocess
import tempfile
from pathlib import Path
from color_acceptance import make_tiff, chunk
from acceptance import png, require
import struct
import zlib
import json

cli, probe, gray_probe, resources = sys.argv[1:]
icc = (Path(resources)/'icc/srgb.icc').read_bytes()
rgba = bytes([255,0,7,0, 0,255,0,255, 10,20,200,128,
              255,80,0,64, 0,0,0,1, 17,34,51,254])
reference = bytes((rgba[i+c]*rgba[i+3]+255*(255-rgba[i+3])+127)//255
                  for i in range(0,len(rgba),4) for c in range(3))

def write_png(path, pixels, channels, transparent=None):
    stride=3*channels
    png(path,3,2,b'\0'+pixels[:stride]+b'\0'+pixels[stride:],color=6 if channels==4 else 2)
    data=path.read_bytes()
    tags=chunk(b'iCCP',b'profile\0\0'+zlib.compress(icc))
    if transparent is not None: tags+=chunk(b'tRNS',struct.pack('>3H',*transparent))
    path.write_bytes(data[:33]+tags+data[33:])

with tempfile.TemporaryDirectory() as temp:
    root=Path(temp); source=root/'source.dat'; ref=root/'ref.png'
    def check(expected, orientation=1):
        # 归一方向后的手算预期，检查 ICC 字节、像素、灰度入口拒绝。
        result=subprocess.run([probe,source],capture_output=True,text=True)
        require(result.returncode==0,result.stderr)
        fields=result.stdout.split()
        w,h=(2,3) if orientation>=5 else (3,2)
        require(fields[:3]==list(map(str,(w,h,orientation))),'orientation')
        require(bytes.fromhex(fields[3])==expected,'alpha composite RGB mismatch')
        require(bytes.fromhex(fields[4])==icc,'ICC lost')
        require(subprocess.run([gray_probe,source],capture_output=True).returncode!=0,'gray accepted RGBA')
    write_png(source,rgba,4);check(reference)
    # 半透明输入与相同 RGB/ICC 的不透明参考，完整 RIP 输出必须相同。
    write_png(ref,reference,3)
    for image,name in [(source,'rgba'),(ref,'rgb')]:
        r=subprocess.run([cli,'cmyk-prn',image,root/name,'--dpi-x','600','--dpi-y','600','--printer-icc',Path(resources)/'icc/cmyk.icc'],capture_output=True,text=True)
        require(r.returncode==0,r.stderr)
    require(json.loads((root/'rgba/manifest.json').read_text())['alpha_processing']=='source-encoded-white-composite','missing alpha audit')
    require(json.loads((root/'rgb/manifest.json').read_text())['alpha_processing']=='none','opaque marked as alpha')
    for name in ['output.prn','C.pfm','M.pfm','Y.pfm','K.pfm','source.icc']:
        require((root/'rgba'/name).read_bytes()==(root/'rgb'/name).read_bytes(),'RIP differs: '+name)
    rgb=bytes(rgba[i+c] for i in range(0,len(rgba),4) for c in range(3))
    write_png(source,rgb,3,(255,0,7));check(bytes([255,255,255])+rgb[3:])
    for endian in ['<','>']:
        for ori in range(1,9):
            expected=bytearray(18);w=2 if ori>=5 else 3
            for y in range(2):
                for x in range(3):
                    ox,oy={1:(x,y),2:(2-x,y),3:(2-x,1-y),4:(x,1-y),5:(y,x),6:(1-y,x),7:(1-y,2-x),8:(y,2-x)}[ori]
                    expected[(oy*w+ox)*3:(oy*w+ox+1)*3]=reference[(y*3+x)*3:(y*3+x+1)*3]
            make_tiff(source,icc,ori,endian,True,rgba=rgba);check(expected,ori)
    # 预乘样本直接加上白底剩余量，不应再次乘 alpha。
    associated=bytes([0,0,0,0, 0,255,0,255, 5,10,100,128,
                      64,20,0,64, 0,0,0,1, 17,34,51,254])
    expected=bytes(associated[i+c]+255-associated[i+3] for i in range(0,24,4) for c in range(3))
    make_tiff(source,icc,rgba=associated,extra_type=1);check(expected)
    for kind in [0,None]:
        make_tiff(source,icc,rgba=rgba,extra_type=kind)
        require(subprocess.run([probe,source],capture_output=True).returncode!=0,'ambiguous extra sample accepted')
    make_tiff(source,icc,rgba=rgba,extra_type=1)
    require(subprocess.run([probe,source],capture_output=True).returncode!=0,'invalid premultiplied samples accepted')
print('RGBA decode/composite/ICC/orientation/RIP passed')
