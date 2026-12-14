use qemu_runner_core::cli::{self, Mode};
use qemu_runner_core::evidence::results::{Value, object, render};
use qemu_runner_core::evidence::serial::{SerialLog, split_lines, strip_ansi};
use qemu_runner_core::evidence::sha256::hash_bytes;
use qemu_runner_core::evidence::trace;
use qemu_runner_core::scenario::ordinary::{dispatcher_evidence, input_prefix_valid, migration_evidence, parse_cr4, parse_memory, parse_register, preemption_evidence, writable_image_ranges};
use qemu_runner_core::scenario::smp::{BATCH_COUNT, LONG_COUNT, SmpJobKind, SmpJobPlan, SmpPlanner, pinned_cpu, validate_migration_records};
use qemu_runner_core::vm::machine::{Inject, Limits, Paths, Plan, arguments};
use std::path::{Path, PathBuf};
use std::time::Duration;

// ====== desktop_options ======

#[test]
fn desktop_options() {
    let parse = |values: &[&str]| cli::parse(values.iter().map(|value| value.to_string()));
    assert_eq!(parse(&["desktop"]), Ok(Mode::Desktop { tcg: false }));
    assert_eq!(parse(&["desktop", "--tcg"]), Ok(Mode::Desktop { tcg: true }));
    assert!(parse(&["desktop", "--unknown"]).is_err());
    assert!(parse(&["desktop", "--tcg", "--tcg"]).is_err());
}

// ====== screenshots_validate_dimensions_and_complete_pixel_payload ======

#[test]
fn screenshots_validate_dimensions_and_complete_pixel_payload() {
    use qemu_runner_core::scenario::gui::screenshot_size;
    for (width, height) in [(1024, 768), (1280, 720)] {
        let mut ppm = format!("P6\n{width} {height}\n255\n").into_bytes();
        ppm.resize(ppm.len() + width * height * 3, 10);
        assert_eq!(screenshot_size(&ppm), Some((width as i32, height as i32)));
        ppm.pop();
        assert_eq!(screenshot_size(&ppm), None);
        ppm.extend_from_slice(&[0, 0]);
        assert_eq!(screenshot_size(&ppm), None);
    }
    for invalid in [b"P6\n0 720\n255\n".as_slice(), b"P6\n-1 1\n255\n", b"P3\n1 1\n255\n000", b"P6\n1 1\n256\n000", b"P6\n1 1 1\n255\n000"] {
        assert_eq!(screenshot_size(invalid), None);
    }
}

// ====== migration_records_validate_context_handoff ======

#[test]
fn migration_records_validate_context_handoff() {
    let prefix = "[ OK ] KERNEL_AP_MIGRATION_READY\n";
    let first = "SHELL_AP_CPU: 0x0000000000000000\nSHELL_AP_COUNT: 0x0000000000000064\nSHELL_AP_CHECKSUM: 0x0000000000000063\nSHELL_AP_CPUS: 0x0000000000000001\nSHELL_AP_MIGRATIONS: 0x0000000000000000\n";
    let second = "SHELL_AP_CPU: 0x0000000000000001\nSHELL_AP_COUNT: 0x0000000000000064\nSHELL_AP_CHECKSUM: 0x0000000000000063\nSHELL_AP_CPUS: 0x0000000000000003\nSHELL_AP_MIGRATIONS: 0x0000000000000001\n";
    let valid = format!("{prefix}{first}{second}");
    assert!(migration_evidence(&SerialLog::parse(valid.as_bytes()),2).is_ok());
    for invalid in [
        valid.replace("SHELL_AP_CPU: 0x0000000000000001","SHELL_AP_CPU: 0x0000000000000002"),
        valid.replace("SHELL_AP_CPUS: 0x0000000000000003","SHELL_AP_CPUS: 0x0000000000000004"),
        valid.replace("SHELL_AP_MIGRATIONS: 0x0000000000000001","SHELL_AP_MIGRATIONS: 0x0000000000000000"),
        valid.replace("SHELL_AP_MIGRATIONS: 0x0000000000000001\n",""),
        valid.replacen("SHELL_AP_CHECKSUM: 0x0000000000000063","SHELL_AP_CHECKSUM: 0x0000000000000062",1),
    ] {
        assert!(migration_evidence(&SerialLog::parse(invalid.as_bytes()),2).is_err());
    }
}

// ====== ps2_fifo_detects_transport_loss ======

#[test]
fn ps2_fifo_detects_transport_loss() {
    let input = "pckbd_kbd_read_data 0xfa\ninput_event_key_qcode con -1, key qcode b, down 1\n";
    let byte = "ps2_put_keycode device keycode 0x32\n";
    let read = "pckbd_kbd_read_data 0x32\n";
    let valid = format!("{input}{byte}{read}pckbd_kbd_read_data 0xfa\n");
    assert_eq!(trace::ps2_fifo(valid.as_bytes()).unwrap(),(1,1,1));
    for invalid in [
        String::new(),
        format!("{input}{byte}"),
        format!("{input}{byte}pckbd_kbd_read_data 0x33\n"),
        format!("{input}{}",byte.repeat(17)),
        format!("{input}ps2_put_keycode malformed\n"),
    ] {
        assert!(trace::ps2_fifo(invalid.as_bytes()).is_err());
    }
    let full = format!("{input}{}{}",byte.repeat(16),read.repeat(16));
    assert_eq!(trace::ps2_fifo(full.as_bytes()).unwrap(),(16,16,16));
}

// ====== strings ======

fn strings(items: &[&str]) -> Vec<String> {
    items.iter().map(|item| item.to_string()).collect()
}

// ====== input_capture_detects_missing_first_character ======

#[test]
fn input_capture_detects_missing_first_character() {
    let pending = SerialLog::parse(b"PS2_UNICODE: 0x0000000000000078\nPS2_UNICODE: 0x0000000000000062\n");
    assert!(input_prefix_valid(&pending,"bridge status",1));
    let missing = SerialLog::parse(b"PS2_UNICODE: 0x0000000000000078\nPS2_UNICODE: 0x0000000000000072\n");
    assert!(!input_prefix_valid(&missing,"bridge status",1));
    assert!(!input_prefix_valid(&pending,"",1));
    assert!(!input_prefix_valid(&pending,"bridge status",3));
}

// ====== image_capture_requires_bounded_writable_load_segments ======

#[test]
fn image_capture_requires_bounded_writable_load_segments() {
    let mut bytes = vec![0u8;120];
    bytes[..6].copy_from_slice(b"\x7fELF\x02\x01");
    bytes[32..40].copy_from_slice(&64u64.to_le_bytes());
    bytes[54..56].copy_from_slice(&56u16.to_le_bytes());
    bytes[56..58].copy_from_slice(&1u16.to_le_bytes());
    bytes[64..68].copy_from_slice(&1u32.to_le_bytes());
    bytes[68..72].copy_from_slice(&6u32.to_le_bytes());
    bytes[80..88].copy_from_slice(&0xffffffff80000000u64.to_le_bytes());
    bytes[104..112].copy_from_slice(&8192u64.to_le_bytes());
    assert_eq!(writable_image_ranges(&bytes),Some(vec![(0xffffffff80000000,8192)]));
    assert_eq!(writable_image_ranges(&bytes[..119]),None);
    bytes[104..112].copy_from_slice(&u64::MAX.to_le_bytes());
    assert_eq!(writable_image_ranges(&bytes),None);
}

// ====== sha256_matches_standard_vectors ======

#[test]
fn sha256_matches_standard_vectors() {
    assert_eq!(hash_bytes(b""), "E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855");
    assert_eq!(hash_bytes(b"abc"), "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD");
    assert_eq!(
        hash_bytes(b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
        "248D6A61D20638B8E5C026930C3E6039A33CE45964FF2167F6ECEDD419DB06C1"
    );
    assert_eq!(
        hash_bytes(&vec![b'a'; 1_000_000]),
        "CDC76E5C9914FB9281A1C7E284D73E67F1809A48A497200E046D39CCC7112CD0"
    );
}

// ====== serial_strips_ansi_and_splits_like_python ======

#[test]
fn serial_strips_ansi_and_splits_like_python() {
    assert_eq!(strip_ansi("\u{1b}[32m[ OK ]\u{1b}[0m X\u{1b}[?25l"), "[ OK ] X");
    assert_eq!(strip_ansi("\u{1b}[\u{1b}[1mZ"), "\u{1b}[Z");
    assert_eq!(split_lines("a\r\nb\rc\nd\u{b}e\u{1c}f\u{85}g\u{2028}h\n"), ["a", "b", "c", "d", "e", "f", "g", "h"]);
    assert_eq!(split_lines("a\n\nb"), ["a", "", "b"]);
    assert!(split_lines("").is_empty());
}

// ====== serial_markers_match_whole_lines ======

#[test]
fn serial_markers_match_whole_lines() {
    let log = SerialLog::parse(
        b"\x1b[32m[ OK ]\x1b[0m KERNEL_READY\r\n[OK]  B_1\n[  WARN ]\tC\n[ INFO ] lower\n[ OK ]NOSPACE\n\
          prefix [ OK ] D\n[ OK ] E extra\n[ FAIL ] F\n",
    );
    let names: Vec<_> = log.events.iter().map(|event| (event.line, event.level.as_str(), event.name.as_str())).collect();
    assert_eq!(names, [(0, "OK", "KERNEL_READY"), (1, "OK", "B_1"), (2, "WARN", "C"), (7, "FAIL", "F")]);
    assert_eq!(log.count("KERNEL_READY", Some("OK")), 1);
    assert_eq!(log.count("KERNEL_READY", Some("FAIL")), 0);
    assert_eq!(log.failures(), ["F"]);
    assert!(log.before("KERNEL_READY", "F"));
    assert!(!log.before("F", "KERNEL_READY"));
    assert!(!log.before("KERNEL_READY", "ABSENT"));
    assert!(!log.has("KERNEL_READY_TIMEOUT"));
}

// ====== serial_fields_reject_near_misses ======

#[test]
fn serial_fields_reject_near_misses() {
    let log = SerialLog::parse(
        b"A: 0x0000000000000001\nA: 0x00000000000000FF trailing\nB: 0x00000000000000012\nC: 0x000000000000000x\n\
          D: 0x000000000000001\nlow: 0x0000000000000001\n E_1: 0x0000000000000002 \n",
    );
    assert_eq!(log.numbers("A"), [1, 255]);
    assert_eq!(log.numbers("E_1"), [2]);
    for absent in ["B", "C", "D", "low"] {
        assert!(log.numbers(absent).is_empty(), "{absent}");
    }
    assert_eq!(log.number("A", 1), Ok(255));
    assert_eq!(log.number("A", 2), Err("Missing numeric evidence: A".to_string()));
}

// ====== serial_terminal_states ======

#[test]
fn serial_terminal_states() {
    for text in [
        "x KERNEL_EXCEPTION_HALTED y",
        "aDISPATCH_FAILEDb",
        "PS2_INPUT_FAILED",
        "KERNEL_CONSOLE_DRAW_REJECTED_PM",
        "PANIC",
        "a PANIC: b",
        "KERNEL_SMP_PANIC",
        "KERNEL_SMP_PANIC_HALTED",
    ] {
        assert!(SerialLog::parse(text.as_bytes()).terminal(), "{text}");
    }
    for text in ["", "PANICKED", "NOPANIC", "PANIC_REASON", "XKERNEL_SMP_PANIC", "KERNEL_SMP_PANIC_HALTEDX", "KERNEL_READY"] {
        assert!(!SerialLog::parse(text.as_bytes()).terminal(), "{text}");
    }
}

// ====== monitor_registers ======

#[test]
fn monitor_registers() {
    let line = b"(qemu) info registers\r\nRIP=ffff800000001000 RFL=00000002 [---] CPL=3 II=0\r\n";
    assert_eq!(trace::registers(line), Some((0xffff_8000_0000_1000, 3)));
    assert_eq!(trace::registers(b"RIP=10 CPL=0 CPL=2\n"), Some((0x10, 2)));
    assert_eq!(trace::registers(b"RIP=10 CPL=0"), Some((0x10, 0)));
    assert_eq!(trace::registers(b"RIP=10\nCPL=0\n"), None);
    assert_eq!(trace::registers(b"RIP=10 CPL=4\n"), None);
    assert_eq!(trace::registers(b"RIP=10 XCPL=0\n"), None);
    assert_eq!(trace::registers(b"RIP=10 CPL=01\n"), None);
    assert_eq!(trace::registers(b"RIP=zz CPL=0\nRIP=20 CPL=1\n"), Some((0x20, 1)));
    assert_eq!(trace::registers(b""), None);
}

// ====== monitor_halt ======

#[test]
fn monitor_halt() {
    let block = |rax: &str, lines: usize, hlt: &str| {
        let mut text = format!("RAX={rax} RBX=0\r\n");
        text.push_str(&"filler\r\n".repeat(lines));
        text.push_str(&format!("RIP=1 RFL=2 CPL=0 HLT={hlt}\r\n"));
        text.into_bytes()
    };
    assert!(trace::halted(&block("000000004b354641", 3, "1")));
    assert!(trace::halted(&block("000000004B354641", 0, "1")));
    assert!(trace::halted(&block("000000004b354641", 4, "1")));
    assert!(!trace::halted(&block("000000004b354641", 5, "1")));
    assert!(!trace::halted(&block("000000004b354641", 3, "0")));
    assert!(!trace::halted(&block("000000004b354642", 3, "1")));
    assert!(trace::halted(b"rax=000000004b354641\nrip=1 hlt=1"));
    assert!(!trace::halted(b"RAX=000000004b354641\rRIP=1 HLT=1\n"));
    assert!(!trace::halted(b"RAX=000000004b354641\nRIP=1 HLT=10\n"));
    assert!(!trace::halted(b"RAX=000000004b354641\n RIP=1 HLT=1\n"));
}

// ====== trace_events ======

#[test]
fn trace_events() {
    let text = b"\
        0: v=0e e=0003 i=0 cpl=0 IP=0038:ffff800000002000 pc=ffff800000002000 SP=0030:1 CR2=0000000000406000\n\
        1: v=06 e=0000 i=0 cpl=3 IP=0033:1 pc=1\n\
        2: v=0D e=0000 i=0 CPL=3 IP=0033:1\n\
        3: v=0e e=0005 i=0 cpl=3 IP=0033:1 CR2=2\n\
        4: v=41 e=0000 i=0 cpl=3 IP=0033:1\n\
        5: v=0e e=0000 i=1 cpl=0 IP=0038:1 CR2=2\n\
        6: v=0e e=0000 i=0 cpl=0 IP=0038:1 pc=1\n\
        7: xv=06 e=0 i=0 cpl=3\n\
        8: v=06 e=0 i=0 cpl=30\n\
        9: V=0E E=0011 I=0 CPL=0 ip=0038:AB cr2=CD cr2=EF\n";
    assert_eq!(
        trace::user_faults(text),
        [
            ("06".to_string(), "0000".to_string()),
            ("0D".to_string(), "0000".to_string()),
            ("0e".to_string(), "0005".to_string()),
        ]
    );
    let faults: Vec<_> = trace::kernel_faults(text).iter().map(|fault| (fault.error, fault.rip, fault.cr2)).collect();
    assert_eq!(faults, [(3, 0xffff_8000_0000_2000, 0x406000), (0x11, 0xab, 0xef)]);
    assert!(trace::triple_fault(b"x TRIPLE Fault y"));
    assert!(!trace::triple_fault(b"triple faul"));
}

// ====== results_match_python_json ======

#[test]
fn results_match_python_json() {
    let value = object(vec![
        ("Passed", Value::Number(1)),
        ("Empty", Value::List(vec![])),
        ("Text", Value::Text("a\"\\\n\u{e8}\u{1f600}\u{7f}\u{1}".to_string())),
        ("Results", Value::List(vec![object(vec![("Smap", Value::Bool(true)), ("Faults", Value::List(vec![Value::Number(3)]))])])),
    ]);
    let expected = concat!(
        "{\n",
        "  \"Passed\": 1,\n",
        "  \"Empty\": [],\n",
        "  \"Text\": \"a\\\"\\\\\\n\\u00e8\\ud83d\\ude00\\u007f\\u0001\",\n",
        "  \"Results\": [\n",
        "    {\n",
        "      \"Smap\": true,\n",
        "      \"Faults\": [\n",
        "        3\n",
        "      ]\n",
        "    }\n",
        "  ]\n",
        "}"
    );
    assert_eq!(render(&value), expected);
}

// ====== vm_arguments_match_python ======

#[test]
fn vm_arguments_match_python() {
    let paths = Paths { qemu_dir: PathBuf::from("C:/Program Files/qemu"), loader: PathBuf::from("x") };
    let plan = Plan { memory: 128, smp: 1, inject: Inject::None, cpu: "max", machine: "q35" };
    let list = arguments(Path::new("D:\\out\\boot-1"), &paths, &plan);
    assert_eq!(
        list,
        strings(&[
            "-machine", "q35", "-cpu", "max", "-accel", "tcg", "-m", "128", "-smp", "1", "-net", "none",
            "-vga", "std", "-display", "none", "-monitor", "stdio", "-no-reboot",
            "-serial", "file:D:/out/boot-1/serial.log",
            "-d", "int,cpu_reset", "-D", "D:/out/boot-1/qemu.log",
            "-drive", "if=pflash,format=raw,readonly=on,file=C:/Program Files/qemu/share/edk2-x86_64-code.fd",
            "-drive", "if=pflash,format=raw,file=D:/out/boot-1/vars.fd",
            "-drive", "format=raw,file=fat:rw:D:/out/boot-1/esp",
            "-drive", "if=none,id=vblk0,format=raw,file=D:/out/boot-1/vblk.img",
            "-device", "virtio-blk-pci,drive=vblk0,disable-legacy=on",
        ])
    );
}

// ====== standard_limits_match_python ======

#[test]
fn standard_limits_match_python() {
    let limits = Limits::standard();
    assert_eq!(limits.wait, Duration::from_secs(40));
    assert_eq!(limits.window, Duration::from_secs(8));
    assert_eq!(limits.window_poll, Duration::from_millis(300));
    assert_eq!(limits.negative, Duration::from_secs(60));
    assert_eq!(limits.close, Duration::from_secs(5));
}

// ====== cli_mirrors_campaign_arguments ======

#[test]
fn cli_mirrors_campaign_arguments() {
    let parsed = |items: &[&str]| cli::parse(strings(items));
    let Ok(Mode::Run(run)) = parsed(&["--image", "k.elf", "--boots", "3", "--copy-negative", "23"]) else {
        panic!("negative campaign rejected");
    };
    assert_eq!((run.boots, run.negative, run.inject), (3, Some(23), Inject::None));
    let Ok(Mode::Run(run)) = parsed(&["--image", "k.elf", "--copy"]) else { panic!("copy campaign rejected") };
    assert_eq!((run.boots, run.negative), (10, None));
    for rejected in [
        &["--copy"][..],
        &["--image", "k.elf"],
        &["--image", "k.elf", "--copy", "--boots", "0"],
        &["--image", "k.elf", "--copy", "--boots", "11"],
        &["--image", "k.elf", "--copy-negative", "19"],
        &["--image", "k.elf", "--copy-negative", "26"],
        &["--image", "k.elf", "--copy", "--inject", "other"],
        &["--image", "k.elf", "--copy", "--bad"],
        &["--image"],
        &["parity", "one"],
    ] {
        assert!(parsed(rejected).is_err(), "{rejected:?}");
    }
    assert_eq!(parsed(&["dump", "d"]), Ok(Mode::Dump(PathBuf::from("d"))));
}

// ====== console_recovery_requires_distinct_evidence ======

#[test]
fn console_recovery_requires_distinct_evidence() {
    use qemu_runner_core::scenario::ordinary::{NO_UI_CASE, check_desktop_output};

    let args = strings(&["--image", "kernel.elf", "--ordinary-no-ui"]);
    let cli::Mode::Run(options) = cli::parse(args).unwrap() else {
        panic!("Expected a boot campaign");
    };

    assert!(options.ordinary);
    assert_eq!(options.negative, Some(NO_UI_CASE));

    let complete = b"USER: VoidOS init vfs supervisor ok";
    let recovery = b"USER: VoidOS console fallback: UI unavailable";
    let failed = b"USER: VoidOS console fallback: UI failed";

    assert!(check_desktop_output(complete, false).is_ok());
    assert!(check_desktop_output(recovery, true).is_ok());
    assert!(check_desktop_output(complete, true).is_err());
    assert!(check_desktop_output(recovery, false).is_err());

    for serial in [b"".as_slice(), failed.as_slice()] {
        assert!(check_desktop_output(serial, true).is_err());
        assert!(check_desktop_output(serial, false).is_err());
    }
}

// ====== ordinary_options_and_cr4 ======

#[test]
fn ordinary_options_and_cr4() {
    let args = strings(&["--image", "i", "--ordinary", "--smp", "4", "--cpu", "max,-smap"]);
    let Ok(Mode::Run(options)) = cli::parse(args) else { panic!("rejected") };
    assert!(options.ordinary);
    assert_eq!((options.smp, options.cpu), (4, "max,-smap"));
    assert!(cli::parse(strings(&["--image", "i", "--ordinary", "--smp", "9"])).is_err());
    assert!(cli::parse(strings(&["--image", "i", "--ordinary", "--cpu", "other"])).is_err());
    assert!(cli::parse(strings(&["--image", "i", "--process-negative", "37"])).is_ok());
    assert!(cli::parse(strings(&["--image", "i", "--process-negative", "38"])).is_err());
    assert_eq!(parse_cr4(b"CPU#3\r\nCR3=1 CR4=00300ee8 \r\n", 3), Some(0x300ee8));
    assert_eq!(parse_cr4(b"CPU#0\nCR4=00300ee8\n", 3), None);
    assert_eq!(parse_cr4(b"CPU#3\nCPU#0\nCR4=00300ee8\n", 3), None);
    assert_eq!(parse_cr4(b"CPU#0\nCR4=1\nCPU#3\nCR4=2\n", 3), Some(2));
    let idle = b"CPU#0\nRAX=0 RBX=0\nRIP=ffffffff80001000 RFL=00000202 [-------] CPL=0 II=0 A20=1 SMM=0 HLT=1\n";
    assert_eq!(parse_register(idle, 0, b"RFL="), Some(0x202));
    assert_eq!(parse_register(idle, 0, b"HLT="), Some(1));
    assert_eq!(parse_register(idle, 1, b"HLT="), None);
    assert_eq!(parse_cr4(b"CPU#3\nCR4=0030", 3), None);
    assert_eq!(parse_cr4(b"CPU#3\nCR4=x\n", 3), None);
    assert_eq!(parse_cr4(b"CR4=00300ee8\n", 3), None);
}

// ====== monitor_memory ======

#[test]
fn monitor_memory() {
    assert_eq!(parse_register(b"CPU#0\nIDT=     ffffffff80001000 00000fff\n",0,b"IDT="),Some(0xffffffff80001000));
    let dump = b"(qemu) x /4gx 0xffffffff80000000\r\n\
        ffffffff80000000: 0xffffffff80000000 0x0000000000000040\r\n\
        ffffffff80000010: 0x0000000000000000 0x00000000000000d1\r\n(qemu) ";
    assert_eq!(parse_memory(dump, 0xffffffff80000000, 4), Some(vec![0xffffffff80000000, 0x40, 0, 0xd1]));
    assert!(parse_memory(b"ffffffff80000000: 0x0000000000000000", 0xffffffff80000000, 1).is_none());
    assert!(parse_memory(b"ffffffff80000000: 0x00000000\n", 0xffffffff80000000, 1).is_none());
    assert!(parse_memory(dump, 0xffffffff80000000, 5).is_none());
    assert!(parse_memory(dump, 0xffffffff80000008, 4).is_none());
    assert!(parse_memory(b"ffffffff80000000: Cannot access memory\n", 0xffffffff80000000, 4).is_none());
    assert!(parse_memory(b"ffffffff80000000: 0x1\nffffffff80000010: 0x2\n", 0xffffffff80000000, 2).is_none());
}

// ====== persistent_dispatcher_gate ======

#[test]
fn persistent_dispatcher_gate() {
    let text = "[ OK ] KERNEL_READY\n[ OK ] KERNEL_DISPATCHER_READY\n\
        KERNEL_DISPATCH_IDLE_CYCLES: 0x0000000000000001\nKERNEL_DISPATCH_TIMER_TICKS: 0x000000000000000a\n\
        KERNEL_DISPATCH_FREE_PAGES: 0x0000000000000100\n[ OK ] KERNEL_DISPATCH_IDLE_OK\n\
        KERNEL_DISPATCH_IDLE_CYCLES: 0x00000000000000c8\nKERNEL_DISPATCH_TIMER_TICKS: 0x0000000000000070\n\
        KERNEL_DISPATCH_FREE_PAGES: 0x0000000000000100\n[ OK ] KERNEL_DISPATCH_IDLE_OK\n";
    assert!(dispatcher_evidence(&SerialLog::parse(text.as_bytes())).is_ok());
    let partial = format!("{text}KERNEL_DISPATCH_IDLE_CYCLES: 0x0000000000000190\n");
    assert!(dispatcher_evidence(&SerialLog::parse(partial.as_bytes())).is_ok());
    for invalid in [
        String::new(),
        text.replace("IDLE_CYCLES: 0x00000000000000c8", "IDLE_CYCLES: 0x0000000000000001"),
        text.replace("TIMER_TICKS: 0x0000000000000070", "TIMER_TICKS: 0x000000000000000a"),
        text.replacen("FREE_PAGES: 0x0000000000000100", "FREE_PAGES: 0x0000000000000101", 1),
        text.replace("[ OK ] KERNEL_DISPATCHER_READY\n", ""),
        format!("{text}[ FAIL ] SCHEDULER_RUNTIME_FAILED\n"),
        format!("{text}[ OK ] KERNEL_DISPATCH_IDLE_OK\n"),
        format!("{text}[ OK ] KERNEL_SCHEDULER_CLEANUP_OK\n\
            SCHEDULER_BUDGET_BEFORE: 0x0000000000000101\n\
            SCHEDULER_BUDGET_AFTER: 0x0000000000000100\n"),
    ] {
        assert!(dispatcher_evidence(&SerialLog::parse(invalid.as_bytes())).is_err());
    }
}

// ====== production_preemption_gate ======

#[test]
fn production_preemption_gate() {
    for (outside, suspended, overruns, valid) in [
        (0, 10, 0, false),
        (1, 0, 0, false),
        (3, 2, 0, false),
        (1, 10, 1, false),
        (1, 1, 0, true),
        (20, 30, 0, true),
    ] {
        let text = format!(
            "KERNEL_PREEMPT_OUTSIDE_WINDOW: 0x{outside:016x}\nKERNEL_PREEMPT_SUSPENDED: 0x{suspended:016x}\nKERNEL_PREEMPT_OVERRUNS: 0x{overruns:016x}\n"
        );
        assert_eq!(preemption_evidence(&SerialLog::parse(text.as_bytes())).is_ok(), valid);
    }
    for text in [
        "",
        "KERNEL_PREEMPT_OUTSIDE_WINDOW: 0x1\n",
        "KERNEL_PREEMPT_OUTSIDE_WINDOW: 0x1\nKERNEL_PREEMPT_SUSPENDED: 0x1\n",
    ] {
        assert!(preemption_evidence(&SerialLog::parse(text.as_bytes())).is_err());
    }
}

// ====== host_execution_state ======

#[test]
fn host_execution_state() {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn SetThreadExecutionState(flags: u32) -> u32;
    }
    const CONTINUOUS: u32 = 0x8000_0000;
    let previous = unsafe { SetThreadExecutionState(CONTINUOUS) };
    assert_ne!(previous, 0);
    {
        let _awake = qemu_runner_core::vm::job::SystemAwake::new().expect("system wake request");
        let state = unsafe { SetThreadExecutionState(CONTINUOUS | 1) };
        assert_eq!(state & 1, 1);
    }
    let restored = unsafe { SetThreadExecutionState(previous | CONTINUOUS) };
    assert_eq!(restored, CONTINUOUS);
}

// ====== usb_image_gpt_and_fat32 ======

#[test]
fn usb_image_gpt_and_fat32() {
    use qemu_runner_core::vm::usb_image;

    assert!(usb_image::build_usb_image_bytes(&[], b"kern", &[]).is_err());
    assert!(usb_image::build_usb_image_bytes(b"ldr", &[], &[]).is_err());

    let loader = vec![0x4Du8; 1024];
    let kernel = vec![0x7Fu8; 2048];
    let init = vec![0x90u8; 512];
    let img = usb_image::build_usb_image_bytes(&loader, &kernel, &[(b"INIT    ELF", &init)]).expect("usb image");
    assert_eq!(img.len(), usb_image::TOTAL_SECTORS * usb_image::SECTOR_BYTES);

    // Protective MBR (LBA 0)
    assert_eq!(img[446 + 4], 0xEE);
    assert_eq!(&img[510..512], &[0x55, 0xAA]);

    // Primary GPT header (LBA 1) + CRC32 verification
    let mut hdr = img[512..512 + 92].to_vec();
    assert_eq!(&hdr[0..8], b"EFI PART");
    let stored_crc = u32::from_le_bytes(hdr[16..20].try_into().unwrap());
    hdr[16..20].copy_from_slice(&0u32.to_le_bytes());
    assert_eq!(usb_image::crc32_ieee(&hdr), stored_crc);

    // Primary Partition Entry Array (LBA 2..33)
    let entries = &img[2 * 512..2 * 512 + usb_image::GPT_ENTRY_COUNT * usb_image::GPT_ENTRY_BYTES];
    assert_eq!(&entries[0..16], &usb_image::ESP_TYPE_GUID);
    let stored_entries_crc = u32::from_le_bytes(hdr[88..92].try_into().unwrap());
    assert_eq!(usb_image::crc32_ieee(entries), stored_entries_crc);

    // Backup GPT header (last LBA)
    let backup_off = (usb_image::TOTAL_SECTORS - 1) * 512;
    let mut bhdr = img[backup_off..backup_off + 92].to_vec();
    assert_eq!(&bhdr[0..8], b"EFI PART");
    let stored_bcrc = u32::from_le_bytes(bhdr[16..20].try_into().unwrap());
    bhdr[16..20].copy_from_slice(&0u32.to_le_bytes());
    assert_eq!(usb_image::crc32_ieee(&bhdr), stored_bcrc);

    // FAT32 BPB at LBA 2048 + FSInfo + Backup Boot Sector
    let part = &img[usb_image::PART_START_LBA * 512..];
    assert_eq!(&part[82..90], b"FAT32   ");
    assert_eq!(&part[510..512], &[0x55, 0xAA]);
    assert_eq!(&part[512..516], &0x4161_5252u32.to_le_bytes());
    assert_eq!(&part[0..512], &part[6 * 512..7 * 512]);
}

// ====== smp_planner_covers_all_cpus_and_modes ======

#[test]
fn smp_planner_covers_all_cpus_and_modes() {
    assert!(SmpPlanner::new(0, true, true).is_err());
    assert!(SmpPlanner::new(65, true, true).is_err());
    assert_eq!(pinned_cpu(0, 0), None);
    assert_eq!(pinned_cpu(65, 0), None);
    assert_eq!(pinned_cpu(1, 0), Some(0));
    assert_eq!(pinned_cpu(1, 5), Some(0));

    let mut single = SmpPlanner::new(1, true, true).expect("1 vCPU planner");
    assert_eq!(single.next_job(), None);

    for cpus in [2u32, 4, 8] {
        let mut planner = SmpPlanner::new(cpus, true, true).expect("SMP planner");
        let mut seen_pinned = vec![0u32; cpus as usize];
        let mut auto_single = 0u32;
        let mut auto_batch = 0u32;
        let rounds = (cpus as usize) * 3;
        for _ in 0..rounds {
            let job = planner.next_job().expect("SMP job");
            match job.kind {
                SmpJobKind::Pinned(cpu) => {
                    assert!(cpu < cpus, "CPU {cpu} out of range for {cpus} vCPUs");
                    seen_pinned[cpu as usize] += 1;
                    assert_eq!(job.count, LONG_COUNT);
                    assert_eq!(job.command(true), format!("ap {LONG_COUNT} {cpu}"));
                }
                SmpJobKind::AutoSingle => {
                    auto_single += 1;
                    assert_eq!(job.count, LONG_COUNT);
                    assert_eq!(job.command(true), format!("ap {LONG_COUNT} auto"));
                }
                SmpJobKind::AutoBatch(tasks) => {
                    auto_batch += 1;
                    assert!(tasks > cpus && tasks <= 16);
                    assert_eq!(job.count, BATCH_COUNT);
                    assert_eq!(job.command(true), format!("ap {BATCH_COUNT} auto {tasks}"));
                }
            }
        }
        assert!(seen_pinned.iter().all(|count| *count == 2), "cpus={cpus}: {seen_pinned:?}");
        assert!(auto_single >= 1 && auto_batch >= 1, "cpus={cpus}: single={auto_single}, batch={auto_batch}");
    }

    let mut non_migrating = SmpPlanner::new(4, true, false).expect("non-migrating planner");
    let seq: Vec<_> = (0..6).map(|_| non_migrating.next_job().unwrap().kind).collect();
    assert_eq!(
        seq,
        vec![
            SmpJobKind::Pinned(1),
            SmpJobKind::Pinned(2),
            SmpJobKind::Pinned(3),
            SmpJobKind::Pinned(1),
            SmpJobKind::Pinned(2),
            SmpJobKind::Pinned(3),
        ]
    );
}

// ====== smp_validation_rejects_inconsistent_and_failed_records ======

#[test]
fn smp_validation_rejects_inconsistent_and_failed_records() {
    let record = |cpu: u64, count: u64, checksum: u64, mask: u64, moves: u64, batch: Option<u64>| {
        let sum = count * (count + 1) / 2;
        let mut out = String::new();
        if let Some(tasks) = batch {
            out.push_str(&format!("SHELL_AP_TASKS: 0x{tasks:016x}\nSHELL_AP_MAX_INDEX: 0x0000000000000010\n"));
        }
        out.push_str(&format!(
            "SHELL_AP_CPUS: 0x{mask:016x}\n\
             SHELL_AP_MIGRATIONS: 0x{moves:016x}\n\
             SHELL_AP_CPU: 0x{cpu:016x}\n\
             SHELL_AP_COUNT: 0x{count:016x}\n\
             SHELL_AP_SUM: 0x{sum:016x}\n\
             SHELL_AP_CHECKSUM: 0x{checksum:016x}\n"
        ));
        out
    };

    let plan = vec![
        SmpJobPlan { kind: SmpJobKind::Pinned(0), count: 100 },
        SmpJobPlan { kind: SmpJobKind::Pinned(1), count: 100 },
        SmpJobPlan { kind: SmpJobKind::AutoBatch(8), count: 50 },
        SmpJobPlan { kind: SmpJobKind::AutoSingle, count: 100 },
    ];
    let header = "[ OK ] KERNEL_AP_MIGRATION_READY\n";
    let valid = format!(
        "{header}{}{}{}{}",
        record(0, 100, 0xaa, 0x1, 0, None),
        record(1, 100, 0xaa, 0x2, 0, None),
        record(2, 50, 0xbb, 0xf, 3, Some(8)),
        record(3, 100, 0xaa, 0xa, 1, None),
    );
    let rendered = render(&validate_migration_records(&SerialLog::parse(valid.as_bytes()), 4, Some(&plan)).expect("valid"));
    assert!(rendered.contains("\"Jobs\": 4"), "{rendered}");
    assert!(rendered.contains("\"MigratableJobs\": 2"), "{rendered}");
    assert!(rendered.contains("\"MigratedJobs\": 2"), "{rendered}");
    assert!(rendered.contains("\"Migrations\": 4"), "{rendered}");
    assert!(rendered.contains("\"VisitedCpus\": 15"), "{rendered}");
    assert!(rendered.contains("\"MigratingCpus\": 15"), "{rendered}");

    // Batch visiting multiple CPUs with 0 migrations (different tasks on different CPUs) is valid.
    let batch_no_move = format!(
        "{header}{}{}{}{}",
        record(0, 100, 0xaa, 0x1, 0, None),
        record(1, 100, 0xaa, 0x2, 0, None),
        record(2, 50, 0xbb, 0xf, 0, Some(8)),
        record(3, 100, 0xaa, 0x8, 0, None),
    );
    assert!(validate_migration_records(&SerialLog::parse(batch_no_move.as_bytes()), 4, Some(&plan)).is_ok());

    let invalid_cases = [
        // Remote error marker
        format!("{valid}[ WARN ] SHELL_AP_FAILED\n"),
        // Duplicate extra result
        format!("{valid}{}", record(0, 100, 0xaa, 0x1, 0, None)),
        // Incomplete records (missing last job)
        format!("{header}{}{}{}", record(0, 100, 0xaa, 0x1, 0, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0xf, 3, Some(8))),
        // Pinned job ran on wrong CPU
        format!("{header}{}{}{}{}", record(2, 100, 0xaa, 0x4, 0, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0xf, 3, Some(8)), record(3, 100, 0xaa, 0xa, 1, None)),
        // Pinned job reports impossible migration
        format!("{header}{}{}{}{}", record(0, 100, 0xaa, 0x3, 1, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0xf, 3, Some(8)), record(3, 100, 0xaa, 0xa, 1, None)),
        // Single CPU mask with non-zero migrations
        format!("{header}{}{}{}{}", record(0, 100, 0xaa, 0x1, 0, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0x4, 1, Some(8)), record(3, 100, 0xaa, 0xa, 1, None)),
        // CPU mask out of range for 4 vCPUs
        format!("{header}{}{}{}{}", record(0, 100, 0xaa, 0x1, 0, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0x1f, 3, Some(8)), record(3, 100, 0xaa, 0xa, 1, None)),
        // Checksum differs after CPU change
        format!("{header}{}{}{}{}", record(0, 100, 0xaa, 0x1, 0, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0xf, 3, Some(8)), record(3, 100, 0xab, 0xa, 1, None)),
        // Wrong batch task count
        format!("{header}{}{}{}{}", record(0, 100, 0xaa, 0x1, 0, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0xf, 3, Some(4)), record(3, 100, 0xaa, 0xa, 1, None)),
        // Missing batch task record
        format!("{header}{}{}{}{}", record(0, 100, 0xaa, 0x1, 0, None), record(1, 100, 0xaa, 0x2, 0, None), record(2, 50, 0xbb, 0xf, 3, None), record(3, 100, 0xaa, 0xa, 1, None)),
    ];

    for (case_index, text) in invalid_cases.iter().enumerate() {
        assert!(
            validate_migration_records(&SerialLog::parse(text.as_bytes()), 4, Some(&plan)).is_err(),
            "case {case_index} unexpectedly passed"
        );
    }
}
