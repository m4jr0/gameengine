import json
import re
import subprocess
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
source = (here / "complex.prism").read_text()
bindings = json.loads((here / "bindings.json").read_text())
native = {n.split(".")[-1]: bindings[n] for n in re.findall(r"^import ([\w.]+);$", source, re.M)}
lowered = re.sub(r"^import [\w.]+;$", "", source, flags=re.M)
lowered += "\n" + "\n".join("struct " + n + " {}" for n in native)
(out / "lowered.prism").write_text(lowered)
header = out / "complex.generated.h"
subprocess.run([sys.argv[1], "-i", str(out / "lowered.prism"), "-g", "cpp", "-o", str(header)], check=True)
text = header.read_text()
for name, binding in native.items():
    text = re.sub(r"struct " + name + r" \{\s*\};\n", "", text)
    text = text.replace("::probe::" + name, binding["cpp"])
    text = '#include "' + binding["header"] + '"\n' + text
header.write_text(text)
# Explicit per-type transfer contracts, not native layout bindings.
rs = ['use std::ffi::c_void;', 'unsafe extern "C" {',
      'pub fn complex_new() -> *mut c_void;', 'pub fn complex_drop(p: *mut c_void);',
      'pub fn complex_verify(p: *mut c_void) -> i32;']
for typ, name in re.findall(r"property (\w+) (\w+);", source):
    if typ == "EntityId":
        rs += [f'pub fn get_{name}(p: *mut c_void) -> u64;',
               f'pub fn set_{name}(p: *mut c_void, v: u64);']
    else:
        scalar = {"TString": "u8", "FloatArray": "f32"}[typ]
        rs += [f'pub fn len_{name}(p: *mut c_void) -> usize;',
               f'pub fn get_{name}(p: *mut c_void, dst: *mut {scalar}, n: usize) -> i32;',
               f'pub fn set_{name}(p: *mut c_void, src: *const {scalar}, n: usize) -> i32;']
rs += ['}']
(out / "bindings.rs").write_text("\n".join(rs)+"\n")
