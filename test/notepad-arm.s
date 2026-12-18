// The letter-writing app of test/notepad.asm, for AArch64: services through the table in x4.
start:
  stp x29, x30, [sp, #-32]!
  stp x19, x20, [sp, #16]
  mov x19, x4
  adr x0, name
  adr x1, text
  mov x2, #4000
  ldr x16, [x19, #0x10]         // reopen the last letter
  blr x16
  cmp x0, #0
  csel x20, x0, xzr, ge         // length
draw:
  ldr x16, [x19, #0x30]
  blr x16
  adr x0, title
  ldr x16, [x19]
  blr x16
  adr x0, text
  strb wzr, [x0, x20]
  ldr x16, [x19]
  blr x16
key:
  mov x0, #-1
  ldr x16, [x19, #8]
  blr x16
  cmp w0, #19                   // Ctrl+S
  b.eq save
  cmp w0, #24                   // Ctrl+X
  b.eq quit
  cmp w0, #8
  b.eq bs
  cmp w0, #13
  b.ne ch
  mov w0, #10
ch:
  cmp w0, #10
  b.eq put
  cmp w0, #' '
  b.lo key
  cmp w0, #126
  b.hi key
put:
  cmp x20, #4000
  b.hs key
  adr x1, text
  strb w0, [x1, x20]
  add x20, x20, #1
  adr x1, one
  strb w0, [x1]
  mov x0, x1
  ldr x16, [x19]
  blr x16
  b key
bs:
  cbz x20, key
  sub x20, x20, #1
  b draw
save:
  adr x0, name
  adr x1, text
  mov x2, x20
  ldr x16, [x19, #0x18]
  blr x16
  adr x1, saved
  adr x2, failed
  cmp x0, #0
  csel x0, x1, x2, eq
  ldr x16, [x19]
  blr x16
  b key
quit:
  ldr x16, [x19, #0x30]
  blr x16
  mov x0, x20
  ldp x19, x20, [sp, #16]
  ldp x29, x30, [sp], #32
  ret
name: .asciz "letter.txt"
title: .asciz "LETTER   Ctrl+S save   Ctrl+X quit\n\n"
saved: .asciz " [saved]"
failed: .asciz " [NOT SAVED]"
one: .byte 0, 0
text: .space 4008
.balign 4
