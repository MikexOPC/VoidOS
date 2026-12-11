ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
    dynamic PT_DYNAMIC FLAGS(6);
    tls PT_TLS FLAGS(4);
}

SECTIONS
{
    . = 0x1000;
    .text : ALIGN(4096) { *(.text._start) *(.text .text.*) } :text
    . = ALIGN(4096);
    .rodata : ALIGN(4096) { *(.rodata .rodata.*) } :rodata
    .rela.dyn : { *(.rela.dyn) } :rodata
    .dynsym : { *(.dynsym) } :rodata
    .dynstr : { *(.dynstr) } :rodata
    .hash : { *(.hash) } :rodata
    .gnu.hash : { *(.gnu.hash) } :rodata
    .eh_frame_hdr : { *(.eh_frame_hdr) } :rodata
    .eh_frame : {
        PROVIDE_HIDDEN(__eh_frame_start = .);
        KEEP(*(.eh_frame))
        PROVIDE_HIDDEN(__eh_frame_end = .);
    } :rodata
    .gcc_except_table : { *(.gcc_except_table .gcc_except_table.*) } :rodata
    . = ALIGN(4096);
    .data : ALIGN(4096) {
        *(.got .got.* .got.plt)
        *(.data.rel.ro .data.rel.ro.*)
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE_HIDDEN(__init_array_end = .);
        *(.data .data.*)
    } :data
    .tdata : ALIGN(16) {
        PROVIDE_HIDDEN(__tdata_start = .);
        *(.tdata .tdata.*)
        PROVIDE_HIDDEN(__tdata_end = .);
    } :data :tls
    .tbss : ALIGN(16) {
        PROVIDE_HIDDEN(__tbss_start = .);
        *(.tbss .tbss.*)
        *(.tcommon)
        PROVIDE_HIDDEN(__tbss_end = .);
    } :data :tls
    .dynamic : { *(.dynamic) } :data :dynamic
    .bss : { *(.bss .bss.*) } :data
    /DISCARD/ : { *(.comment) *(.note*) *(.interp) }
}
