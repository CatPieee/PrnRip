"""统一入口验收：菜单与命令行对拍，覆盖空格路径、取消、EOF 和关闭颜色模块。"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from acceptance import png, require
from color_acceptance import make_png

cli, color, profiles = str(Path(sys.argv[1]).resolve()), sys.argv[2]=='1', Path(sys.argv[3]).resolve()
def menu(lines, cwd=None):
    return subprocess.run([cli], input='\n'.join(map(str,lines))+'\n',capture_output=True,text=True,timeout=30,cwd=cwd)
with tempfile.TemporaryDirectory() as temp:
    root=Path(temp);gray=root/'gray source.png'
    png(gray,5,2,bytes([0,0,85,170,255,85,0,255,128,127,42,213]))
    for choice,mode in [('3','gray1'),('4','s01-gray2')]:
        output=root/(mode+' menu.prn');reference=root/(mode+' cli.prn')
        result=menu([choice,'"'+str(gray)+'"',output,'600','1800','direct','ordered8x8','','','0'])
        require(result.returncode==0,result.stderr)
        require(output.exists(),'menu did not create gray output: '+result.stdout)
        subprocess.run([cli,mode,gray,reference,'--dpi-x','600','--dpi-y','1800',
                        '--polarity','direct','--halftone','ordered8x8'],check=True,capture_output=True)
        require(output.read_bytes()==reference.read_bytes(),'menu differs from gray CLI')
    for lines in [['invalid','0'],['3',':q','0'],['3']]:
        result=menu(lines);require(result.returncode==0,'menu cancel/EOF failed')
    result=menu(['3',root/'missing.png',root/'failed.prn','600','600','direct','legacy','','','0'])
    require(result.returncode==0 and not (root/'failed.prn').exists(),'failed task damaged menu')
    help_=subprocess.run([cli,'--help'],capture_output=True,text=True,check=True)
    require('gray1' in help_.stdout and 's01-gray2' in help_.stdout,'unified help incomplete')
    english=menu(['9','invalid','0'])
    require(not re.search(r'[\u3400-\u9fff]',english.stdout+english.stderr),'menu/help diagnostics must be English')
    # 默认值、物理尺寸和曲线均由菜单传给原命令，整份 PRN 应保持一致。
    curve=root/'曲线 table.csv';curve.write_text('input,output\n0,0\n0.5,0.25\n1,1\n')
    output=root/'尺寸 menu.prn';reference=root/'尺寸 cli.prn'
    result=menu(['4',gray,output,'','','','','0.254','0.127',curve,'0'])
    require(result.returncode==0 and output.exists(),'default/geometry/curve prompts failed')
    subprocess.run([cli,'s01-gray2',gray,reference,'--dpi-x','600','--dpi-y','600',
                    '--polarity','direct','--halftone','ordered8x8','--width-mm','0.254',
                    '--height-mm','0.127','--tone-curve',curve],check=True,capture_output=True)
    require(output.read_bytes()==reference.read_bytes(),'menu geometry/curve differs')
    if color:
        source=root/'rgb source.png';make_png(source,(profiles/'srgb.icc').read_bytes())
        output=root/'color menu';reference=root/'color cli'
        result=menu(['5',source,output,profiles/'cmyk.icc',profiles/'srgb.icc','relative','no','','0'])
        require(result.returncode==0 and (output/'manifest.json').exists(),'color menu failed: '+result.stdout+result.stderr)
        subprocess.run([cli,'cmyk',source,reference,'--printer-icc',profiles/'cmyk.icc','--source-icc',profiles/'srgb.icc'],check=True,capture_output=True)
        for file in output.iterdir():require(file.read_bytes()==(reference/file.name).read_bytes(),'color menu differs: '+file.name)
        raster=root/'CMYK PRN menu'
        result=menu(['2',source,raster,'','',profiles/'srgb.icc','','','600','600','','','','','','','','0'])
        require(result.returncode==0 and (raster/'output.prn').exists(),'CMYK PRN menu failed: '+result.stdout+result.stderr)
        direct=root/'CMYK PRN cli'
        subprocess.run([cli,'cmyk-prn',source,direct,'--printer-icc',profiles/'cmyk.icc','--source-icc',profiles/'srgb.icc','--dpi-x','600','--dpi-y','600'],check=True,capture_output=True)
        for file in raster.iterdir():require(file.read_bytes()==(direct/file.name).read_bytes(),'CMYK PRN menu differs: '+file.name)
        # 不在项目目录运行时，回车仍应选到项目的测试 ICC，输出应与显式路径一致。
        default=root/'default printer icc'
        result=menu(['5',source,default,'',profiles/'srgb.icc','','','','0'],cwd=root)
        require(result.returncode==0 and (default/'manifest.json').exists(),'default printer ICC failed outside project: '+result.stdout+result.stderr)
        require(str(profiles/'cmyk.icc') in result.stdout,'default printer ICC path not shown')
        require(not re.search(r'[\u3400-\u9fff]',result.stdout+result.stderr),'color prompts must be English')
        for file in output.iterdir():require(file.read_bytes()==(default/file.name).read_bytes(),'default ICC output differs: '+file.name)
        bad=root/'bad printer icc'
        result=menu(['5',source,bad,root/'missing.icc',profiles/'srgb.icc','','','','0'])
        require(not bad.exists(),'invalid explicit printer ICC silently used default')
        # 留空源 ICC：优先内嵌；无内嵌时仅显式 yes 才可回退。
        for embedded,allow,success in [(True,'',True),(False,'',False),(False,'yes',True)]:
            make_png(source,(profiles/'srgb.icc').read_bytes() if embedded else None)
            dst=root/f'policy-{embedded}-{allow}'
            result=menu(['5',source,dst,profiles/'cmyk.icc','',allow,'','','','0'])
            require(result.returncode==0 and (dst/'manifest.json').exists()==success,'menu ICC policy differs')
        # 新的尺寸选项必须从统一菜单传到同一计算入口，两个颜色命令都覆盖。
        make_png(source,(profiles/'srgb.icc').read_bytes())
        for choice,command in [('5','cmyk'),('2','cmyk-prn')]:
            dst=root/(command+' geometry menu');ref=root/(command+' geometry cli')
            lines=[choice,source,dst,'',profiles/'srgb.icc','','']
            if choice=='2':lines.insert(3,'')
            if choice=='2':lines+=['720','600']
            lines+=['0.254','0.127']
            if choice=='5':lines+=['720','600']
            else:lines+=['','','','','','']
            result=menu(lines+['0'])
            require((dst/'manifest.json').exists(),'color geometry menu failed: '+result.stdout+result.stderr)
            subprocess.run([cli,command,source,ref,'--printer-icc',profiles/'cmyk.icc','--source-icc',profiles/'srgb.icc',
                            '--dpi-x','720','--dpi-y','600','--width-mm','0.254','--height-mm','0.127'],check=True,capture_output=True)
            for file in dst.iterdir():require(file.read_bytes()==(ref/file.name).read_bytes(),'color geometry menu differs: '+file.name)
        # B 阶段最小墨序选项仍集中在菜单 5，与 CLI 使用同一份准备/执行配置。
        dst=root/'KCMY menu';ref=root/'KCMY cli'
        result=menu(['2',source,dst,'','',profiles/'srgb.icc','','','720','600','','','KCMY','','','','','0'])
        require((dst/'manifest.json').exists(),'KCMY menu failed: '+result.stdout+result.stderr)
        subprocess.run([cli,'cmyk-prn',source,ref,'--printer-icc',profiles/'cmyk.icc','--source-icc',profiles/'srgb.icc',
                        '--dpi-x','720','--dpi-y','600','--output-order','KCMY'],check=True,capture_output=True)
        for file in dst.iterdir():require(file.read_bytes()==(ref/file.name).read_bytes(),'KCMY menu differs: '+file.name)
    else:
        for command in ['cmyk','cmyk-prn','preset']:
            result=subprocess.run([cli,command,'input','output'],capture_output=True,text=True)
            require(result.returncode!=0 and 'PRNRIP_ENABLE_COLOR' in result.stderr,'disabled color not explained')
        result=menu(['7','0'])
        require('PRNRIP_ENABLE_COLOR' in result.stderr,'disabled preset menu not explained')
print('Unified menu, gray/color dispatch, cancellation and input paths verified')
