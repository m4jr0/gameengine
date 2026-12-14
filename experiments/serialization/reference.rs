// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

use std::{env, fs};

fn encode() -> Vec<u8> {
    let mut bytes = vec![1];
    bytes.extend((-42i32).to_le_bytes());
    let name = "Aéλ".as_bytes();
    bytes.extend((name.len() as u64).to_le_bytes());
    bytes.extend(name);
    bytes.extend(2u64.to_le_bytes());
    for i in 0..2 {
        for v in [i as f32, 2., -3., 0., 1., 0., 0.5] {
            bytes.extend(v.to_le_bytes());
        }
    }
    bytes.extend(2u64.to_le_bytes());
    for i in 0..2 {
        bytes.extend(3u64.to_le_bytes());
        for j in 0..3 {
            bytes.extend(((i + j) as f32).to_le_bytes());
        }
    }
    bytes.extend(17u64.to_le_bytes());
    bytes.extend(0u8..17);
    bytes
}

struct Reader<'a>(&'a [u8]);

impl<'a> Reader<'a> {
    fn take(&mut self, n: usize) -> Option<&'a [u8]> {
        if n > self.0.len() {
            return None;
        }
        let (head, tail) = self.0.split_at(n);
        self.0 = tail;
        Some(head)
    }

    fn count(&mut self) -> Option<usize> {
        usize::try_from(u64::from_le_bytes(self.take(8)?.try_into().ok()?)).ok()
    }

    fn float(&mut self) -> Option<f32> {
        Some(f32::from_le_bytes(self.take(4)?.try_into().ok()?))
    }
}

fn decode(bytes: &[u8]) -> Option<()> {
    let mut r = Reader(bytes);
    if r.take(1)? != [1] || i32::from_le_bytes(r.take(4)?.try_into().ok()?) != -42 {
        return None;
    }
    let len = r.count()?;
    if std::str::from_utf8(r.take(len)?).ok()? != "Aéλ" || r.count()? != 2 {
        return None;
    }
    for i in 0..2 {
        for v in [i as f32, 2., -3., 0., 1., 0., 0.5] {
            if r.float()?.to_bits() != v.to_bits() {
                return None;
            }
        }
    }
    if r.count()? != 2 {
        return None;
    }
    for i in 0..2 {
        if r.count()? != 3 {
            return None;
        }
        for j in 0..3 {
            if r.float()? != (i + j) as f32 {
                return None;
            }
        }
    }
    if r.count()? != 17 || r.take(17)? != (0u8..17).collect::<Vec<_>>() {
        return None;
    }
    r.0.is_empty().then_some(())
}

fn main() {
    let args: Vec<_> = env::args().collect();
    assert_eq!(args.len(), 3);
    match args[1].as_str() {
        "write" => fs::write(&args[2], encode()).unwrap(),
        "read" => {
            let bytes = fs::read(&args[2]).unwrap();
            assert!(decode(&bytes).is_some());
            assert_eq!(bytes, encode());
            for i in 0..bytes.len() {
                assert!(decode(&bytes[..i]).is_none());
            }
            println!("Rust reference checks passed");
        }
        _ => panic!("unknown mode"),
    }
}
