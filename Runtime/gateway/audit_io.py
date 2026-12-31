"""Optional diagnostic read fence; never needed to obtain public facts."""
from pathlib import Path
import sys,os,json
ART={'.png','.jpg','.jpeg','.dds','.tga','.bmp','.gif','.webp','.svg','.uasset','.umap','.skel','.atlas','.wav','.ogg','.mp3','.flac','.ttf','.otf'}
def install(root,state):
 target=os.environ.get('DD1_INTERFACE89_AUDIT')
 if not target:return
 path=Path(target);path.parent.mkdir(parents=True,exist_ok=True)
 fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_APPEND)
 roots=[Path(v).resolve()for v in os.environ.get('DD1_INTERFACE89_DENY','').split(os.pathsep)if v]
 allowed=[root.resolve(),state.resolve(),Path(sys.base_prefix).resolve()]
 if os.environ.get('DD1_INTERFACE89_TEST_STATE'):allowed.append(Path(os.environ['DD1_INTERFACE89_TEST_STATE']).resolve())
 def record(row):os.write(fd,(json.dumps(dict(pid=os.getpid(),**row),ensure_ascii=False)+'\n').encode('utf8'))
 record(dict(event='start',cwd=os.getcwd(),search=list(sys.path),root=str(root),state=str(state)))
 def hook(event,args):
  if event=='open'and isinstance(args[0],(str,bytes,os.PathLike)):
   q=Path(os.fsdecode(args[0])).resolve()
   denied=q.suffix.lower()in ART or any(q.is_relative_to(r)for r in roots)or not any(q.is_relative_to(r)for r in allowed)
   record(dict(event='open',path=str(q),denied=denied))
   if denied:raise PermissionError('independence fence rejected '+str(q))
  elif event=='subprocess.Popen':
   record(dict(event=event,executable=str(args[0]),argv=list(args[1])if isinstance(args[1],(tuple,list))else str(args[1])))
 sys.addaudithook(hook)

