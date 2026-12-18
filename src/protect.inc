; ---- the core: programs run in ring 3 under their own page tables ----
; Two address spaces, both identity mapped:
;   kroot  the firmware's own map, except that the arena cannot be executed
;   uroot  what a program sees: its arena, stack, output buffer and the screen are writable, other
;          RAM is read-only, fumeos itself and device registers are out of reach; only the arena runs
; Calling the firmware, or returning from it, therefore faults on the instruction fetch, and the
; page fault handler is the gate: it checks the target, swaps the map and the privilege level.
; Nothing needs wrapping, and firmware callbacks into a program come out right as well.
ADDRM equ 0x000FFFFFFFFFF000
NX    equ 1<<63
U_RO  equ NX|5
U_RW  equ NX|7
U_RWX equ 7
K_RWX equ 3

talloc:                         ; -> rax = zeroed page table, CF when out of them
  push rdi
  push rcx
  mov rdi,[ptnext]
  cmp rdi,[ptend]
  jae .no
  add qword [ptnext],4096
  push rdi
  xor eax,eax
  mov ecx,512
  rep stosq
  pop rax
  clc
  jmp .r
.no:
  mov byte [pgfail],1
  stc
.r:
  pop rcx
  pop rdi
  ret

pte_for:                        ; rsi = address, rdx = root, ecx = 30, 21 or 12 -> rax = entry, CF
  push rcx
  push r8
  push r9
  push r10
  push r11
  push r12
  mov r11d,ecx
  mov r8,rdx
  mov r9d,39
.l:
  mov r10,rsi
  mov ecx,r9d
  shr r10,cl
  and r10d,511
  lea r12,[r8+r10*8]
  cmp r9d,r11d
  je .ok
  mov r10,[r12]
  test r10b,1
  jz .new
  cmp r9d,39
  je .ptr
  test r10b,0x80
  jnz .split
.ptr:
  mov r8,ADDRM
  and r8,r10
  cmp r8,[ptpool]
  jb .clone
  cmp r8,[ptend]
  jb .down
.clone:                         ; the firmware's table: work on a copy
  call talloc
  jc .r
  push rsi
  push rdi
  mov rsi,r8
  mov rdi,rax
  mov ecx,512
  rep movsq
  pop rdi
  pop rsi
  mov r8,rax
  mov rax,~ADDRM
  and r10,rax
  or r10,r8
  mov [r12],r10
  jmp .down
.new:
  call talloc
  jc .r
  mov r8,rax
  or rax,7
  mov [r12],rax
  jmp .down
.split:                         ; one large page into 512 smaller ones
  call talloc
  jc .r
  mov r8,rax
  or rax,7
  mov [r12],rax
  lea ecx,[r9-9]
  mov eax,1
  shl rax,cl                    ; the smaller size
  cmp ecx,12
  jne .s2
  btr r10,7                     ; in a 4K entry bit 7 is the PAT bit, which large pages keep in bit 12
  btr r10,12
  jnc .s2
  bts r10,7
.s2:
  xor ecx,ecx
.s3:
  mov [r8+rcx*8],r10
  add r10,rax
  inc ecx
  cmp ecx,512
  jb .s3
.down:
  sub r9d,9
  jmp .l
.ok:
  mov rax,r12
  clc
.r:
  pop r12
  pop r11
  pop r10
  pop r9
  pop r8
  pop rcx
  ret

map_range:                      ; [rsi, rdi) into uroot with flags rdx, replacing what was there
  push rbx
  push r12
  mov r12,rdx
  mov rdx,[uroot]
  and rsi,-4096
  add rdi,4095
  and rdi,-4096
.l:
  cmp rsi,rdi
  jae .r
  mov ecx,30
  cmp byte [has1g],0
  jne .try
.two:
  mov ecx,21
.try:
  mov ebx,1
  shl rbx,cl
  lea rax,[rbx-1]
  test rsi,rax
  jnz .less
  lea rax,[rsi+rbx]
  cmp rax,rdi
  ja .less
  call pte_for
  jc .r
  mov r8,[rax]
  and r8d,0x81
  cmp r8d,1                     ; already split finer
  je .less
  mov r8,rsi
  or r8,r12
  or r8,0x80
  jmp .set
.less:
  cmp ecx,30
  je .two
  mov ecx,12
  mov ebx,4096
  call pte_for
  jc .r
  mov r8,rsi
  or r8,r12
.set:
  mov [rax],r8
  add rsi,rbx
  jmp .l
.r:
  pop r12
  pop rbx
  ret

mm_get:                         ; refresh the memory map; CF on failure
  mov qword [mmsz],MM_SIZE
  bs GetMemoryMap,@mmsz,@mmap,@mmkey,@mmds,@mmver
  neg rax
  ret

fb_get:                         ; -> rsi, rdi = the framebuffer's range, empty if there is none
  bs LocateProtocol,@g_gop,0,@gop
  xor esi,esi
  xor edi,edi
  test rax,rax
  jnz .r
  mov rax,[gop]
  mov rax,[rax+24]
  mov rsi,[rax+24]
  mov rdi,[rax+32]
  add rdi,rsi
.r: ret

prot_build:                     ; build both maps. Leaves [xprot] 0 if this machine cannot do it.
  push rbx
  push r12
  mov byte [xprot],0
  mov byte [pgfail],0
  mov rax,cr4
  bt eax,12                     ; five-level paging: not handled
  jc .r
  mov eax,0x80000001
  cpuid
  bt edx,20                     ; no-execute
  jnc .r
  bt edx,26
  setc [has1g]
  mov rax,[ptpool]
  mov [ptnext],rax
  call talloc
  mov [uroot],rax
  call talloc
  mov [kroot],rax
  mov rdi,rax
  mov rsi,cr3
  and rsi,-4096
  mov ecx,512
  rep movsq
  call mm_get
  jc .r
  lea rbx,[mmap]
  mov r12,rbx
  add r12,[mmsz]
.d:
  cmp rbx,r12
  jae .dd
  mov eax,[rbx]
  sub eax,11                    ; device registers
  cmp eax,1
  jbe .dn
  mov rsi,[rbx+8]
  mov rdi,[rbx+24]
  shl rdi,12
  add rdi,rsi
  test rsi,rsi
  jnz .dm
  mov esi,4096                  ; leave page 0 out, to catch null pointers
.dm:
  mov rdx,U_RO
  call map_range
.dn:
  add rbx,[mmds]
  jmp .d
.dd:
  call fb_get
  mov rdx,U_RW
  call map_range
  lea rsi,[image]
  lea rdi,[rsi+image_size]
  mov edx,K_RWX
  call map_range
  mov rsi,[REQ]
  lea rdi,[rsi+BIG_SIZE]
  mov edx,K_RWX
  call map_range
  mov rsi,[pstk]
  lea rdi,[rsi+PSTK_SIZE]
  mov rdx,U_RW
  call map_range
  lea rsi,[outbuf]
  lea rdi,[rsi+OUT_SIZE]
  mov rdx,U_RW
  call map_range
  lea rsi,[svct]
  lea rdi,[rsi+4096]
  mov rdx,U_RO
  call map_range
  mov rsi,[ARENA]
  mov rdi,[aend]
  mov edx,U_RWX
  call map_range
  mov rsi,[ARENA]
.k:
  mov rdx,[kroot]
  mov ecx,21
  call pte_for
  jc .r
  mov rdx,NX|0x83
  or rdx,rsi
  mov [rax],rdx
  add rsi,M2
  cmp rsi,[aend]
  jb .k
  cmp byte [pgfail],0
  jne .r
  mov byte [xprot],1
.r:
  pop r12
  pop rbx
  ret

prot_enter:                     ; interrupts off. Own GDT and TSS; the private map if there is one
  sgdt [ogdt]
  str [otr]
  mov [kcs],cs
  mov [kss],ss
  mov [kds],ds
  mov [kes],es
  mov [kfs],fs
  mov [kgs],gs
  lea rdi,[gdt]
  mov rsi,[ogdt+2]
  movzx ecx,word [ogdt]
  inc ecx
  mov eax,1024
  cmp ecx,eax
  cmova ecx,eax
  rep movsb
  lea rax,[gdt]
  sub rdi,rax
  add edi,7
  and edi,-8                    ; our descriptors follow the firmware's
  lea ecx,[rdi+3]
  mov [ucs],ecx
  add ecx,8
  mov [uss],ecx
  add rax,rdi
  mov rdx,0x00AFFB000000FFFF
  mov [rax],rdx
  mov rdx,0x00CFF3000000FFFF
  mov [rax+8],rdx
  lea rcx,[tss]
  mov rdx,rcx
  shr rdx,32
  mov [rax+24],rdx
  mov word [rax+16],TSS_SIZE-1
  mov [rax+18],cx
  shr ecx,16
  mov [rax+20],cl
  mov word [rax+21],0x0089
  mov [rax+23],ch
  lea ecx,[rdi+31]
  mov [ngdt],cx
  lea rax,[gdt]
  mov [ngdt+2],rax
  mov rax,[irqtop]
  mov [tss+4],rax               ; stack for interrupts out of ring 3
  mov rax,[isttop]
  mov [tss+36],rax              ; stack for exceptions, good even when the program's is not
  mov word [tss+102],104        ; port bitmap: all zero, every port allowed
  mov byte [tss+TSS_SIZE-1],0xFF
  lgdt [ngdt]
  lea eax,[rdi+16]
  ltr ax
  lea rdi,[idt]
  xor ecx,ecx
.g:
  mov al,1
  cmp ecx,2
  je .g0
  cmp ecx,32
  jb .g1
.g0:
  xor eax,eax
.g1:
  mov [rdi+4],al
  add rdi,16
  inc ecx
  cmp ecx,256
  jb .g
  or byte [idt+3*16+5],0x60     ; int3 is allowed from ring 3
  mov byte [umode],0
  cmp byte [xprot],0
  je .r
  mov ecx,0xC0000080
  rdmsr
  bts eax,11
  wrmsr
  mov rax,cr3
  mov [ocr3],rax
  mov rax,[kroot]
  mov cr3,rax
.r: ret

prot_leave:                     ; interrupts off, on our own stack: the firmware's world again
  cmp byte [xprot],0
  je .g
  mov rax,[ocr3]
  mov cr3,rax
.g:
  lgdt [ogdt]
  mov ss,[kss]
  mov ds,[kds]
  mov es,[kes]
  mov fs,[kfs]
  mov gs,[kgs]
  movzx eax,word [otr]
  test eax,eax
  jz .r
  cmp ax,[ogdt]                 ; not in the firmware's table: it is ours, from an earlier run
  ja .r
  mov rdx,[ogdt+2]
  and byte [rdx+rax+5],0xFD     ; not busy
  ltr ax
.r: ret

rsp_ok:                         ; CF unless rax is a usable stack pointer
  cmp rax,[pstk]
  jb .a
  cmp rax,[pstktop]
  jbe .ok
.a:
  push rdx
  mov rdx,[ARENA]
  add rdx,1024
  cmp rax,rdx
  pop rdx
  jb .r                         ; CF
  cmp [aend],rax                ; CF if above
.r: ret
.ok:
  clc
  ret

gate_ok:                        ; CF unless rax is somewhere a program may call or return to
  push rcx
  push rdx
  push rsi
  lea rdx,[xreturn]
  cmp rax,rdx
  je .yes
  lea rdx,[svct]
  mov ecx,SVC_COUNT
.s:
  cmp rax,[rdx+rcx*8-8]
  je .yes
  loop .s
  lea rdx,[image]
  mov rcx,rax
  sub rcx,rdx
  cmp rcx,image_size
  jb .no
  call mm_find
  jc .no
  mov ecx,[rdx]
  cmp ecx,5
  ja .no
  mov esi,0b101010              ; code of the loader, boot services and runtime services
  bt esi,ecx
  jc .yes
.no:
  stc
  jmp .r
.yes:
  clc
.r:
  pop rsi
  pop rdx
  pop rcx
  ret

mm_find:                        ; rax = address -> rdx = its descriptor, CF if none. Clobbers rcx rsi
  lea rdx,[mmap]
  mov rsi,rdx
  add rsi,[mmsz]
.l:
  cmp rdx,rsi
  jae .no
  mov rcx,rax
  sub rcx,[rdx+8]
  jb .n
  shr rcx,12
  cmp rcx,[rdx+24]
  jb .yes
.n:
  add rdx,[mmds]
  jmp .l
.no:
  stc
  ret
.yes:
  clc
  ret

grant:                          ; may the program have the page at [xcr2] after all? CF if not
  call fb_get                   ; the screen may have moved with its mode
  mov rax,[xcr2]
  cmp rax,rsi
  jb .mem
  cmp rax,rdi
  jae .mem
  mov rdx,U_RW
  call map_range
  clc
  ret
.mem:
  test byte [xerr],2            ; only writes are worth a second look
  jz .no
  call mm_get
  jc .no
  mov rax,[xcr2]
  call mm_find
  jc .no
  mov ecx,[rdx]                 ; memory it allocated: EfiLoaderCode or EfiLoaderData
  dec ecx
  cmp ecx,1
  ja .no
  mov rdi,[rdx+24]
  shl rdi,12
  add rdi,[rdx+8]
  mov rsi,rax
  and rsi,-4096
  lea rax,[image]               ; ours has the same type and may be in the same run
  lea rdx,[rax+image_size]
  call .clip
  jc .no
  mov rax,[REQ]
  lea rdx,[rax+BIG_SIZE]
  call .clip
  jc .no
  mov rdx,U_RW
  mov rax,[ARENA]
  cmp rsi,rax
  jae .map
  cmp rdi,rax
  jbe .map
  mov rdi,rax                   ; keep the arena executable
.map:
  call map_range
  cmp byte [pgfail],1
  cmc
  ret
.no:
  stc
  ret
.clip:                          ; cut [rsi, rdi) short of [rax, rdx); CF if it starts inside
  cmp rsi,rdx
  jae .c
  cmp rsi,rax
  jae .no
  cmp rdi,rax
  jbe .c
  mov rdi,rax
.c:
  clc
  ret

grant_thunk:                    ; entered from a fault as if the program had called it, in ring 0
  pushfq
  push rax
  push rcx
  push rdx
  push rbx
  push rbp
  push rsi
  push rdi
  push r8
  push r9
  push r10
  push r11
  push r12
  mov rbp,rsp
  sub rsp,512
  and rsp,-16
  fxsave [rsp]
  cld
  call grant
  jc .deny
  fxrstor [rsp]
  mov rsp,rbp
  pop r12
  pop r11
  pop r10
  pop r9
  pop r8
  pop rdi
  pop rsi
  pop rbp
  pop rbx
  pop rdx
  pop rcx
  pop rax
  popfq
  ret                           ; try that instruction again
.deny:
  mov byte [xhow],1
  jmp xabort

; Exceptions and interrupts. On the stack: vector, [error code], rip, cs, rflags, rsp, ss
xtrap:
  cmp dword [rsp],32
  jae .irq
  cmp dword [rsp],2             ; NMI belongs to the firmware
  je .irq
  cmp dword [rsp],14
  jne .fatal
  cmp byte [xprot],0
  je .fatal
  push rax
  push rcx
  push rdx                      ; [rsp+32] error, +40 rip, +48 cs, +56 rflags, +64 rsp, +72 ss
  test byte [rsp+32],16
  jz .data
  mov rax,[rsp+40]
  cmp rax,[ARENA]
  jb .out
  cmp rax,[aend]
  jae .out
  cmp byte [umode],0            ; into the program
  jne .bad
  mov byte [umode],1
  mov ecx,[ucs]
  mov [rsp+48],rcx
  mov ecx,[uss]
  mov [rsp+72],rcx
  mov rax,[uroot]
  jmp .swap
.out:                           ; out of it: a call, or a return to a caller
  test byte [rsp+48],3
  jz .bad
  call gate_ok
  jc .bad
  mov rax,[rsp+64]
  call rsp_ok
  jc .bad
  mov byte [umode],0
  movzx ecx,word [kcs]
  mov [rsp+48],rcx
  movzx ecx,word [kss]
  mov [rsp+72],rcx
  mov rax,[kroot]
.swap:
  mov cr3,rax
  pop rdx
  pop rcx
  pop rax
  add rsp,16
  iretq
.data:                          ; a program touched something: perhaps memory it has just allocated
  test byte [rsp+48],3
  jz .bad
  mov rax,[rsp+64]
  call rsp_ok
  jc .bad
  mov byte [xown],1
.bad:
  pop rdx
  pop rcx
  pop rax
.fatal:
  mov [xregs],rax
  lea rax,[xregs]
  mov [rax+8],rcx
  mov [rax+16],rdx
  mov [rax+24],rbx
  mov [rax+40],rbp
  mov [rax+48],rsi
  mov [rax+56],rdi
  mov [rax+64],r8
  mov [rax+72],r9
  mov [rax+80],r10
  mov [rax+88],r11
  mov [rax+96],r12
  mov [rax+104],r13
  mov [rax+112],r14
  mov [rax+120],r15
  pop rcx
  mov [xvec],rcx
  xor edx,edx
  mov eax,0x60227D00            ; vectors that push an error code: 8 10-14 17 21 29 30
  bt eax,ecx
  jnc .noerr
  pop rdx
.noerr:
  mov [xerr],rdx
  mov rax,[rsp]
  mov [xrip],rax
  mov rax,[rsp+24]
  mov [xregs+32],rax
  mov rax,cr2
  mov [xcr2],rax
  cmp byte [xown],0
  jne .ask
  mov byte [xhow],1
  jmp xabort
.ask:
  mov byte [xown],0
  mov byte [umode],0
  mov rax,[kroot]
  mov cr3,rax
  mov rdx,[rsp+24]
  sub rdx,8
  mov rax,[rsp]
  mov [rdx],rax
  mov [rsp+24],rdx
  lea rax,[grant_thunk]
  mov [rsp],rax
  movzx eax,word [kcs]
  mov [rsp+8],rax
  movzx eax,word [kss]
  mov [rsp+32],rax
  mov rax,[xregs]
  mov rcx,[xregs+8]
  mov rdx,[xregs+16]
  iretq

.irq:
  push rax
  push rdx                      ; [rsp+16] vector, +24 rip, +32 cs, +40 rflags, +48 rsp, +56 ss
  cmp byte [xactive],0
  je .no
  cmp byte [xkill],0
  jne .over
  rdtsc
  shl rdx,32
  or rax,rdx
  cmp rax,[xdeadline]
  jb .no
.over:                          ; time is up and we are inside model code: return to xabort instead
  mov rax,[rsp+24]
  cmp rax,[ARENA]
  jb .no
  cmp rax,[aend]
  jae .no
  mov [xrip],rax
  mov byte [xhow],2
  cmp byte [xkill],0
  je .late
  mov byte [xhow],3
.late:
  mov byte [xactive],0
  lea rax,[xabort]
  mov [rsp+24],rax
  movzx eax,word [kcs]
  mov [rsp+32],rax
  movzx eax,word [kss]
  mov [rsp+56],rax
  btr dword [rsp+40],9
  mov rax,[xrsp2]
  mov [rsp+48],rax
  jmp .kmap
.no:
  test byte [rsp+32],3
  jz .chain
  ; Out of ring 3 we arrive on the interrupt stack. Carry on below the program's own, as if it had
  ; been in ring 0: the firmware may run event callbacks from here, even ones in the program.
  mov rax,[rsp+48]
  call rsp_ok
  jc .kmap
  mov rdx,[kroot]
  mov cr3,rdx
  mov byte [umode],0
  and rax,-16
  sub rax,64
%assign i 0
%rep 8
  mov rdx,[rsp+i]
  mov [rax+i],rdx
  %assign i i+8
%endrep
  mov rsp,rax
  jmp .chain
.kmap:
  cmp byte [xprot],0
  je .chain
  mov byte [umode],0
  mov rax,[kroot]
  mov cr3,rax
.chain:                         ; on to the firmware's handler, stack and registers intact
  pop rdx
  mov eax,[rsp+8]
  push rcx
  lea rcx,[origs]
  mov rax,[rcx+rax*8]
  pop rcx
  mov [rsp+8],rax
  pop rax
  ret
