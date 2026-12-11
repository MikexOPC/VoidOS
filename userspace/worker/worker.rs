#![no_std]
#![no_main]

use core::arch::{asm, global_asm};
use core::panic::PanicInfo;

global_asm!(
    ".section .text._start",
    ".global _start",
    "_start:",
    "call worker_main",
    "ud2",
);

#[unsafe(no_mangle)]
static MESSAGE: [u8; 21] = *b"VoidOS ipc client ok\n";

// ====== worker_main ======

#[unsafe(no_mangle)]
extern "C" fn worker_main(handle: u64) -> ! {
    if handle == 0 {
        // Intel SDM Vol. 2B, UD2 (0F 0B): intentional #UD at CPL3 to prove fault isolation.
        unsafe { asm!("ud2", options(nostack)); }
    }
    let request: [u8; 8] = [0x56, 0x42, 2, 1, 7, 0, 0, 0];
    let mut response: [u8; 16] = [0; 16];
    if libvoid::ipc_send(handle, &request) != 8 {
        libvoid::exit(10);
    }
    if libvoid::ipc_wait_readable(handle) != 0 {
        libvoid::exit(11);
    }
    if libvoid::ipc_recv(handle, &mut response) != 8 {
        libvoid::exit(12);
    }
    if response[0] != 0x56
        || response[1] != 0x42
        || response[2] != 2
        || response[3] != 0
        || response[4] != 7
        || response[5] != 0
        || response[6] != 0
        || response[7] != 0
    {
        libvoid::exit(13);
    }
    let fd = libvoid::open(b"/HELLO.TXT", libvoid::O_RDONLY);
    if fd > 0 {
        let mut file_buf: [u8; 32] = [0; 32];
        let read_len = libvoid::read(fd as u64, &mut file_buf[..21]);
        if read_len != 21 || file_buf[0] != b'V' || file_buf[7] != b'F' {
            libvoid::exit(21);
        }
        if libvoid::close(fd as u64) != 0 {
            libvoid::exit(22);
        }
        let mut dir_buf: [u8; 64] = [0; 64];
        if libvoid::list_dir(b"/", &mut dir_buf) <= 0 {
            libvoid::exit(23);
        }
        if libvoid::sync_fs() != 0 {
            libvoid::exit(24);
        }
        let mut key_buf: [u8; 8] = [0; 8];
        if libvoid::console_read(&mut key_buf) != libvoid::ERR_WOULD_BLOCK {
            libvoid::exit(25);
        }
        if libvoid::spawn(b"/MISSING.ELF", None) >= 0 {
            libvoid::exit(26);
        }
        if libvoid::try_wait_pid(9999, None) >= 0 {
            libvoid::exit(27);
        }
    }
    let written = libvoid::write_console(&MESSAGE);
    libvoid::exit(if written == MESSAGE.len() as i64 { 0 } else { 14 });
}

// ====== panic ======

#[panic_handler]
fn panic(_info: &PanicInfo) -> ! {
    libvoid::exit(99);
}
