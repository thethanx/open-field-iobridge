/* H1 probe pack: call-patch entry and stock call trampoline.
 *
 * The loader writes a call to op1f_h1probe_entry at the candidate site in
 * place of the stock call (profile.json, form "call"): 0x8d4e4a00, the call
 * of the USB host audio receive handler 0x11a0276c. At that point R0 is the
 * host context, R1 the received PCM packet buffer, R2 the byte length and
 * RETS the caller's return address.
 *
 * Entry:
 *   1. Save R2, R1, R0, RETS in four words on the stack. R0 points at them
 *      (saved[0] = RETS, saved[1] = R0, saved[2] = R1, saved[3] = R2).
 *   2. Reserve 12 bytes of argument space and call op1f_h1probe_candidate
 *      (C++: copies R0, R1, R2 and the return address into the fixed probe
 *      ring, and treats R1 as the buffer and R2 as its byte length; no
 *      logging, locks or allocation).
 *   3. Restore R0, R1, R2 and RETS, then call the stock callee through
 *      the h1probe_stock macro in h1probe_os.inc with the same arguments.
 *   4. Restore RETS and return the stock callee's answer in R0.
 *
 * Callee-saved registers are kept by the C++ compiler. Call-clobbered
 * registers may change, as they may across the stock call itself.
 */
.text
.align 2
.include "h1probe_os.inc"

.global op1f_h1probe_entry
.type op1f_h1probe_entry, STT_FUNC
op1f_h1probe_entry:
    [--SP] = R2;
    [--SP] = R1;
    [--SP] = R0;
    [--SP] = RETS;
    R0 = SP;                            /* saved[0] = RETS, [1] = R0, [2] = R1, [3] = R2 */
    SP += -12;                          /* argument space for the C++ call */
    CALL op1f_h1probe_candidate;
    SP += 12;
    RETS = [SP++];
    R0 = [SP++];
    R1 = [SP++];
    R2 = [SP++];
    [--SP] = RETS;                      /* keep the caller's return address over the stock call */
    SP += -12;
    h1probe_stock                       /* P1 = stock callee 0x11a0276c (h1probe_os.inc) */
    CALL (P1);                          /* stock callee; its answer stays in R0 */
    SP += 12;
    RETS = [SP++];
    RTS;
.size op1f_h1probe_entry, .-op1f_h1probe_entry
