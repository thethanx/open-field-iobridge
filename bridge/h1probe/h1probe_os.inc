/* H1 probe: target of the stock call at the candidate site (0x8d4e4a00).
 * OS 1.7.3+0 stock callee 0x11a0276c: the USB host audio receive handler
 * (called from the smxUSBH audio class driver event-1 path).
 * The wrapper passes R0, R1 and R2 to this function unchanged.
 * Use a macro with literals: bfin-elf-as encodes "P1.H = symbol" as 0. */
.macro h1probe_stock
    P1.H = 0x11a0
    P1.L = 0x276c
.endm
