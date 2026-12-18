; What programs may and may not do. rcx=image rdx=system table r8=output r9=size r10=services
;;; overrun
  ; a back buffer that is drawn past its end, as in the crash this was written for
  push rbx
  sub rsp,48
  mov rbx,[rdx+96]
  mov ecx,2
  mov edx,0x10000
  lea r8,[rsp+40]
  call [rbx+64]
  mov rdi,[rsp+40]
  mov rax,0x0002020800020208
  mov rcx,-1
  rep stosq
;;; firmware
  mov rax,[rdx+96]
  mov qword [rax+64],0
  ret
;;; null
  xor eax,eax
  mov [rax],eax
  ret
;;; secret
  sub r8,0x3000                 ; fumeos's own data, below the output buffer
  mov rax,[r8]
  ret
;;; wild
  mov eax,0x100000
  jmp rax
;;; badstack
  xor esp,esp
  push rax
;;; deep
l: push rax
  jmp l
;;; cli
  cli
  ret
;;; int3
  int3
;;; heap
  push rbx
  push rdi
  sub rsp,40
  mov rbx,[rdx+96]
  mov ecx,2
  mov edx,5000000
  lea r8,[rsp+32]
  call [rbx+64]
  test rax,rax
  jnz .r
  mov rdi,[rsp+32]
  mov ecx,5000000
  mov al,0x5A
  rep stosb
  mov rcx,[rsp+32]
  call [rbx+72]                 ; FreePool checks its own bookkeeping
  test rax,rax
  jnz .r
  mov eax,0x600D
.r:
  add rsp,40
  pop rdi
  pop rbx
  ret
;;; pixels
  push rdi
  sub rsp,48
  mov rax,[rdx+96]
  lea rcx,[gop]
  xor edx,edx
  lea r8,[rsp+40]
  call [rax+320]
  mov rax,[rsp+40]
  mov rax,[rax+24]
  mov rdi,[rax+24]
  mov rcx,[rax+32]
  shr rcx,2
  mov eax,0x00FF8000
  rep stosd
  mov eax,0x600D
  add rsp,48
  pop rdi
  ret
gop: dd 0x9042A9DE
  dw 0x23DC,0x4A38
  db 0x96,0xFB,0x7A,0xDE,0xD0,0x80,0x51,0x6A
;;; timer
  ; the firmware calls back into the program from its timer interrupt, and the callback calls it
  push rbx
  sub rsp,64
  mov rbx,[rdx+96]
  mov [bs],rbx
  mov ecx,0x80000200
  mov edx,8
  lea r8,[tick]
  xor r9d,r9d
  lea rax,[ev]
  mov [rsp+32],rax
  call [rbx+80]
  mov rcx,[ev]
  mov edx,1
  mov r8d,100000
  call [rbx+88]
.w:
  cmp dword [n],20
  jb .w
  mov rcx,[ev]
  call [rbx+112]
  mov eax,0x600D
  add rsp,64
  pop rbx
  ret
tick:
  sub rsp,40
  inc dword [n]
  mov rax,[bs]
  mov ecx,10
  call [rax+248]
  add rsp,40
  ret
bs: dq 0
ev: dq 0
n: dd 0
;;; ports
  mov al,0
  out 0x70,al
  in al,0x71                    ; the clock's seconds
  mov eax,0x600D
  ret
