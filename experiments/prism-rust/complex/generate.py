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
subprocess.run([sys.argv[1], "-i", str(out / "lowered.prism"), "-g", "cpp", "--bindings", str(next(p for p in here.parents if (p / "src/comet/prism/cpp.bindings").is_file()) / "src/comet/prism/cpp.bindings"), "-o", str(header)], check=True)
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
    if typ == "FloatArray":
        rs += [f'pub fn at_{name}(p: *mut c_void, i: usize, dst: *mut f32) -> i32;',
               f'pub fn put_{name}(p: *mut c_void, i: usize, v: f32) -> i32;',
               f'pub fn push_{name}(p: *mut c_void, v: f32) -> i32;',
               f'pub fn pop_{name}(p: *mut c_void, dst: *mut f32) -> i32;']
rs += ['}']
# Keep the raw FFI private and generate the owning safe facade.
rs = ['mod ffi {', *rs, '}',
      'use std::{ffi::c_void, ptr::NonNull};',
      '#[derive(Debug, Clone, Copy, PartialEq, Eq)]',
      'pub struct EntityId(u64);',
      'impl EntityId {',
      '    pub const INVALID: Self = Self(u64::MAX);',
      '    pub const fn new(value: u64) -> Self { Self(value) }',
      '}',
      'pub struct Data(NonNull<c_void>);',
      'impl Drop for Data {',
      '    fn drop(&mut self) { unsafe { ffi::complex_drop(self.0.as_ptr()) } }',
      '}',
      'impl Data {',
      '    pub fn new() -> Self { Self(NonNull::new(unsafe { ffi::complex_new() }).expect("allocation failed")) }',
      '    pub fn verify(&self) -> bool { unsafe { ffi::complex_verify(self.0.as_ptr()) != 0 } }']
for typ, name in re.findall(r"property (\w+) (\w+);", source):
    if typ == "EntityId":
        rs += [
            f'    pub fn {name}(&self) -> EntityId {{ EntityId(unsafe {{ ffi::get_{name}(self.0.as_ptr()) }}) }}',
            f'    pub fn set_{name}(&mut self, value: EntityId) {{ unsafe {{ ffi::set_{name}(self.0.as_ptr(), value.0) }} }}']
    else:
        result, arg, zero, convert, src = {
            "TString": ("String", "&str", "0u8", "String::from_utf8(v).expect(\"invalid UTF-8\")", "value.as_bytes()"),
            "FloatArray": ("Vec<f32>", "&[f32]", "0.0f32", "v", "value"),
        }[typ]
        rs += [
            f'    pub fn {name}(&self) -> {result} {{',
            '        let p = self.0.as_ptr();',
            f'        let mut v = vec![{zero}; unsafe {{ ffi::len_{name}(p) }}];',
            f'        assert_eq!(unsafe {{ ffi::get_{name}(p, v.as_mut_ptr(), v.len()) }}, 1);',
            f'        {convert}',
            '    }',
            f'    pub fn set_{name}(&mut self, value: {arg}) {{',
            f'        let src = {src};',
            f'        assert_eq!(unsafe {{ ffi::set_{name}(self.0.as_ptr(), src.as_ptr(), src.len()) }}, 1);',
            '    }']
    if typ == "FloatArray":
        rs += [f'    pub fn {name}_mut(&mut self) -> Array<\'_, f32> {{',
               f'        Array {{ owner: self, len: ffi::len_{name}, get: ffi::at_{name}, set: ffi::put_{name}, push: ffi::push_{name}, pop: ffi::pop_{name} }}',
               '    }']
rs += ['}']
rs += ["""
// Borrow the owner, never the native element storage.
pub struct Array<'a, T> {
    owner: &'a mut Data,
    len: unsafe extern "C" fn(*mut c_void) -> usize,
    get: unsafe extern "C" fn(*mut c_void, usize, *mut T) -> i32,
    set: unsafe extern "C" fn(*mut c_void, usize, T) -> i32,
    push: unsafe extern "C" fn(*mut c_void, T) -> i32,
    pop: unsafe extern "C" fn(*mut c_void, *mut T) -> i32,
}
impl<T: Copy + Default> Array<'_, T> {
    pub fn len(&self) -> usize {
        unsafe { (self.len)(self.owner.0.as_ptr()) }
    }
    pub fn is_empty(&self) -> bool { self.len() == 0 }
    pub fn get(&self, index: usize) -> Option<T> {
        let mut value = T::default();
        (unsafe { (self.get)(self.owner.0.as_ptr(), index, &mut value) } == 1).then_some(value)
    }
    pub fn set(&mut self, index: usize, value: T) -> bool {
        unsafe { (self.set)(self.owner.0.as_ptr(), index, value) == 1 }
    }
    pub fn push(&mut self, value: T) {
        assert_eq!(unsafe { (self.push)(self.owner.0.as_ptr(), value) }, 1);
    }
    pub fn pop(&mut self) -> Option<T> {
        let mut value = T::default();
        (unsafe { (self.pop)(self.owner.0.as_ptr(), &mut value) } == 1).then_some(value)
    }
    pub fn clear(&mut self) {
        while self.pop().is_some() {}
    }
}
"""]
(out / "bindings.rs").write_text("\n".join(rs)+"\n")
