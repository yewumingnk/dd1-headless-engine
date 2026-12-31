"""Complete battle rebuild. No old obj, no historical include search path."""
from pathlib import Path
import sys,os,json,subprocess,hashlib
ROOT=Path(__file__).resolve().parent;sys.path.insert(0,str(ROOT/'tools'))
import compiler_env as m,compiler_exit
def main():
 assert not (ROOT/'bin/Battle.exe').exists(),'one fresh build only'
 assert not list((ROOT/'build').glob('*.obj')),'old objects forbidden'
 compiler,flags,link,env=m.compiler_options()
 flags[flags.index('/O2')]='/Od'
 deps=ROOT/'build/deps';deps.mkdir()
 env['VSLANG']='1033'
 flags+=['/sourceDependencies',str(deps)+os.sep]
 sources=sorted((ROOT/'src').glob('*.cpp'));assert sources,'no native source files'
 args=[compiler,*flags,*map(str,sources),'/Fo'+str(ROOT/'build')+os.sep,'/Fe'+str(ROOT/'bin/Battle.exe'),'/link',*link]
 with (ROOT/'build/compiler.log').open('wb')as out:
  p=subprocess.Popen(args,cwd=ROOT,env=env,stdout=out,stderr=subprocess.STDOUT);rc=p.wait();compiler_exit.release_own_helper(Path(compiler),p.pid)
 assert rc==0,'compiler failed; see build/compiler.log'
 exe=ROOT/'bin/Battle.exe'
 includes=sorted({p for f in deps.glob('*.json')for p in json.loads(f.read_text('utf-8-sig'))['Data'].get('Includes',[])})
 private=[p for p in includes if str(ROOT.parent).lower()in p.lower()]
 toolchain=[p for p in includes if p not in private]
 assert all('28_终验'not in p and '77_波次'not in p and 'UE_5.8'not in p for p in includes)
 report=dict(exe=str(exe),sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),bytes=exe.stat().st_size,compiler=compiler,flags=flags,link=link,sources=list(map(str,sources)),objects=[str(p)for p in (ROOT/'build').glob('*.obj')],projectIncludes=private,toolchainIncludes=toolchain,oldObjectsUsed=False,originalNative28HeadersUsed=False)
 (ROOT/'build/rebuild.json').write_text(json.dumps(report,ensure_ascii=False,indent=1),'utf8')
 print(json.dumps({k:v for k,v in report.items()if k not in ('toolchainIncludes','projectIncludes')},ensure_ascii=False))
if __name__=='__main__':main()

