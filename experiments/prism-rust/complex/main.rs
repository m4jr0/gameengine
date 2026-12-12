mod bindings;
use bindings::{Data, EntityId};
fn main() {
    for _ in 0..32 {
        let mut d = Data::new();
        assert_eq!(d.entity(), EntityId::INVALID);
        d.set_entity(EntityId::new(42));
        assert_eq!(d.entity(), EntityId::new(42));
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
        {
            let mut a = d.weights_mut();
            a.clear();
            assert!(a.is_empty());
            assert_eq!(a.pop(), None);
            assert_eq!(a.get(0), None);
            assert!(!a.set(0, 42.0));
            for i in 0..8192 {
                a.push(i as f32);
            }
            assert_eq!(a.len(), 8192);
            assert_eq!(a.get(8191), Some(8191.0));
            assert!(a.set(8191, 42.0));
            assert_eq!(a.pop(), Some(42.0));
            a.clear();
            for v in [1.0, 2.0, 3.0] { a.push(v); }
        }
        assert_eq!(d.weights(), vec![1.0, 2.0, 3.0]);
        assert!(d.verify());
    }
    println!("Complex Comet interoperability passed");
}
