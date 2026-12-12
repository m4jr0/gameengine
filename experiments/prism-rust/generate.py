# Disposable prototype: lower imports to placeholder Prism declarations,
# validate with real prismc, then emit native declarations and FFI accessors.
import json
import re
import subprocess
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
prismc, out = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)
source = (here / "probe.prism").read_text()
bindings = json.loads((here / "bindings.json").read_text())
imports = re.findall(r"^import ([\w.]+);$", source, re.M)
native = {name.split(".")[-1]: bindings[name] for name in imports}
lowered = re.sub(r"^import [\w.]+;$", "", source, flags=re.M)
lowered += "\n" + "\n".join("struct " + name + " {}" for name in native)
(out / "lowered.prism").write_text(lowered)
subprocess.run([str(prismc), "-i", str(out / "lowered.prism"), "-g", "cpp", "--bindings", str(next(p for p in here.parents if (p / "src/comet/prism/cpp.bindings").is_file()) / "src/comet/prism/cpp.bindings"),
                "-o", str(out / "probe.generated.h")], check=True)
header = (out / "probe.generated.h").read_text()
for name, binding in native.items():
    header = re.sub(r"struct " + name + r" \{\s*\};\n", "", header)
    header = header.replace("::probe::" + name, binding["cpp"])
    header = '#include "' + binding["header"] + '"\n' + header
(out / "probe.generated.h").write_text(header)

# Flatten the small schema into leaf accessors. No native layouts cross FFI.
records = {}
for name, body in re.findall(r"struct (\w+)\s*\{([^}]*)\}", source):
    records[name] = re.findall(r"property (\w+) (\w+)(?:\s*=\s*[^;]+)?;", body)
cpp = ['#include "probe.generated.h"', '#include <new>', 'extern "C" {',
       'void* probe_new() { auto* p = new (std::nothrow) probe::Transform{};'
       ' if (p) { p->position = comet::math::Vec3(0.0f);'
       ' p->local = comet::math::Mat4(1.0f); } return p; }',
       'void probe_drop(void* p) { delete static_cast<probe::Transform*>(p); }']
rust = ['use std::ffi::c_void;', 'unsafe extern "C" {',
        '    fn probe_new() -> *mut c_void;', '    fn probe_drop(p: *mut c_void);']
methods = []
def leaf(path, typ):
    name = path.replace(".", "_")
    expr = "static_cast<probe::Transform*>(p)->" + path
    if typ in native:
        n = native[typ]["size"]
        access = "[i]" if n == 3 else "[i / 4][i % 4]"
        cpp.extend([
            f'void probe_get_{name}(void* p, float* v) {{ for (int i=0;i<{n};++i) v[i]={expr}{access}; }}',
            f'void probe_set_{name}(void* p, const float* v) {{ for (int i=0;i<{n};++i) {expr}{access}=v[i]; }}'])
        rust.extend([f'    fn probe_get_{name}(p: *mut c_void, v: *mut f32);',
                     f'    fn probe_set_{name}(p: *mut c_void, v: *const f32);'])
        methods.extend([f'    pub fn {name}(&self) -> [f32; {n}] {{ let mut v=[0.0; {n}]; unsafe {{ probe_get_{name}(self.0.as_ptr(), v.as_mut_ptr()) }}; v }}',
                        f'    pub fn set_{name}(&mut self, v: [f32; {n}]) {{ unsafe {{ probe_set_{name}(self.0.as_ptr(), v.as_ptr()) }} }}'])
    elif typ in records:
        for t, field in records[typ]:
            leaf(path + "." + field, t)
    else:
        ct, rt = {"f32": ("float", "f32"), "u32": ("comet::u32", "u32")}[typ]
        cpp.extend([f'{ct} probe_get_{name}(void* p) {{ return {expr}; }}',
                    f'void probe_set_{name}(void* p, {ct} v) {{ {expr}=v; }}'])
        rust.extend([f'    fn probe_get_{name}(p: *mut c_void) -> {rt};',
                     f'    fn probe_set_{name}(p: *mut c_void, v: {rt});'])
        methods.extend([f'    pub fn {name}(&self) -> {rt} {{ unsafe {{ probe_get_{name}(self.0.as_ptr()) }} }}',
                        f'    pub fn set_{name}(&mut self, v: {rt}) {{ unsafe {{ probe_set_{name}(self.0.as_ptr(), v) }} }}'])
for typ, field in records["Transform"]:
    leaf(field, typ)
cpp += ['int probe_verify(void* p) { auto& t=*static_cast<probe::Transform*>(p);'
        ' return t.settings.speed==42.0f && t.settings.count==9 &&'
        ' t.position.x==1 && t.position.y==2 && t.position.z==3 &&'
        ' t.local[2][1]==17.0f && t.local[0][0]==1.0f; }', '}']
rust += ['    fn probe_verify(p: *mut c_void) -> i32;', '}',
         'pub struct Transform(std::ptr::NonNull<c_void>);',
         'impl Transform {',
         '    pub fn new() -> Self { Self(std::ptr::NonNull::new(unsafe { probe_new() }).expect("allocation failed")) }',
         *methods,
         '    pub fn verify(&self) -> bool { unsafe { probe_verify(self.0.as_ptr()) != 0 } }',
         '}', 'impl Drop for Transform { fn drop(&mut self) { unsafe { probe_drop(self.0.as_ptr()) } } }']
(out / "bridge.cc").write_text("\n".join(cpp)+"\n")
(out / "bindings.rs").write_text("\n".join(rust)+"\n")
