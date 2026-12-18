; ARM-only state, for arm/exec.s
alignb 16
xsave: resq 20                   ; x19-x30, sp, spsel, sp_el0, sp_el1, daif
cpup: resq 1                     ; EFI_CPU_ARCH_PROTOCOL, or 0: then our own vector table
xtimer: resq 1                   ; periodic event checking the deadline and Ctrl+Q
ovbar: resq 1
curel: resq 1
xinit_done: resq 1
