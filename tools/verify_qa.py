"""Fail closed on mismatched/incomplete pinned 125A Tester evidence."""
import json,re,sys
from pathlib import Path
EXPECTED={"pass":46,"warning":0,"fail":0}
def check(qa,validator,txt,bundle):
    if qa.get("testerVersion")!="0.2.10" or qa.get("status")!="PASS" or qa.get("exitCode")!=0 or qa.get("counts")!=EXPECTED:
        raise ValueError("unexpected QA status/counts")
    if Path(qa["pluginPath"]).resolve()!=Path(bundle).resolve():
        raise ValueError("wrong plugin path")
    if re.findall(r"^Result: (\d+) tests passed, (\d+) tests failed\s*$",validator,re.M)!=[("47","0")] or re.search(r"^\[Failed\]",validator,re.M|re.I):
        raise ValueError("validator result is not exactly 47/0")
    if re.findall(r"^RESULT: (\d+) PASS / (\d+) WARNING / (\d+) FAIL\s*$",txt,re.M)!=[("46","0","0")]:
        raise ValueError("QA text status/counts")
    findings=qa.get("findings",[])
    for key,prefix in (("pass","PASS"),("warning","WARN"),("fail","FAIL")):
        if sum(x.startswith("["+prefix+"]") for x in findings)!=EXPECTED[key]:
            raise ValueError("QA finding count mismatch")
    if not any(x.startswith("[PASS] Steinberg VST3 validator") for x in findings):
        raise ValueError("validator finding absent")
def selftest():
    b=Path("test.vst3").resolve()
    good={"testerVersion":"0.2.10","status":"PASS","exitCode":0,"counts":EXPECTED,"pluginPath":str(b),"findings":["[PASS] Steinberg VST3 validator"]+["[PASS] fixture"]*45}
    v="Result: 47 tests passed, 0 tests failed"
    t="RESULT: 46 PASS / 0 WARNING / 0 FAIL"
    check(good,v,t,b)
    bad=[(good,"Result: 46 tests passed, 1 tests failed",t,b),(good,"",t,b),(good,v+"\n[Failed]",t,b),(good,v,t.replace("46","1"),b),({**good,"pluginPath":"other.vst3"},v,t,b),({**good,"counts":{"pass":46,"warning":1,"fail":0}},v,t,b)]
    for args in bad:
        try:check(*args)
        except ValueError:continue
        raise AssertionError("incorrect report accepted")
    print("PASS strict report gate and six detecting negatives")
if __name__=="__main__":
    selftest()
    if len(sys.argv)==3:
        root,bundle=Path(sys.argv[1]),Path(sys.argv[2])
        def one(pattern):
            matches=list(root.rglob(pattern))
            if len(matches)!=1:raise ValueError("ambiguous/missing report "+pattern)
            return matches[0]
        q=one("*_125A_QA_Report.json");v=one("*_125A_Steinberg_Validator.txt");t=one("*_125A_QA_Report.txt")
        if not(q.name.removesuffix("_125A_QA_Report.json")==v.name.removesuffix("_125A_Steinberg_Validator.txt")==t.name.removesuffix("_125A_QA_Report.txt")):
            raise ValueError("different report identities")
        check(json.loads(q.read_text(encoding="utf-8-sig")),v.read_text(encoding="utf-8-sig",errors="replace"),t.read_text(encoding="utf-8-sig",errors="replace"),bundle)
        print("PASS matched QA 46/0/0 and validator 47/0")
    elif len(sys.argv)!=1:raise SystemExit("usage: verify_qa.py reports bundle")
