mod bindings;
use bindings::*;
use std::{ffi::c_void, ptr::NonNull};
struct Data(NonNull<c_void>);
impl Drop for Data {
    fn drop(&mut self) { unsafe { complex_drop(self.0.as_ptr()) } }
}
impl Data {
    fn new() -> Self { Self(NonNull::new(unsafe { complex_new() }).unwrap()) }
    fn name(&self) -> String {
        let p = self.0.as_ptr();
        let mut bytes = vec![0; unsafe { len_name(p) }];
        assert_eq!(unsafe { get_name(p, bytes.as_mut_ptr(), bytes.len()) }, 1);
        String::from_utf8(bytes).unwrap()
    }
    fn set_name(&mut self, s: &str) {
        assert_eq!(unsafe { set_name(self.0.as_ptr(), s.as_ptr(), s.len()) }, 1);
    }
    fn weights(&self) -> Vec<f32> {
        let p = self.0.as_ptr();
        let mut v = vec![0.; unsafe { len_weights(p) }];
        assert_eq!(unsafe { get_weights(p, v.as_mut_ptr(), v.len()) }, 1);
        v
    }
    fn set_weights(&mut self, v: &[f32]) {
        assert_eq!(unsafe { set_weights(self.0.as_ptr(), v.as_ptr(), v.len()) }, 1);
    }
}
fn main() {
    for _ in 0..32 {
        let mut d = Data::new();
        let p = d.0.as_ptr();
        assert_eq!(unsafe { get_entity(p) }, u64::MAX);
        unsafe { set_entity(p, 42) };
        assert_eq!(unsafe { get_entity(p) }, 42);
        assert!(d.name().is_empty());
        assert!(d.weights().is_empty());
        for s in ["short", "a long UTF-8 string: café 日本語", "", "final native name longer than SSO"] {
            d.set_name(s);
            assert_eq!(d.name(), s);
        }
        let large = vec![2.5; 4096];
        for v in [&[1.0][..], &large, &[], &[1.,2.,3.]] {
            d.set_weights(v);
            assert_eq!(d.weights(), v);
        }
        assert_eq!(unsafe { complex_verify(p) }, 1);
    }
    println!("Complex Comet interoperability passed");
}
