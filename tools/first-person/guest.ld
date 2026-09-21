ENTRY(fp_input)
SECTIONS
{
    . = GUEST_BASE;
    .fp_api : { *(.fp_api) }
    . = GUEST_BASE + 0x200;
    .text : { *(.text*) }
    .rodata : { *(.rodata*) }
    .data : { *(.data*) }
    .bss : { *(.bss*) *(COMMON) }
    /DISCARD/ : { *(.comment) *(.pdr) *(.MIPS.abiflags) *(.reginfo) *(.mdebug*) }
    ASSERT(. <= GUEST_BASE + 0x3C00, "first-person payload exceeds reserved code space")
}
