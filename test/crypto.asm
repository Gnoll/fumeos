; A hand-made Linux ELF wrapping src/crypto.inc, so the primitives can be tested alone.
; stdin: records of 1024 bytes: op, n32, then fixed fields. stdout: 64 bytes each.
bits 64
default rel
org 0x400000
%ifdef ARM
  %define SYS_READ 63
  %define SYS_WRITE 64
  %define SYS_EXIT 93
  %define MACHINE 183
%else
  %define SYS_READ 0
  %define SYS_WRITE 1
  %define SYS_EXIT 60
  %define MACHINE 62
%endif
  db 0x7F,'ELF',2,1,1,0
  dq 0
  dw 2,MACHINE
  dd 1
  dq start,64,0
  dd 0
  dw 64,56,1,0,0,0
  dd 1,7
  dq 0,0x400000,0x400000,fsize,0x40000,0x1000
%macro bad 0
  mov qword [out],-1
%endmacro
start:
%ifdef ARM
  armenter 0
%endif
.next:
  lea rsi,[in]
  mov edx,1024
.rd:
  mov eax,SYS_READ
  xor edi,edi
  syscall
  test eax,eax
  jz .exit
  js .exit
  add rsi,rax
  sub edx,eax
  jnz .rd
  lea rdi,[out]
  xor eax,eax
  mov ecx,8
  rep stosq
  mov eax,[in]
  mov ecx,[in+4]
  lea rsi,[in+256]
  lea rdi,[out]
  cmp eax,1
  je .s256
  cmp eax,2
  je .s384
  cmp eax,3
  je .x
  cmp eax,4
  je .e
  cmp eax,5
  je .a
  cmp eax,6
  je .l
.exit:
  mov eax,SYS_EXIT
  xor edi,edi
  syscall
.s256:
  call sha256
  jmp .wr
.s384:
  call sha384
  jmp .wr
.x:
  lea rsi,[in+8]
  lea rdx,[in+40]
  call x25519
  jmp .wr
.e:                             ; +8 curve, +12 siglen, +16 hash(48), +64 xy(96), +256 sig
  lea rsi,[in+16]
  mov eax,[in+8]
  lea rdi,[in+64]
  lea rdx,[in+256]
  mov r8d,[in+12]
  call ecdsa
  setc [out]
  jmp .wr
.a:                             ; +8 key, +40 nonce, +52 aad(5), +256 data: out = tag, 48 bytes of ct
  lea r8,[in+8]
  lea r9,[in+40]
  call cxor
  lea rsi,[in+256]
  mov ecx,[in+4]
  lea rdi,[in+52]
  call atag
  lea rdi,[out]
  lea rsi,[po_tag]
  mov ecx,2
  rep movsq
  lea rsi,[in+256]
  mov ecx,6
  rep movsq
  jmp .wr
.l:                             ; +8 secret, +40 context(32): label "key"
  lea r8,[in+8]
  lea rdx,[in+40]
  mov r9d,32
  lea rsi,[lab]
  mov ecx,32
  call label
.wr:
  mov eax,SYS_WRITE
  mov edi,1
  lea rsi,[out]
  mov edx,64
  syscall
  jmp .next
lab: db 'key',0
%include "crypto.inc"
align 16, db 0
fsize equ $-$$
absolute $
in: resb 1024
out: resb 64
alignb 16
sstk: resb 65536
sstktop:
%include "crypto_bss.inc"
