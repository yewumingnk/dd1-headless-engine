import ast,sys,os,re,json,hashlib,collections
from pathlib import Path
from copy import deepcopy
D=Path(__file__).resolve().parent
R=D.parent;H=R/'native';C=R/'catalog';P=D/'proof'
sys.path[:0]=[str(C),str(H)]
from catalog import Catalog,read,sha,need,ident
from registry import register,hashof
from native import Native,start,ticket,values
def save(p,x):
 p.write_text(json.dumps(x,ensure_ascii=False,separators=(',',':'),allow_nan=False),'utf8')
def write(p,x):
 p.write_text(json.dumps(x,ensure_ascii=False,indent=1,allow_nan=False),'utf8')
