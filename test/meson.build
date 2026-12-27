project(
    'voidos-host-tests',
    'c',
    'cpp',
    'rust',
    meson_version: '>=1.12.1',
    default_options: [
        'c_std=c11',
        'cpp_std=c++17',
        'rust_std=2024',
        'warning_level=3',
        'werror=true',
        'optimization=2',
        'b_ndebug=false',
        'b_vscrt=md',
        'b_sanitize=address',
    ],
)

if host_machine.system() != 'windows' or host_machine.cpu_family() != 'x86_64' or meson.get_compiler('c').get_id() != 'msvc'
    error('VoidOS host tests require x64 Windows and MSVC.')
endif

fs = import('fs')
repo = '..'
inc = include_directories(repo)
rustc = find_program('rustc')
runtime = environment()
runtime.prepend('PATH', fs.parent(find_program('cl').full_path()))

# ====== clock ======

clock_test = executable(
    'clock_host',
    repo / 'kernel/time/clock.c',
    'kernel/time/clock_test.c',
    include_directories: inc,
)
test('clock', clock_test, env: runtime)

tsc_test = executable(
    'tsc_host',
    repo / 'arch/x86/kernel/timer/tsc/tsc.c',
    repo / 'kernel/time/clock.c',
    'arch/x86/kernel/timer/tsc/tsc_test.c',
    include_directories: inc,
)
test('tsc', tsc_test, env: runtime)

# ====== sync ======

sync_rust = executable(
    'sync_atomics_rust',
    'kernel/sync/rust/atomics/operations_test.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('sync_atomics_rust', sync_rust)

sync_atomics_obj = custom_target(
    'sync_atomics_obj',
    input: files(repo / 'kernel/sync/rust/atomics/operations.rs'),
    output: 'sync_atomics.obj',
    depfile: 'sync_atomics.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

sync_host = executable(
    'sync_host',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    repo / 'arch/x86/lib/synchronization/context.c',
    'kernel/sync/context/provider.c',
    'kernel/sync/backend.c',
    'kernel/sync/cases.c',
    'kernel/sync/threads.c',
    'kernel/sync/main.c',
    sync_atomics_obj,
    include_directories: inc,
)
test('sync_core', sync_host, env: runtime)
foreach threads : ['2', '4', '8']
    test('sync_threads_' + threads, sync_host, args: ['threads', threads], env: runtime)
endforeach

# ====== scheduler ======

scheduler_owner_rust = executable(
    'scheduler_owner_rust',
    repo / 'kernel/scheduler/rust/state/owner.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('scheduler_owner_rust', scheduler_owner_rust)

scheduler_bindings_rust = executable(
    'scheduler_bindings_rust',
    repo / 'kernel/scheduler/rust/irq/bindings.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('scheduler_bindings_rust', scheduler_bindings_rust)

scheduler_payload_rust = executable(
    'scheduler_payload_rust',
    repo / 'kernel/scheduler/rust/payload/channel.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('scheduler_payload_rust', scheduler_payload_rust)

scheduler_preempt = executable(
    'scheduler_preempt',
    repo / 'kernel/scheduler/preempt.c',
    'kernel/scheduler/preempt_test.c',
    include_directories: inc,
)
test('scheduler_preempt', scheduler_preempt, env: runtime)

# ====== console line editor ======

line_editor_rust = executable(
    'line_editor_rust',
    repo / 'kernel/console/line/rust/editor/plan.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('line_editor_rust', line_editor_rust)

line_gateway_obj = custom_target(
    'line_gateway_obj',
    input: files(repo / 'kernel/input/integration/rust/ffi/ps2.rs'),
    output: 'line_gateway.obj',
    depfile: 'line_gateway.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

line_abi = executable(
    'line_abi',
    'kernel/console/line/editor/abi_test.c',
    repo / 'kernel/console/line/line.c',
    line_gateway_obj,
    include_directories: inc,
)
test('line_abi', line_abi, env: runtime)

shell_command_rust = executable(
    'shell_command_rust',
    repo / 'kernel/shell/rust/command/command.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('shell_command_rust', shell_command_rust)

# ====== process policy & elf parser ======

hello_elf = custom_target(
    'hello_elf',
    input: files('kernel/process/elf/fixture/hello.rs'),
    output: 'hello.elf',
    depfile: 'hello.d',
    depend_files: files('kernel/process/elf/fixture/link.ld'),
    build_by_default: true,
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=bin',
        '--target', 'x86_64-unknown-none', '-C', 'panic=abort', '-C', 'opt-level=s',
        '-C', 'relocation-model=static',
        '-C', 'link-arg=-T' + meson.current_source_dir() / 'kernel/process/elf/fixture/link.ld',
        '-C', 'link-arg=-zmax-page-size=4096', '-C', 'link-arg=--build-id=none',
        '--emit=link=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

elf_parser_rust = executable(
    'elf_parser_rust',
    'kernel/process/elf/tests.rs',
    extra_files: files(repo / 'kernel/process/rust/elf/parser.rs'),
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('elf_parser_rust', elf_parser_rust, depends: hello_elf, env: {'VOIDOS_ELF_FIXTURE': hello_elf.full_path()}, timeout: 120)

process_policy_rust = executable(
    'process_policy_rust',
    repo / 'kernel/process/rust/lib.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('process_policy_rust', process_policy_rust, timeout: 120)

process_ipc_obj = custom_target(
    'process_ipc_obj',
    input: files(repo / 'kernel/process/rust/ipc/channel.rs'),
    output: 'process_ipc.obj',
    depfile: 'process_ipc.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

process_table_host = executable(
    'process_table_host',
    'kernel/process/table_test.c',
    repo / 'kernel/process/table.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    process_ipc_obj,
    include_directories: inc,
)
test('process_table_host', process_table_host, env: runtime)

process_vma_host = executable(
    'process_vma_host',
    'kernel/process/vma_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/process/vma.c',
    repo / 'lib/memory/address_ranges.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    include_directories: inc,
)
test('process_vma_host', process_vma_host, env: runtime)

process_futex_host = executable(
    'process_futex_host',
    'kernel/process/futex_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/process/futex.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    include_directories: inc,
)
test('process_futex_host', process_futex_host, env: runtime)

process_pipe_host = executable(
    'process_pipe_host',
    'kernel/process/pipe_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/process/pipe.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    include_directories: inc,
)
test('process_pipe_host', process_pipe_host, env: runtime)

# ====== x86 descriptors & watchdog/log integration ======

user_protection_rust = executable(
    'user_protection_rust',
    repo / 'arch/x86/kernel/descriptors/rust/protection/policy.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('user_protection_rust', user_protection_rust)

watchdog_integration = executable(
    'watchdog_integration',
    'arch/x86/kernel/timer/hpet/watchdog/integration_test.c',
    repo / 'arch/x86/kernel/timer/hpet/watchdog/integration/kernel.c',
    include_directories: inc,
    c_args: ['-DKERNEL_USER_PROCESS', '-DKERNEL_PS2_INPUT'],
)
test('watchdog_integration', watchdog_integration, env: runtime)

log_boundary = executable(
    'log_boundary',
    repo / 'kernel/diagnostics/log.c',
    'kernel/diagnostics/log_test.c',
    include_directories: inc,
    c_args: ['-DKERNEL_PS2_INPUT'],
)
test('log_boundary', log_boundary, env: runtime)

# ====== physical allocator ======

physical_placement_obj = custom_target(
    'physical_placement_obj',
    input: files(repo / 'kernel/mm/physical/rust/alignment/placement.rs'),
    output: 'physical_placement.obj',
    depfile: 'physical_placement.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

mm_regions_obj = custom_target(
    'mm_regions_obj',
    input: files(repo / 'kernel/mm/rust/regions/validation.rs'),
    output: 'mm_regions.obj',
    depfile: 'mm_regions.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

physical_allocator_host = executable(
    'physical_allocator_host',
    'kernel/mm/physical/allocator_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/mm/physical/allocator.c',
    repo / 'kernel/mm/physical/allocation/guard.c',
    repo / 'kernel/mm/physical/allocation/state.c',
    repo / 'kernel/mm/physical/allocation/queries.c',
    repo / 'kernel/mm/inventory.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    physical_placement_obj,
    mm_regions_obj,
    include_directories: inc,
    c_args: ['-DVOIDOS_HOST_MAIN'],
)
test('physical_allocator_host', physical_allocator_host, env: runtime)

# ====== kernel heap ======

heap_host = executable(
    'heap_host',
    'kernel/mm/heap/heap_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    include_directories: inc,
)
test('heap_host', heap_host, env: runtime, timeout: 120)

# ====== storage block cache ======

block_cache_host = executable(
    'block_cache_host',
    'kernel/storage/cache_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/storage/cache.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    include_directories: inc,
)
test('block_cache_host', block_cache_host, env: runtime)

virtio_blk_protocol_rust = executable(
    'virtio_blk_protocol_rust',
    repo / 'kernel/drivers/storage/virtio_blk/rust/protocol.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('virtio_blk_protocol_rust', virtio_blk_protocol_rust)

ahci_protocol_rust = executable(
    'ahci_protocol_rust',
    repo / 'kernel/drivers/storage/ahci/rust/protocol.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('ahci_protocol_rust', ahci_protocol_rust)

xhci_host = executable(
    'xhci_host',
    repo / 'kernel/drivers/usb/xhci/xhci.c',
    repo / 'kernel/drivers/usb/xhci/msc.c',
    repo / 'kernel/drivers/usb/xhci/hub.c',
    'kernel/drivers/usb/xhci/xhci_test.c',
    include_directories: inc,
)
test('xhci_host', xhci_host, env: runtime)

# ====== lib/security (void_security) ======

void_security_rlib = custom_target(
    'void_security_rlib',
    input: files(repo / 'lib/security/rust/lib.rs'),
    output: 'libvoid_security_nostd.rlib',
    depfile: 'void_security.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=rlib',
        '--crate-name', 'void_security',
        '-C', 'panic=abort', '-C', 'opt-level=2', '-C', 'overflow-checks=yes',
        '--emit=link=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

void_security_test_lib = static_library(
    'void_security',
    repo / 'lib/security/rust/lib.rs',
    rust_abi: 'rust',
    rust_args: ['--cfg', 'security_test_hooks', '-C', 'opt-level=2', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)

foreach sec_test : [
    ['security_bounds_rust',  'lib/security/bounds/rust/bounds_test.rs'],
    ['security_entropy_rust', 'lib/security/entropy/rust/health_test.rs'],
    ['security_memory_rust',  'lib/security/memory/rust/memory_test.rs'],
    ['security_sha256_rust',  'lib/security/hash/sha256/rust/sha256_test.rs'],
    ['security_hmac_rust',    'lib/security/mac/hmac/rust/hmac_test.rs'],
    ['security_drbg_rust',    'lib/security/random/drbg/rust/drbg_test.rs'],
    ['security_crc32_rust',   'lib/security/crc32_test.rs'],
]
    sec_exe = executable(
        sec_test[0],
        sec_test[1],
        link_with: void_security_test_lib,
        rust_args: ['--test', '-C', 'overflow-checks=yes'],
        override_options: ['b_sanitize=none'],
    )
    test(sec_test[0], sec_exe)
endforeach

# ====== VFS & FAT filesystem ======

vfs_fat_rust = executable(
    'vfs_fat_rust',
    repo / 'kernel/vfs/rust/fat.rs',
    link_with: void_security_test_lib,
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('vfs_fat_rust', vfs_fat_rust)

vfs_fat_obj = custom_target(
    'vfs_fat_obj',
    input: [files(repo / 'kernel/vfs/rust/fat.rs'), void_security_rlib],
    output: 'vfs_fat.obj',
    depfile: 'vfs_fat.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '--crate-name', 'vfs_fat',
        '--extern', 'void_security=@INPUT1@',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT0@',
    ],
)

vfs_fat_host = executable(
    'vfs_fat_host',
    'kernel/vfs/vfs_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/vfs/vfs.c',
    repo / 'kernel/vfs/write.c',
    repo / 'kernel/vfs/dir.c',
    repo / 'kernel/vfs/fd.c',
    repo / 'kernel/storage/cache.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    vfs_fat_obj,
    include_directories: inc,
)
test('vfs_fat_host', vfs_fat_host, env: runtime)

# ====== userspace libvoid ======

libvoid_rust = executable(
    'libvoid_rust',
    repo / 'userspace/lib/libvoid.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('libvoid_rust', libvoid_rust)

# ====== security entropy & CSPRNG ======

security_csprng_rust = executable(
    'security_csprng_rust',
    repo / 'kernel/security/rust/csprng.rs',
    link_with: void_security_test_lib,
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('security_csprng_rust', security_csprng_rust)

security_csprng_lib = custom_target(
    'security_csprng_lib',
    input: [files(repo / 'kernel/security/rust/csprng.rs'), void_security_rlib],
    output: 'security_csprng.lib',
    depfile: 'security_csprng.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=staticlib',
        '--crate-name', 'security_csprng',
        '--extern', 'void_security=@INPUT1@',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '-C', 'lto=fat', '-C', 'codegen-units=1',
        '--emit=link=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT0@',
    ],
)

security_canary_host_lib = static_library(
    'security_canary_host_lib',
    repo / 'kernel/security/canary.c',
    include_directories: inc,
    c_args: [
        '/D__security_cookie=ksec_test_cookie',
        '/D__security_cookie_complement=ksec_test_cookie_comp',
        '/D__security_check_cookie=ksec_test_check_cookie',
        '/D__report_gsfailure=ksec_test_report_gsfailure',
        '/D__report_rangecheckfailure=ksec_test_report_range',
        '/D__GSHandlerCheck=ksec_test_gs_handler',
    ],
)

security_random_host = executable(
    'security_random_host',
    'kernel/security/random_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/security/random.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    security_csprng_lib,
    link_with: security_canary_host_lib,
    include_directories: inc,
)
test('security_random_host', security_random_host, env: runtime)

# ====== gui subsystem ======

gui_host = executable(
    'gui_host',
    'kernel/gui/gui_test.c',
    repo / 'kernel/gui/gui.c',
    repo / 'kernel/process/table.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    process_ipc_obj,
    include_directories: inc,
)
test('gui_host', gui_host, env: runtime)

pointer_sensitivity = executable(
    'pointer_sensitivity',
    'kernel/console/video/pointer/sensitivity_test.c',
    include_directories: inc,
)
test('pointer_sensitivity', pointer_sensitivity, env: runtime)

libui_rust = executable(
    'libui_rust',
    repo / 'userspace/gui/libui/lib.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('libui_rust', libui_rust)

# ====== networking drivers ======

virtio_net_host = executable(
    'virtio_net_host',
    repo / 'kernel/drivers/net/virtio_net/virtio_net.c',
    'kernel/drivers/net/virtio_net_test.c',
    include_directories: inc,
)
test('virtio_net_host', virtio_net_host, env: runtime)

net_protocol_rust = executable(
    'net_protocol_rust',
    repo / 'kernel/net/rust/protocol.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('net_protocol_rust', net_protocol_rust)

net_protocol_obj = custom_target(
    'net_protocol_obj',
    input: files(repo / 'kernel/net/rust/protocol.rs'),
    output: 'net_protocol.obj',
    depfile: 'net_protocol.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '--crate-name', 'net_protocol',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

net_host = executable(
    'net_host',
    'kernel/net/net_test.c',
    'kernel/mm/physical/synchronization/backend.c',
    repo / 'kernel/net/net.c',
    repo / 'kernel/net/tcp.c',
    repo / 'kernel/net/tcp_api.c',
    repo / 'kernel/mm/heap/heap.c',
    repo / 'kernel/mm/heap/core/fill.c',
    repo / 'kernel/mm/heap/core/guard.c',
    repo / 'kernel/mm/heap/core/release.c',
    repo / 'kernel/mm/heap/core/reserve.c',
    repo / 'kernel/mm/heap/core/state.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    net_protocol_obj,
    include_directories: inc,
)
test('net_host', net_host, env: runtime)

e1000_host = executable(
    'e1000_host',
    repo / 'kernel/drivers/net/e1000/e1000.c',
    'kernel/drivers/net/e1000/e1000_test.c',
    include_directories: inc,
)
test('e1000_host', e1000_host, env: runtime)

vtd_manager_host = executable(
    'vtd_manager_host',
    repo / 'arch/x86/kernel/drivers/memory/iommu/intel/manager/core.c',
    'arch/x86/kernel/drivers/memory/iommu/vtd_manager_test.c',
    include_directories: inc,
)
test('vtd_manager_host', vtd_manager_host, env: runtime)

# ====== NVMe storage driver ======

nvme_host = executable(
    'nvme_host',
    repo / 'kernel/drivers/storage/nvme/nvme.c',
    'kernel/drivers/storage/nvme_test.c',
    include_directories: inc,
)
test('nvme_host', nvme_host, env: runtime)

# ====== lib/ shared libraries (containers, geometry, memory, firmware) ======

shm_ring_host = executable(
    'shm_ring_host',
    'lib/containers/shm_ring_test.c',
    include_directories: inc,
)
test('shm_ring_host', shm_ring_host, env: runtime)

lib_containers_host = executable(
    'lib_containers_host',
    'lib/containers/containers_test.c',
    repo / 'lib/containers/bitmap.c',
    repo / 'lib/containers/ring.c',
    include_directories: inc,
)
test('lib_containers_host', lib_containers_host, env: runtime)

lib_geometry_host = executable(
    'lib_geometry_host',
    'lib/geometry/geometry_test.c',
    repo / 'lib/geometry/rect.c',
    repo / 'lib/geometry/damage.c',
    include_directories: inc,
)
test('lib_geometry_host', lib_geometry_host, env: runtime)

lib_memory_ranges_host = executable(
    'lib_memory_ranges_host',
    'lib/memory/address_ranges_test.c',
    repo / 'lib/memory/address_ranges.c',
    include_directories: inc,
)
test('lib_memory_ranges_host', lib_memory_ranges_host, env: runtime)

lib_memory_capacity_rust = executable(
    'lib_memory_capacity_rust',
    'lib/memory/rust/capacity/buffer_capacity_test.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('lib_memory_capacity_rust', lib_memory_capacity_rust)

lib_firmware_rsdp_rust = executable(
    'lib_firmware_rsdp_rust',
    'arch/x86/boot/uefi/acpi/rust/rsdp/validation_test.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('lib_firmware_rsdp_rust', lib_firmware_rsdp_rust)

userspace_libc_malloc_host = executable(
    'userspace_libc_malloc_host',
    'userspace/libc/malloc_test.c',
    repo / 'userspace/libc/core/malloc.c',
    c_args: ['/DVOIDC_HOST_TEST'],
    include_directories: inc,
)
test('userspace_libc_malloc_host', userspace_libc_malloc_host, env: runtime)

userspace_libc_stdio_host = executable(
    'userspace_libc_stdio_host',
    'userspace/libc/stdio_test.c',
    repo / 'userspace/libc/core/stdio.c',
    c_args: ['/DVOIDC_HOST_TEST'],
    include_directories: inc,
)
test('userspace_libc_stdio_host', userspace_libc_stdio_host, env: runtime)

userspace_libc_string_host = executable(
    'userspace_libc_string_host',
    'userspace/libc/string_test.c',
    repo / 'userspace/libc/core/string.c',
    c_args: ['/DVOIDC_HOST_TEST'],
    include_directories: inc,
)
test('userspace_libc_string_host', userspace_libc_string_host, env: runtime)

userspace_libc_gui_host = executable(
    'userspace_libc_gui_host',
    'userspace/libc/gui_test.cpp',
    repo / 'userspace/libc/gui/gui.cpp',
    include_directories: inc,
)
test('userspace_libc_gui_host', userspace_libc_gui_host, env: runtime)

# ====== integrity (boot check + background monitor + Rust security policy) ======

integrity_policy_rust = executable(
    'integrity_policy_rust',
    repo / 'integrity/security/rust/policy.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('integrity_policy_rust', integrity_policy_rust)

integrity_policy_obj = custom_target(
    'integrity_policy_obj',
    input: files(repo / 'integrity/security/rust/policy.rs'),
    output: 'integrity_policy.obj',
    depfile: 'integrity_policy.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

integrity_host = executable(
    'integrity_host',
    repo / 'integrity/integrity.c',
    repo / 'kernel/sync/lock.c',
    repo / 'kernel/sync/acquire.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    integrity_policy_obj,
    'integrity/integrity_test.c',
    include_directories: inc,
)
test('integrity_host', integrity_host, env: runtime)

# ====== x86 startup batch ======

startup_batch_host = executable(
    'startup_batch_host',
    'arch/x86/kernel/startup/batch_test.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    include_directories: inc,
)
test('startup_batch_host', startup_batch_host, env: runtime)

# ====== manager/lifecycle (boot/shutdown weight-subweight planner) ======

lifecycle_planner_rust = executable(
    'lifecycle_planner_rust',
    repo / 'manager/lifecycle/security/rust/planner.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('lifecycle_planner_rust', lifecycle_planner_rust)

lifecycle_planner_obj = custom_target(
    'lifecycle_planner_obj',
    input: files(repo / 'manager/lifecycle/security/rust/planner.rs'),
    output: 'lifecycle_planner.obj',
    depfile: 'lifecycle_planner.d',
    command: [
        rustc, '--edition=2024', '-D', 'warnings', '--crate-type=lib',
        '-C', 'panic=abort', '-C', 'opt-level=2',
        '--emit=obj=@OUTPUT@,dep-info=@DEPFILE@', '@INPUT@',
    ],
)

lifecycle_host = executable(
    'lifecycle_host',
    repo / 'manager/lifecycle/lifecycle.c',
    repo / 'manager/lifecycle/exec.c',
    repo / 'kernel/time/clock.c',
    sync_atomics_obj,
    lifecycle_planner_obj,
    'manager/lifecycle/lifecycle_test.c',
    include_directories: inc,
)
test('lifecycle_host', lifecycle_host, env: runtime)
test('lifecycle_rollback', lifecycle_host, args: ['rollback'], env: runtime)
test('lifecycle_shutdown', lifecycle_host, args: ['shutdown'], env: runtime)
foreach scenario : ['seal', 'parent', 'reentry', 'registry', 'dag', 'oom', 'dynamic', 'degraded', 'recovery', 'parallel', 'parallel_rollback',
                    'deferred', 'deferred_parallel', 'batch_partial', 'batch_stop_failure', 'batch_incomplete', 'batch_slot']
    test('lifecycle_' + scenario, lifecycle_host, args: [scenario], env: runtime)
endforeach

userspace_libc_stl_host = executable(
    'userspace_libc_stl_host',
    'userspace/libc/stl_test.cpp',
    include_directories: inc,
    cpp_args: ['/std:c++17'],
)
test('userspace_libc_stl_host', userspace_libc_stl_host, env: runtime)

userspace_libc_unwind_host = executable(
    'userspace_libc_unwind_host',
    'userspace/libc/unwind_test.cpp',
    repo / 'userspace/libc/cxx/unwind_dwarf.cpp',
    include_directories: inc,
    cpp_args: ['/std:c++17', '-DVOIDC_UNWIND_HOST_TEST=1'],
)
test('userspace_libc_unwind_host', userspace_libc_unwind_host, env: runtime)

userspace_libc_math_host = executable(
    'userspace_libc_math_host',
    'userspace/libc/math_test.c',
    repo / 'userspace/libc/core/math.c',
    include_directories: inc,
    c_args: ['-DVOIDC_MATH_HOST_TEST=1'],
)
test('userspace_libc_math_host', userspace_libc_math_host, env: runtime)

bridge_protocol_rust = executable(
    'bridge_protocol_rust',
    repo / 'bridge/api/rust/src/lib.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('bridge_protocol_rust', bridge_protocol_rust)

uefi_boot_verify_rust = executable(
    'uefi_boot_verify_rust',
    repo / 'arch/x86/boot/uefi/storage/rust/boot_verify.rs',
    rust_args: ['--test', '-C', 'overflow-checks=yes'],
    override_options: ['b_sanitize=none'],
)
test('uefi_boot_verify_rust', uefi_boot_verify_rust)
