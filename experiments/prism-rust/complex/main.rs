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
        assert!(d.verify());
    }
    println!("Complex Comet interoperability passed");
}
