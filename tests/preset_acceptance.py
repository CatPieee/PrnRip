"""输出 ICC 关联的独立验收；方案、路径及预期由 Python 写入，不依赖 C++ 序列化。"""
from pathlib import Path
import copy
import json
import shutil
import subprocess
import sys
import tempfile
from acceptance import require, png

case,cli,resources=sys.argv[1],str(Path(sys.argv[2]).resolve()),Path(sys.argv[3]).resolve()
def run(*args,cwd=None,text=None):
    return subprocess.run([cli,*map(str,args)],cwd=cwd,input=text,text=True,capture_output=True,timeout=30)

with tempfile.TemporaryDirectory(prefix='prnrip-preset-') as tmp:
    root=Path(tmp);bundle=root/'方案 bundle';bundle.mkdir();(bundle/'files').mkdir()
    mode=bundle/'files'/'mode.json';icc=bundle/'files'/'output.icc';preset=bundle/'print.json'
    shutil.copyfile(resources/'modes/cmyk2-reference-KCMY.json',mode)
    shutil.copyfile(resources/'icc/cmyk.icc',icc)
    definition=dict(schema=1,id='test "preset"\n方案',revision=2,raster_mode='files/mode.json',output_icc='files/output.icc')
    def save(d=definition):preset.write_text(json.dumps(d,ensure_ascii=False),encoding='utf-8')
    save()
    source=root/'rgb.png';png(source,5,2,b'\0'+bytes(range(15))+b'\0'+bytes(range(255,240,-1)),color=2)
    def rip(dst,*extra):
        return run('cmyk-prn',source,dst,'--source-icc',resources/'icc/srgb.icc',
                   '--dpi-x','720','--dpi-y','600',*extra,cwd=root)
    if case=='paths':
        for candidate in [preset,resources/'presets/generic-cmyk2.json',resources/'presets/generic-kcmy2.json']:
            r=run('preset','inspect',candidate,cwd=root);require(r.returncode==0,r.stderr)
            require('CMYK' in r.stdout and 'Output ICC' in r.stdout,'inspect evidence missing')
        moved=root/'relocated';shutil.copytree(bundle,moved)
        shutil.rmtree(bundle)
        r=run('preset','inspect',moved/'print.json',cwd=resources);require(r.returncode==0,'relative paths depend on cwd: '+r.stderr)
        # 绝对路径同样可用；不展开环境变量或 ~，避免存在隐式路径来源。
        d=copy.deepcopy(definition);d['raster_mode']=str(moved/'files/mode.json');d['output_icc']=str(moved/'files/output.icc')
        absolute=root/'absolute.json';absolute.write_text(json.dumps(d));require(run('preset','inspect',absolute).returncode==0,'absolute paths rejected')
    elif case=='reject':
        r=run('preset','inspect',icc)
        require(r.returncode!=0 and str(icc) in r.stderr and 'ICC profile' in r.stderr and 'not JSON' in r.stderr,
                'ICC selected as preset needs a file-specific type diagnostic: '+r.stderr)
        for content in [b'',b' \r\n\t',b'\xef\xbb\xbf\n']:
            preset.write_bytes(content);r=run('preset','inspect',preset)
            require(r.returncode!=0 and str(preset) in r.stderr and 'no JSON content' in r.stderr,'empty preset lacks context')
        save()
        bad=[]
        for field,value in [('schema',2),('schema',True),('schema',1.0),('revision',0),('revision',4294967296),('id',''),
                            ('raster_mode',''),('output_icc',''),('output_icc',False),('extra',1),('output_icc','bad\0path')]:
            d=copy.deepcopy(definition);d[field]=value;bad.append(json.dumps(d))
        for key in definition:
            d=copy.deepcopy(definition);del d[key];bad.append(json.dumps(d))
        raw=json.dumps(definition);bad += ['[]',raw+' trailing',raw[:-1],raw.replace('"schema": 1','"schema": 1,"schema": 1'),' '*1048577,'['*40+'0'+']'*40]
        for i,text in enumerate(bad):
            preset.write_text(text);dst=root/f'bad-{i}'
            require(run('preset','inspect',preset).returncode!=0,'invalid preset accepted '+str(i))
            r=rip(dst,'--preset',preset);require(r.returncode!=0 and not dst.exists(),'invalid preset published '+str(i))
        for ref in ['missing.icc','files','files/mode.json']:
            d=copy.deepcopy(definition);d['output_icc']=ref;save(d)
            require(run('preset','inspect',preset).returncode!=0,'invalid ICC reference accepted')
        save();icc.write_bytes((resources/'icc/srgb.icc').read_bytes())
        require(run('preset','inspect',preset).returncode!=0,'RGB profile accepted as output CMYK')
        dst=root/'wrong-profile';require(rip(dst,'--preset',preset).returncode!=0 and not dst.exists(),'wrong profile published')
        shutil.copyfile(resources/'icc/cmyk.icc',icc);mode.write_text('{}');save()
        require(run('preset','inspect',preset).returncode!=0,'invalid linked raster mode accepted')
    elif case=='execution':
        direct=root/'direct';linked=root/'linked'
        r=rip(direct,'--mode-file',mode,'--printer-icc',icc);require(r.returncode==0,r.stderr)
        r=rip(linked,'--preset',preset);require(r.returncode==0,r.stderr)
        for f in direct.iterdir():
            if f.name!='manifest.json':require(f.read_bytes()==(linked/f.name).read_bytes(),'preset changed '+f.name)
        m=json.loads((linked/'manifest.json').read_text())
        require(m['preset_id']==definition['id'] and m['preset_revision']==2,'preset identity missing')
        require(m['preset_file']=='preset.json' and m['raster_mode_file']=='raster-mode.json','snapshots missing')
        p=json.loads((linked/'preset.json').read_text());require(p['raster_mode']=='raster-mode.json' and p['output_icc']=='printer.icc','snapshot refers to source paths')
        require((linked/'printer.icc').read_bytes()==icc.read_bytes(),'actual output ICC differs')
        # 删除原始资源后，交付目录内的方案应当可重用，不再依赖原文件。
        shutil.rmtree(bundle);rerun=root/'snapshot-replay'
        r=rip(rerun,'--preset',linked/'preset.json');require(r.returncode==0,r.stderr)
        for name in ['output.prn','C.pfm','M.pfm','Y.pfm','K.pfm','printer.icc']:
            require((linked/name).read_bytes()==(rerun/name).read_bytes(),'snapshot cannot reproduce '+name)
        for i,extra in enumerate([['--printer-icc',resources/'icc/cmyk.icc'],['--mode-file',resources/'modes/cmyk2-reference.json'],['--output-order','KCMY']]):
            for reverse in [False,True]:
                dst=root/f'conflict-{i}-{reverse}';opts=['--preset',linked/'preset.json'];opts=extra+opts if reverse else opts+extra
                r=rip(dst,*opts);require(r.returncode!=0 and not dst.exists(),'conflict silently overridden')
        # 原有意图/BPC与源 ICC 仍可指定，关联方案确实进入同一个 CMM 计算入口。
        direct2=root/'perceptual-direct';linked2=root/'perceptual-preset'
        r=rip(direct2,'--mode-file',linked/'raster-mode.json','--printer-icc',linked/'printer.icc','--intent','perceptual','--bpc','yes');require(r.returncode==0,r.stderr)
        r=rip(linked2,'--preset',linked/'preset.json','--intent','perceptual','--bpc','yes');require(r.returncode==0,r.stderr)
        require((direct2/'output.prn').read_bytes()==(linked2/'output.prn').read_bytes(),'intent/BPC applied differently')
    elif case=='menu':
        r=run(text='\n'.join(['7',str(preset),'0'])+'\n');require(r.returncode==0 and 'KCMY' in r.stdout,'preset inspect menu failed')
        dst=root/'menu';lines=['2',str(source),str(dst),str(preset),str(resources/'icc/srgb.icc'),'relative','no','720','600','','','','','','0']
        r=run(text='\n'.join(lines)+'\n');require((dst/'output.prn').exists(),'preset RIP menu failed: '+r.stdout+r.stderr)
        ref=root/'direct';r=rip(ref,'--preset',preset);require(r.returncode==0,r.stderr)
        for f in dst.iterdir():require(f.read_bytes()==(ref/f.name).read_bytes(),'menu differs: '+f.name)
        for lines in [['7',':q','0'],['7'],['2',':q','0']]:require(run(text='\n'.join(lines)+'\n').returncode==0,'cancel/EOF failed')
    else:raise AssertionError(case)
print('preset',case,'verified')
