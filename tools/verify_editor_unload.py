"""Supervise real child exit; a success marker alone never qualifies."""
import pathlib, subprocess, sys
def run(exe,bundle,mode,name):
    out=pathlib.Path(name+".txt")
    try:
        p=subprocess.run([exe,bundle,mode],capture_output=True,timeout=45)
    except subprocess.TimeoutExpired as e:
        out.write_bytes((e.stdout or b"")+(e.stderr or b"")+b"\nFAIL process timeout\n")
        return False
    data=p.stdout+p.stderr
    out.write_bytes(data)
    lines=data.decode("utf-8",errors="replace").splitlines()
    if mode=="retain-engine":
        return p.returncode==1 and lines.count("UNLOAD round=0 vst=0 engine=1")==1 and lines.count("FAIL module remains loaded")==1
    expect=[f"VIEW round={i} cycle={j} removed" for i in range(3) for j in range(3)]+[f"UNLOAD round={i} vst=0 engine=0" for i in range(3)]+["PASS 3 module unloads, 9 attached editor lifecycles"]
    return p.returncode==0 and all(lines.count(x)==1 for x in expect) and not any(x.startswith("FAIL") for x in lines)
if __name__=="__main__":
    exe,baseline,candidate=sys.argv[1:]
    old=run(exe,baseline,"normal","unload-baseline")
    good=run(exe,candidate,"normal","unload-candidate")
    neg=run(exe,candidate,"retain-engine","unload-negative")
    print(f"baseline={old} candidate={good} retained-engine-negative={neg}",flush=True)
    sys.exit(0 if good and neg else 1)
