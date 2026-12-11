#![cfg_attr(not(test), no_std)]
#![forbid(unsafe_code)]

pub const MAGIC: [u8; 2] = [0x56, 0x42]; // "VB"
pub const VERSION: u8 = 2;
pub const OP_STATUS: u8 = 1;
pub const OP_PING: u8 = 2;
pub const FRAME_SIZE: usize = 8;

#[repr(u8)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum StatusReply {
    Ready = 0,
    Malformed = 1,
    UnsupportedVersion = 2,
    UnsupportedOperation = 3,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct BridgeFrame {
    pub version: u8,
    pub code: u8,
    pub seq: u32,
}

impl BridgeFrame {
    // ====== encode ======

    pub const fn encode(self) -> [u8; FRAME_SIZE] {
        let s = self.seq.to_le_bytes();
        [MAGIC[0], MAGIC[1], self.version, self.code, s[0], s[1], s[2], s[3]]
    }

    // ====== decode ======

    pub const fn decode(raw: &[u8]) -> Option<Self> {
        if raw.len() != FRAME_SIZE {
            return None;
        }
        if raw[0] != MAGIC[0] || raw[1] != MAGIC[1] {
            return None;
        }
        let seq = u32::from_le_bytes([raw[4], raw[5], raw[6], raw[7]]);
        Some(Self {
            version: raw[2],
            code: raw[3],
            seq,
        })
    }
}

// ====== dispatch ======

pub const fn dispatch(request: &[u8]) -> [u8; FRAME_SIZE] {
    let Some(frame) = BridgeFrame::decode(request) else {
        return BridgeFrame {
            version: VERSION,
            code: StatusReply::Malformed as u8,
            seq: 0,
        }
        .encode();
    };
    if frame.version != VERSION {
        return BridgeFrame {
            version: VERSION,
            code: StatusReply::UnsupportedVersion as u8,
            seq: frame.seq,
        }
        .encode();
    }
    let reply = match frame.code {
        OP_STATUS | OP_PING => StatusReply::Ready,
        _ => StatusReply::UnsupportedOperation,
    };
    BridgeFrame {
        version: VERSION,
        code: reply as u8,
        seq: frame.seq,
    }
    .encode()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn valid_status_and_ping_echo_seq() {
        let req = BridgeFrame { version: VERSION, code: OP_STATUS, seq: 0x1234_5678 }.encode();
        let rep = BridgeFrame::decode(&dispatch(&req)).expect("valid frame");
        assert_eq!(rep.version, VERSION);
        assert_eq!(rep.code, StatusReply::Ready as u8);
        assert_eq!(rep.seq, 0x1234_5678);

        let ping = BridgeFrame { version: VERSION, code: OP_PING, seq: 42 }.encode();
        let ping_rep = BridgeFrame::decode(&dispatch(&ping)).expect("valid ping");
        assert_eq!(ping_rep.code, StatusReply::Ready as u8);
        assert_eq!(ping_rep.seq, 42);
    }

    #[test]
    fn rejects_bad_magic_length_version_and_op() {
        let short = [MAGIC[0], MAGIC[1], VERSION, OP_STATUS];
        let rep_short = BridgeFrame::decode(&dispatch(&short)).expect("malformed reply");
        assert_eq!(rep_short.code, StatusReply::Malformed as u8);
        assert_eq!(rep_short.seq, 0);

        let mut bad_magic = BridgeFrame { version: VERSION, code: OP_STATUS, seq: 9 }.encode();
        bad_magic[0] = 0x00;
        let rep_magic = BridgeFrame::decode(&dispatch(&bad_magic)).expect("bad magic reply");
        assert_eq!(rep_magic.code, StatusReply::Malformed as u8);

        let bad_ver = BridgeFrame { version: 1, code: OP_STATUS, seq: 77 }.encode();
        let rep_ver = BridgeFrame::decode(&dispatch(&bad_ver)).expect("bad version reply");
        assert_eq!(rep_ver.code, StatusReply::UnsupportedVersion as u8);
        assert_eq!(rep_ver.seq, 77);

        let bad_op = BridgeFrame { version: VERSION, code: 99, seq: 88 }.encode();
        let rep_op = BridgeFrame::decode(&dispatch(&bad_op)).expect("bad op reply");
        assert_eq!(rep_op.code, StatusReply::UnsupportedOperation as u8);
        assert_eq!(rep_op.seq, 88);
    }
}
