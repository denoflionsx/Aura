//! Gap 7: the scripts' NPC looks, offered and served as the engine server's (port/net/looks.cpp):
//! the server is a shared-looks peer that offers its NPC looks (kind 4, by number) and sends their
//! bytes when a player's game asks. Players' own looks go between their games (relayed).

/// The shared looks' channel and messages (net/looks.h kChannel; looks.cpp kOffer, kRequest, kData).
pub const CHANNEL: u8 = 2;
const OFFER: u8 = 1;
const REQUEST: u8 = 2;
const DATA: u8 = 3;
const NPC_LOOK: u8 = 4;
/// A DATA message's bytes; chunks asked for at once, at most (kChunk, kWindow).
pub const CHUNK: usize = 1000;
const WINDOW: u32 = 32;

/// Whether a message is a game's whole offer (kOffer: at most kMaxItems, 27).
pub fn is_offer(d: &[u8]) -> bool {
    d.len() >= 2 && d[0] == OFFER && d[1] <= 27 && d.len() == 2 + d[1] as usize * 26
}

pub struct Look {
    key: u8,
    blob: Vec<u8>,
    sha: [u8; 20],
}

#[derive(Default)]
pub struct Looks {
    items: Vec<Look>,
}

impl Looks {
    /// The scripts' looks now (number, blob: the body, then the recipe).
    pub fn set(&mut self, looks: Vec<(u8, Vec<u8>)>) {
        self.items = looks.into_iter().map(|(key, blob)| Look { key, sha: imoq_net::sha1(&blob), blob }).collect();
    }

    pub fn is_empty(&self) -> bool {
        self.items.is_empty()
    }

    /// kOffer: `[1, n, (kind, key, size u32, sha1) x n]`.
    pub fn offer(&self) -> Vec<u8> {
        let mut m = vec![OFFER, self.items.len() as u8];
        for k in &self.items {
            m.extend_from_slice(&[NPC_LOOK, k.key]);
            m.extend_from_slice(&(k.blob.len() as u32).to_le_bytes());
            m.extend_from_slice(&k.sha);
        }
        m
    }

    /// A player's kRequest `[2, sha1, first u32, count u16]`: the kData messages that answer it,
    /// `[3, sha1's first 8, index u32, bytes]` (none for a look not offered or chunks out of it).
    pub fn answer(&self, d: &[u8]) -> Vec<Vec<u8>> {
        if d.len() != 1 + 20 + 4 + 2 || d[0] != REQUEST {
            return Vec::new();
        }
        let Some(k) = self.items.iter().find(|k| k.sha[..] == d[1..21]) else { return Vec::new() };
        let first = u32::from_le_bytes([d[21], d[22], d[23], d[24]]);
        let count = u16::from_le_bytes([d[25], d[26]]) as u32;
        let chunks = k.blob.len().div_ceil(CHUNK) as u32;
        if count == 0 || count > WINDOW || first >= chunks || count > chunks - first {
            return Vec::new();
        }
        (first..first + count)
            .map(|i| {
                let from = i as usize * CHUNK;
                let mut m = vec![DATA];
                m.extend_from_slice(&k.sha[..8]);
                m.extend_from_slice(&i.to_le_bytes());
                m.extend_from_slice(&k.blob[from..(from + CHUNK).min(k.blob.len())]);
                m
            })
            .collect()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn looks_are_offered_and_sent_as_the_engines() {
        let mut l = Looks::default();
        let blob: Vec<u8> = (0..2500u32).map(|i| (i % 251) as u8).collect();
        l.set(vec![(3, blob.clone())]);
        let sha = imoq_net::sha1(&blob);
        let o = l.offer();
        assert_eq!(o.len(), 2 + 26);
        assert_eq!(&o[..4], &[OFFER, 1, NPC_LOOK, 3]);
        assert_eq!(&o[4..8], &2500u32.to_le_bytes());
        assert_eq!(&o[8..28], &sha);
        let ask = |first: u32, count: u16, sha: &[u8; 20]| [&[REQUEST][..], sha, &first.to_le_bytes(), &count.to_le_bytes()].concat();
        let got = l.answer(&ask(0, 3, &sha));
        assert_eq!(got.len(), 3);
        assert_eq!(&got[2][..13], &[&[DATA][..], &sha[..8], &2u32.to_le_bytes()].concat()[..]);
        let back: Vec<u8> = got.iter().flat_map(|m| m[13..].to_vec()).collect();
        assert_eq!(back, blob, "the chunks are the blob (the last one short)");
        assert!(l.answer(&ask(1, 3, &sha)).is_empty(), "past its chunks");
        assert!(l.answer(&ask(0, 33, &sha)).is_empty(), "more than a window");
        assert!(l.answer(&ask(0, 1, &[9; 20])).is_empty(), "a look not offered");
        l.set(vec![]);
        assert_eq!(l.offer(), vec![OFFER, 0]);
    }
}
