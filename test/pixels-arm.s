// Fills a green rectangle through the firmware's graphics protocol: the ARM suite's 'pixels' test.
  sub sp, sp, #64
  stp x29, x30, [sp, #48]
  ldr x9, [x1, #0x60]           // BootServices
  adr x0, guid
  mov x1, #0
  add x2, sp, #32
  ldr x16, [x9, #0x140]         // LocateProtocol(GOP)
  blr x16
  cbnz x0, out
  ldr x0, [sp, #32]
  adr x1, color
  mov x2, #0                    // EfiBltVideoFill
  mov x3, #0
  mov x4, #0
  mov x5, #100
  mov x6, #100
  mov x7, #200                  // width
  mov x8, #120
  str x8, [sp]                  // height, on the stack
  str xzr, [sp, #8]             // delta
  ldr x16, [x0, #0x10]          // Blt
  blr x16
  cbnz x0, out
  mov x0, #0x600d
out:
  ldp x29, x30, [sp, #48]
  add sp, sp, #64
  ret
  .balign 4
guid: .word 0x9042a9de
  .hword 0x23dc, 0x4a38
  .byte 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a
color: .byte 0x40, 0xc0, 0x40, 0
