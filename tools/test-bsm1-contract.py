"""Compare portable C++ producer bytes with shared BSM1 fixture (offline only)."""
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CONTRACT = ROOT / "protocol/bsm1-contract.json"


def require(condition):
    if not condition:
        raise ValueError("Invalid BSM1 sample")


def unique(pairs):
    obj = {}
    for key, value in pairs:
        require(key not in obj)
        obj[key] = value
    return obj


def check(line, fixture):
    prefix = fixture["prefix"]
    require(line.isascii() and len(line.encode("ascii")) <= fixture["maxLineBytes"])
    require(line.startswith(prefix) and line.endswith("\n") and line.count("\n") == 1)
    value = json.loads(line[len(prefix):-1], object_pairs_hook=unique)
    require(isinstance(value, dict) and set(value) == {"ms","heap","heapMin","tempDeciC","batteryMv","wifi","ble","tasks","tasksComplete","reset"})
    def integer(x, minimum, maximum):
        return type(x) is int and minimum <= x <= maximum
    uint = fixture["maxUint32"]
    require(integer(value["ms"],0,fixture["maxMs"]) and integer(value["heap"],0,uint) and integer(value["heapMin"],0,value["heap"]))
    for key, bounds in (("tempDeciC",fixture["tempDeciCRange"]),("batteryMv",fixture["batteryMvRange"])):
        require(value[key] is None or integer(value[key],*bounds))
    require(value["wifi"] in fixture["radioStates"] and value["ble"] in fixture["radioStates"] and value["reset"] in fixture["resetReasons"])
    tasks = value["tasks"]
    require(isinstance(tasks,list) and len(tasks)<=fixture["maxTasks"] and type(value["tasksComplete"]) is bool and (tasks or not value["tasksComplete"]))
    ids,names=set(),set()
    for row in tasks:
        require(isinstance(row,list) and len(row)==3)
        id_,name,stack=row
        require(integer(id_,1,uint) and isinstance(name,str) and integer(stack,0,uint))
        require(name in fixture["taskNames"] or (re.fullmatch(fixture["taskNamePattern"],name) and name==f"task-{id_}"))
        require(id_ not in ids and name not in names)
        ids.add(id_); names.add(name)


def main():
    if len(sys.argv)!=2:
        return 2
    fixture=json.loads(CONTRACT.read_text(encoding="utf-8"))
    for line in fixture["validLines"]:
        check(line,fixture)
    for line in fixture["invalidLines"]:
        try: check(line,fixture)
        except (ValueError,TypeError): pass
        else: raise RuntimeError("Invalid fixture sample accepted")
    result=subprocess.run([str(Path(sys.argv[1]).resolve()),"--emit"],capture_output=True,timeout=10,check=True)
    expected="".join(fixture["validLines"]).encode("ascii")
    if result.stdout!=expected:
        raise RuntimeError("Native BSM1 bytes differ from shared fixture")
    print(f'BSM1: {len(fixture["validLines"])} native lines byte-identical; {len(fixture["invalidLines"])} invalid fixtures rejected')
    return 0


if __name__=="__main__":
    sys.exit(main())
