"""Close only an idle VCTIP child of this just-finished cl.exe in the same managed Job."""
from pathlib import Path
import ctypes as c
from ctypes import wintypes as w
import subprocess

def release_own_helper(compiler: Path, parent: int):
    kernel=c.WinDLL("kernel32",use_last_error=True)
    kernel.OpenProcess.restype=w.HANDLE
    class Members(c.Structure):
        _fields_=[("assigned",w.DWORD),("count",w.DWORD),("pids",c.c_size_t*48)]
    ids=Members()
    # NULL queries only the job of this process. Skip when the inventory is unavailable.
    if not kernel.QueryInformationJobObject(None,3,c.byref(ids),c.sizeof(ids),None):
        return
    for pid in ids.pids[:ids.count]:
        handle=kernel.OpenProcess(0x1001,False,pid)
        if not handle: continue
        try:
            h=w.HANDLE(handle)
            name=c.create_unicode_buffer(2048)
            length=w.DWORD(len(name))
            if not kernel.QueryFullProcessImageNameW(h,0,name,c.byref(length)): continue
            if Path(name.value)!=compiler.with_name("vctip.exe"): continue
            query=f'(Get-CimInstance Win32_Process -Filter "ProcessId={int(pid)}").ParentProcessId'
            p=subprocess.run(["powershell.exe","-NoProfile","-NonInteractive","-Command",query],capture_output=True,timeout=12)
            if p.returncode==0 and p.stdout.strip()==str(parent).encode() and kernel.TerminateProcess(h,0):
                print("Released the managed compiler's own idle helper",pid)
        finally:
            kernel.CloseHandle(w.HANDLE(handle))

