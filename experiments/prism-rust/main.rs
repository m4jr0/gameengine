mod bindings;
use bindings::Transform;
fn main() {
    let mut t = Transform::new();
    assert_eq!(t.settings_speed(), 1.0);
    assert_eq!(t.settings_count(), 7);
    assert_eq!(t.position(), [0.0; 3]);
    let mut matrix = t.local();
    assert_eq!(matrix, [1.,0.,0.,0., 0.,1.,0.,0., 0.,0.,1.,0., 0.,0.,0.,1.]);
    t.set_settings_speed(42.0);
    t.set_settings_count(9);
    t.set_position([1.,2.,3.]);
    matrix[9] = 17.0;
    t.set_local(matrix);
    assert_eq!(t.settings_speed(), 42.0);
    assert_eq!(t.settings_count(), 9);
    assert_eq!(t.position(), [1.,2.,3.]);
    assert_eq!(t.local(), matrix);
    assert!(t.verify());
    drop(t);
    println!("Prism Rust interoperability passed");
}
