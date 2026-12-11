"""单一产品入口：名称、无图形环境的 CLI、菜单启动 GUI 及禁用构建诊断。"""
import os
from pathlib import Path
import subprocess
import sys

cli=Path(sys.argv[1]).resolve(); gui=sys.argv[2]=='1'
assert cli.stem=='PrnRip',cli
env={**os.environ,'QT_QPA_PLATFORM':'not-a-real-platform'}
for args,text in [(['--help'],None),([], '0\n')]:
    r=subprocess.run([str(cli),*args],input=text,capture_output=True,text=True,env=env,timeout=10)
    assert r.returncode==0,(r.stdout,r.stderr)
    assert '--gui' in r.stdout or '1. Open GUI' in r.stdout,r.stdout
if gui:
    for args,text in [(['--gui'],None),([], '1\n0\n')]:
        process=subprocess.Popen([str(cli),*args],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                                 text=True,env={**os.environ,'QT_QPA_PLATFORM':'offscreen'})
        try:
            out,err=process.communicate(text,timeout=1.5)
            raise AssertionError(('GUI exited before its window was closed',process.returncode,out,err))
        except subprocess.TimeoutExpired:
            process.terminate();out,err=process.communicate(timeout=10)
            assert 'GUI opened.' in out,(out,err)
        finally:
            if process.poll() is None:process.kill();process.wait()
else:
    r=subprocess.run([str(cli),'--gui'],capture_output=True,text=True,env=env,timeout=10)
    assert r.returncode!=0 and 'PRNRIP_BUILD_GUI' in r.stderr,r.stderr
    r=subprocess.run([str(cli)],input='1\n0\n',capture_output=True,text=True,env=env,timeout=10)
    assert r.returncode==0 and 'PRNRIP_BUILD_GUI' in r.stderr,(r.stdout,r.stderr)
print('Unified executable, headless CLI and GUI dispatch verified')
