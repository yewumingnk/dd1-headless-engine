from pathlib import Path

import sys

sys.path.insert(0,str(Path(__file__).resolve().parent.parent))

from wire import STATE,ROOT
import slot_names

from runtime import *

from projection import Campaign

from wire import serve

def main(op,name,mode=None,*modules):

 reg.check(op in ['new','resume','enable'],'invalid operation')
 name=slot_names.canonical(STATE,name)
 identity=slot_names.engine_id(name)

 folder=STATE/'normal_slots';folder.mkdir(exist_ok=True)

 path=slot_names.path_for(STATE,name)

 with slot_names.path_for(STATE,name,'.lock').open('a+b')as f:

  f.seek(0);msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)

  if op=='new':

   reg.check(not path.exists(),'occupied')

   config=reg.resolve(mode or 'base',list(modules))

  else:

   reg.check(path.is_file() and (op=='enable' or mode is None and not modules),'resume requires existing slot and no overrides')

   doc=reg.load(path);saved=doc['body']['configuration'];config=reg.resolve(saved['mode'],saved['modules'])

   reg.check(config.get('local')==saved.get('local'),'local rules missing or changed: '+str([m['id']for m in saved.get('local',{}).get('packages',[])]))

   # Campaign.resume validates the rule configuration and journal at the owning layer.

  if op=='enable':

   reg.check(modules and modules[0]==reg.sha(path) and mode==str(len(doc['body']['tape'])),'stale slot')

   config=reg.extend(saved,list(modules[1:]))

   origin=activation.migrate(doc,list(modules[1:]))

  with profile(config) as c:

   if op=='enable':

    c.origin=origin

    g=Campaign(c,doc['body']['seed'],identity,config['mode']);g.observe();g.persist(path)

    return serve(g,path)

   if op=='new':

    g=Campaign(c,int.from_bytes(os.urandom(4),'little')>>1,identity,config['mode']);g.persist(path)

   else:g=Campaign.resume(c,doc,identity)

   serve(g,path)

if __name__=='__main__':

 try:

  if sys.argv[1]=='--managed':

   reg.LOCAL=json.loads(sys.stdin.readline())

   main(*sys.argv[2:])

  elif sys.argv[1:]==['--export']:

   reg.LOCAL,doc=json.load(sys.stdin);x=doc['body'];cfg=reg.resolve(x['mode'],x['configuration']['modules'])

   with profile(cfg) as c:print(encode(activation.export(Campaign.resume(c,doc,x['session']),cfg,doc)))

  else:main(*sys.argv[1:])

 except mod81.Problem as e:print(encode(dict(error=e.detail)),flush=True);sys.exit(2)

 except (ValueError,KeyError,TypeError,OSError)as e:print(encode(dict(error=str(e))),flush=True);sys.exit(2)

