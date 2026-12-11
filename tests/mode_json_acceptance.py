"""模式 JSON 的独立验收：Python 写输入/读结果，不依赖 C++ 序列化器自证。

纯模式检查在关闭颜色时同样运行；execution 才需要 ICC 和 RGB 解码。
"""
from concurrent.futures import ThreadPoolExecutor
import json
import struct
from pathlib import Path
import subprocess
import sys
import tempfile
from acceptance import require, png

case, cli, profiles = sys.argv[1], str(Path(sys.argv[2]).resolve()), Path(sys.argv[3]).resolve()

def reference(order='CMYK'):
    return dict(schema=1, id='cmyk2-reference'+('' if order=='CMYK' else '-'+order), revision=1,
                bits_per_sample=2,
                inks=[dict(id=c, levels=[dict(code=n, response=n/3) for n in range(4)]) for c in 'CMYK'],
                output_channels=[dict(slot=i, ink_id=c) for i,c in enumerate(order)])

def run(*args, text=None, cwd=None):
    return subprocess.run([cli,*map(str,args)], input=text, text=True, capture_output=True, timeout=30, cwd=cwd)

def same_mode(actual, expected):
    require(actual.keys()==expected.keys(), 'schema fields differ')
    for k in ('schema','id','revision','bits_per_sample','output_channels'):
        require(actual[k]==expected[k], 'field differs: '+k)
    require(len(actual['inks'])==len(expected['inks']), 'ink count differs')
    for a,e in zip(actual['inks'],expected['inks']):
        require(a['id']==e['id'] and len(a['levels'])==len(e['levels']), 'ink identity differs')
        for al,el in zip(a['levels'],e['levels']):
            require(al['code']==el['code'] and struct.pack('<f',al['response'])==struct.pack('<f',el['response']), 'float32 level differs')

with tempfile.TemporaryDirectory(prefix='prnrip-mode-json-') as temp:
    root=Path(temp); file=root/'模式 source.json'
    mode=reference('KCMY'); file.write_text(json.dumps(mode),encoding='utf-8')
    if case=='roundtrip':
        for order in ['CMYK','KCMY','YKCM']:
            dst=root/(order+'.json'); r=run('mode','save',dst,'--output-order',order)
            require(r.returncode==0,r.stderr); same_mode(json.loads(dst.read_text()),reference(order))
        for order in ['CMYK','KCMY']:
            sample=profiles.parent/'modes'/('cmyk2-reference'+('' if order=='CMYK' else '-KCMY')+'.json')
            r=run('mode','inspect',sample); require(r.returncode==0 and 'supported' in r.stdout,'bundled sample invalid')
            same_mode(json.loads(sample.read_text()),reference(order))
        # 保留 vector 原顺序、任意字符串、uint32 上界、非等距/逆序 raw 和 float32 响应。
        mode['id']='模式 "A"\n\\'; mode['revision']=4294967295
        mode['inks'][0]['levels']=[dict(code=3,response=0),dict(code=1,response=0.12345679),dict(code=0,response=1)]
        mode['inks'].reverse(); mode['output_channels'].reverse()
        file.write_text(json.dumps(mode),encoding='utf-8'); dst=root/'copy.json'
        r=run('mode','save',dst,'--input',file); require(r.returncode==0,r.stderr)
        same_mode(json.loads(dst.read_text()),mode)
        again=root/'again.json'; r=run('mode','save',again,'--input',dst)
        require(r.returncode==0 and again.read_bytes()==dst.read_bytes(),'serialization not stable')
        # 元数据可描述 3bpp；查看须说明四墨执行尚不支持，不能把合法定义误当作执行能力。
        for bits in [1,3,4,8]:
            mode=reference(); mode['bits_per_sample']=bits
            if bits==1:
                for ink in mode['inks']:ink['levels']=[dict(code=0,response=0),dict(code=1,response=1)]
            file.write_text(json.dumps(mode))
            r=run('mode','inspect',file); require(r.returncode==0 and 'unsupported' in r.stdout,'capability not distinguished')
    elif case=='reject':
        bad=[]
        for field,value in [('schema',2),('schema',1.0),('schema',True),('revision',0),('revision',4294967296),
                            ('revision',-1),('revision',1.5),('id',''),('bits_per_sample',256),('inks',[]),('extra',1)]:
            m=reference(); m[field]=value; bad.append(json.dumps(m))
        for field in reference():
            m=reference(); del m[field]; bad.append(json.dumps(m))
        for path,value in [('slot',4294967296),('slot',True),('ink_id','X'),('extra',3)]:
            m=reference(); m['output_channels'][0][path]=value; bad.append(json.dumps(m))
        for field,value in [('code',-1),('code',4294967296),('code',0.0),('response','0'),('response',True),('extra',1)]:
            m=reference(); m['inks'][0]['levels'][0][field]=value; bad.append(json.dumps(m))
        for change in ['duplicate-slot','duplicate-ink','duplicate-code','nonmonotonic','unknown-ink-field']:
            m=reference()
            if change=='duplicate-slot':m['output_channels'][1]['slot']=0
            if change=='duplicate-ink':m['inks'][1]['id']='C'
            if change=='duplicate-code':m['inks'][0]['levels'][1]['code']=0
            if change=='nonmonotonic':m['inks'][0]['levels'][1]['response']=1
            if change=='unknown-ink-field':m['inks'][0]['extra']=1
            bad.append(json.dumps(m))
        raw=json.dumps(reference())
        m=reference(); m['inks'][0]['levels'][1]['response']=1e-100; bad.append(json.dumps(m))
        bad += ['[]','null',raw+' trailing',raw[:-1],raw.replace('"schema": 1','"schema": 1, "schema": 1'),
                raw.replace('"code": 0','"code": 0, "code": 0',1),raw.replace('0.0','NaN',1),
                raw.replace('0.0','1e400',1),'['*40+'0'+']'*40,' '*1048577]
        for i,text in enumerate(bad):
            file.write_text(text); dst=root/f'reject-{i}.json'
            r=run('mode','save',dst,'--input',file)
            require(r.returncode!=0 and not dst.exists(),'bad JSON published: '+str(i))
        file.write_bytes(b'{"id":"\xff"}')
        require(run('mode','inspect',file).returncode!=0,'invalid UTF-8 accepted')
        require(run('mode','inspect',root/'missing').returncode!=0,'missing file accepted')
        require(run('mode','inspect',root).returncode!=0,'directory accepted')
    elif case=='publication':
        dst=root/'protected.json'; dst.write_text('keep')
        require(run('mode','save',dst).returncode!=0 and dst.read_text()=='keep','overwrote file')
        require(run('mode','save',root/'absent'/'x.json').returncode!=0,'created parent')
        require(run('mode','save',file,'--input',file).returncode!=0,'overwrote input')
        dst=root/'race.json'
        with ThreadPoolExecutor(max_workers=2) as pool:
            results=list(pool.map(lambda _:run('mode','save',dst),range(2)))
        require(sorted(r.returncode for r in results)==[0,1],'publication not exclusive')
        same_mode(json.loads(dst.read_text()),reference())
        require(not list(root.glob('.prnrip-*')),'staging files leaked')
        relative=run('mode','save','relative.json',cwd=root)
        require(relative.returncode==0 and (root/'relative.json').exists(),relative.stderr)
    elif case=='menu':
        dst=root/'菜单.json'
        r=run(text='\n'.join(['6','2',str(dst),'','KCMY','0'])+'\n')
        require(r.returncode==0 and dst.exists(),'save menu failed: '+r.stdout+r.stderr)
        same_mode(json.loads(dst.read_text()),reference('KCMY'))
        r=run(text='\n'.join(['6','1',str(dst),'0'])+'\n')
        require(r.returncode==0 and 'KCMY' in r.stdout and 'supported' in r.stdout,'inspect menu failed')
        dst2=root/'copy.json'; r=run(text='\n'.join(['6','2',str(dst2),str(dst),'0'])+'\n')
        require(r.returncode==0 and dst2.read_bytes()==dst.read_bytes(),'copy menu failed')
        for lines in [['6',':q','0'],['6','1',':q','0'],['6'],['6','bad','0']]:
            require(run(text='\n'.join(lines)+'\n').returncode==0,'mode menu cancellation failed')
    elif case=='execution':
        source=root/'rgb.png'; png(source,5,2,b'\x00'+bytes(range(15))+b'\x00'+bytes(range(255,240,-1)),color=2)
        base=['cmyk-prn',source,None,'--printer-icc',profiles/'cmyk.icc','--source-icc',profiles/'srgb.icc',
              '--dpi-x','720','--dpi-y','600']
        def rip(dst,*extra):return run(*[dst if x is None else x for x in base],*extra)
        direct=root/'direct'; loaded=root/'loaded'
        require(rip(direct,'--output-order','KCMY').returncode==0,'baseline failed')
        r=rip(loaded,'--mode-file',file); require(r.returncode==0,r.stderr)
        for p in direct.iterdir():
            if p.name!='manifest.json':require(p.read_bytes()==(loaded/p.name).read_bytes(),'file mode changed '+p.name)
        m=json.loads((loaded/'manifest.json').read_text()); require(m['output_ink_order']==list('KCMY'),'wrong order')
        require(m['raster_mode_file']=='raster-mode.json','effective mode snapshot missing')
        same_mode(json.loads((loaded/'raster-mode.json').read_text()),mode)
        # 曲线仍按逻辑墨色作用；稀疏档位由文件进入实际 PRN，加网不会回退到四档。
        mode['id']='test "mode"\n'; mode['inks'][0]['levels']=[dict(code=3,response=0),dict(code=0,response=1)]
        file.write_text(json.dumps(mode)); curve=root/'c.csv'; curve.write_text('0,0\n1,0\n')
        sparse=root/'sparse'; r=rip(sparse,'--mode-file',file,'--curve-c',curve); require(r.returncode==0,r.stderr)
        data=(sparse/'output.prn').read_bytes()
        for y in range(2): require(data[48+(y*4+1)*4:48+(y*4+1)*4+2]==b'\xff\xc0','C curve/levels lost')
        require(json.loads((sparse/'manifest.json').read_text())['mode']==mode['id'],'mode ID not JSON-escaped')
        # 两种参数顺序都拒绝冲突；合法元数据但不支持的执行组合也须拒绝且不发布。
        for i,extra in enumerate([['--mode-file',file,'--output-order','KCMY'],['--output-order','CMYK','--mode-file',file]]):
            dst=root/f'conflict-{i}'; r=rip(dst,*extra); require(r.returncode!=0 and not dst.exists(),'conflict published')
        mode['bits_per_sample']=3; file.write_text(json.dumps(mode)); dst=root/'unsupported'
        require(rip(dst,'--mode-file',file).returncode!=0 and not dst.exists(),'unsupported execution published')
        mode=reference('KCMY'); file.write_text(json.dumps(mode)); dst=root/'menu output'
        lines=['2',str(source),str(dst),'',str(profiles/'cmyk.icc'),str(profiles/'srgb.icc'),'relative','no','720','600','',str(file),'','','','','0']
        r=run(text='\n'.join(lines)+'\n'); require((dst/'output.prn').exists(),'mode RIP menu failed: '+r.stdout+r.stderr)
        require((dst/'output.prn').read_bytes()==(direct/'output.prn').read_bytes(),'menu file mode differs')
    else:raise AssertionError(case)
print('mode JSON',case,'verified')
