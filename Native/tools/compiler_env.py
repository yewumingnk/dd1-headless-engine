import os,subprocess,sys,json,shutil
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
OBJ=ROOT/"build"
BIN=ROOT/"bin"
CONTROL=os.environ.get("LOCALAIHUB_CONTROL_FILE")
def checkpoint():
    if not CONTROL or json.loads(Path(CONTROL).read_text(encoding="utf-8-sig"))["action"] != "run":
        raise SystemExit(75)

def call(args,**kwargs):
    checkpoint()
    return subprocess.run(args,check=True,cwd=ROOT,**kwargs)

def compiler_options(optimized=False):
    OBJ.mkdir(exist_ok=True)
    BIN.mkdir(exist_ok=True)
    vswhere=Path(os.environ["ProgramFiles(x86)"])/"Microsoft Visual Studio/Installer/vswhere.exe"
    vs=Path(call([vswhere,"-latest","-products","*","-requires","Microsoft.VisualStudio.Component.VC.Tools.x86.x64","-property","installationPath","-utf8"],capture_output=True).stdout.decode("utf-8-sig").strip())
    settings=vs/"Common7/Tools/VsDevCmd.bat"
    env={k.upper():v for k,v in os.environ.items()}
    env["VSCMD_SKIP_SENDTELEMETRY"]="1"
    text=call(f'cmd.exe /d /u /c call "{settings}" -no_logo -arch=x64 -host_arch=x64 >nul && set',env=env,stdout=subprocess.PIPE).stdout.decode("utf-16-le")
    for line in text.splitlines():
        key,sep,value=line.partition("=")
        if key and sep: env[key.upper()]=value
    env["TEMP"]=env["TMP"]=str(OBJ)
    include=Path(os.environ.get("RAPIDJSON_INCLUDE",str(ROOT/"third_party/RapidJSON")))
    if not (include/"rapidjson/document.h").is_file():
        raise RuntimeError("Set RAPIDJSON_INCLUDE to a RapidJSON 1.1 directory")
    compiler=shutil.which("cl.exe",path=env["PATH"])
    flags=["/std:c++20","/O2","/MT","/EHsc","/utf-8","/W4","/permissive-","/DNOMINMAX","/DNDEBUG","/external:W0","/external:I"+str(include),"/Isrc"]
    link=["/INCREMENTAL:NO","/OPT:REF"]
    if optimized:
        flags.extend(["/GL","/Ob3","/Gy","/Gw"])
        link.extend(["/LTCG","/OPT:ICF"])
    return compiler,flags,link,env
