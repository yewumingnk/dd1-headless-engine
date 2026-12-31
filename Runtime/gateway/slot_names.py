"""Filesystem-safe estate names. Unicode and spaces are preserved, never truncated."""
from pathlib import Path
import re,hashlib
def engine_id(name):
 # Human filenames are separate from the original engine's stable logical-ID alphabet.
 # Existing ASCII estates keep their exact IDs and old saves remain valid.
 validate(name)
 return name if re.fullmatch(r'[a-zA-Z0-9_.:-]+',name)else 'estate-'+hashlib.sha256(name.encode('utf8')).hexdigest()
def validate(name):
 if not isinstance(name,str)or not name:raise ValueError('请填写庄园档名')
 if name in ('.','..')or name.endswith((' ','.'))or any(ord(c)<32 or c in '<>:"/\\|?*'for c in name):raise ValueError('档名不能含路径符号或 Windows 非法字符，也不能以空格或句点结尾')
 if re.fullmatch(r'CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9]',name.split('.')[0],re.I):raise ValueError('该档名是 Windows 保留名称，请换一个名称')
 try:units=len(name.encode('utf-16-le'))//2
 except UnicodeError:raise ValueError('档名含无效字符')
 if units+len('.json')>255:raise ValueError('档名超过当前文件系统的单文件名长度，请缩短后重试')
 return name
def path_for(state,name,suffix='.json'):
 validate(name);folder=Path(state)/'normal_slots'
 if folder.resolve()!=folder:raise ValueError('档案目录不能重定向到其他位置')
 p=folder/(name+suffix)
 if p.is_symlink()or p.is_junction()or p.resolve().parent!=folder.resolve():raise ValueError('档案路径越界或被重定向')
 return p
def listing(state):
 result=[];unavailable=[]
 for p in (Path(state)/'normal_slots').glob('*.json'):
  try:validate(p.stem);path_for(state,p.stem)
  except ValueError as e:unavailable.append(dict(name=p.stem,reason=str(e)));continue
  if p.is_file():result.append(p.stem)
 return sorted(result),unavailable
def canonical(state,name):
 validate(name)
 return next((n for n in listing(state)[0]if n.casefold()==name.casefold()),name)
