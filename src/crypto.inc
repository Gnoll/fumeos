; ---- cryptography for one TLS 1.3 profile ----
; One Montgomery multiplier (any limb count) serves X25519, ECDSA P-256/P-384 and Poly1305.

mmul:                           ; [rdi] = [rsi]*[rdx]/R mod m. Preserves all. Constant time.
  push rax
  push rbx
  push rcx
  push rdx
  push r8
  push r9
  push r10
  push r11
  push r12
  push r13
  push r14
  push r15
  mov r15,rdx
  mov r14,[fn]
  lea r12,[ft]
  lea r11,[fm]
  xor eax,eax
  lea rcx,[r14+1]
.z:
  mov [r12+rcx*8],rax
  dec rcx
  jns .z
  xor r13d,r13d
.i:
  mov rbx,[r15+r13*8]
  xor r8d,r8d
  xor r9d,r9d
.j:
  mov rax,[rsi+r9*8]
  mul rbx
  add rax,[r12+r9*8]
  adc rdx,0
  add rax,r8
  adc rdx,0
  mov [r12+r9*8],rax
  mov r8,rdx
  inc r9
  cmp r9,r14
  jb .j
  xor eax,eax
  add [r12+r14*8],r8
  adc rax,0
  mov [r12+r14*8+8],rax
  mov rbx,[r12]
  imul rbx,[fn0]
  mov rax,[r11]
  mul rbx
  add rax,[r12]
  adc rdx,0
  mov r8,rdx
  mov r9d,1
.k:
  mov rax,[r11+r9*8]
  mul rbx
  add rax,[r12+r9*8]
  adc rdx,0
  add rax,r8
  adc rdx,0
  mov [r12+r9*8-8],rax
  mov r8,rdx
  inc r9
  cmp r9,r14
  jb .k
  mov rax,[r12+r14*8]
  add rax,r8
  mov [r12+r14*8-8],rax
  mov rax,[r12+r14*8+8]
  adc rax,0
  mov [r12+r14*8],rax
  inc r13
  cmp r13,r14
  jb .i
freduce:                        ; [rdi] = ft mod m, for ft < 2m
  xor r9d,r9d
  mov r10,r14
.s:
  mov rax,[r12+r9*8]
  sbb rax,[r11+r9*8]
  mov [rdi+r9*8],rax
  lea r9,[r9+1]
  dec r10
  jnz .s
  mov rax,[r12+r14*8]
  sbb rax,0
  sbb rbx,rbx                   ; all ones if ft < m
  xor r9d,r9d
.c:
  mov rax,[rdi+r9*8]
  mov rdx,[r12+r9*8]
  xor rdx,rax
  and rdx,rbx
  xor rax,rdx
  mov [rdi+r9*8],rax
  inc r9
  cmp r9,r14
  jb .c
fpop:
  pop r15
  pop r14
  pop r13
  pop r12
  pop r11
  pop r10
  pop r9
  pop r8
  pop rdx
  pop rcx
  pop rbx
  pop rax
  ret

madd:                           ; [rdi] = [rsi]+[rdx] mod m. Preserves all.
  push rax
  push rbx
  push rcx
  push rdx
  push r8
  push r9
  push r10
  push r11
  push r12
  push r13
  push r14
  push r15
  mov r14,[fn]
  lea r12,[ft]
  lea r11,[fm]
  mov r10,r14
  xor r9d,r9d
.a:
  mov rax,[rsi+r9*8]
  adc rax,[rdx+r9*8]
  mov [r12+r9*8],rax
  lea r9,[r9+1]
  dec r10
  jnz .a
  mov eax,0
  adc rax,0
  mov [r12+r14*8],rax
  jmp freduce

msub:                           ; [rdi] = [rsi]-[rdx] mod m. Preserves all.
  push rax
  push rbx
  push rcx
  push rdx
  push r8
  push r9
  push r10
  push r11
  push r12
  push r13
  push r14
  push r15
  mov r14,[fn]
  lea r11,[fm]
  mov r10,r14
  xor r9d,r9d
.a:
  mov rax,[rsi+r9*8]
  sbb rax,[rdx+r9*8]
  mov [rdi+r9*8],rax
  lea r9,[r9+1]
  dec r10
  jnz .a
  sbb rbx,rbx
  mov r10,r14
  xor r9d,r9d
  xor r8d,r8d                   ; carry
.b:
  mov rax,[r11+r9*8]
  and rax,rbx
  add rax,r8
  setc r8b
  add [rdi+r9*8],rax
  adc r8,0
  inc r9
  dec r10
  jnz .b
  jmp fpop

fcopy:                          ; [rdi] = [rsi], six limbs. Preserves all.
  push rcx
  push rsi
  push rdi
  mov ecx,6
  rep movsq
  pop rdi
  pop rsi
  pop rcx
  ret

fset:                           ; select the field: rsi = modulus, ecx = limbs
  push rbx
  mov [fn],rcx
  lea rdi,[fm]
  rep movsq
  mov rax,[fm]
  mov rcx,rax                   ; Newton: x = m^-1 mod 2^64
  mov ebx,6
.n:
  mov rdx,rax
  imul rdx,rcx
  neg rdx
  add rdx,2
  imul rcx,rdx
  dec ebx
  jnz .n
  neg rcx
  mov [fn0],rcx
  lea rdi,[frr]
  xor eax,eax
  mov ecx,6
  rep stosq
  lea rdi,[frr]
  mov byte [rdi],1
  mov rsi,rdi
  mov rdx,rdi
  mov ebx,[fn]
  shl ebx,6
  mov ecx,ebx
.d:
  call madd                     ; after 64n doublings: R mod m
  dec ecx
  jnz .d
  push rdi
  lea rdi,[fone]
  call fcopy
  pop rdi
.e:
  call madd                     ; after 64n more: R^2 mod m
  dec ebx
  jnz .e
  pop rbx
  ret

finv:                           ; [rdi] = [rsi]^(m-2); rdi != rsi. Montgomery domain.
  push rbx
  push rsi
  lea rsi,[fone]
  call fcopy
  pop rsi
  mov ebx,[fn]
  shl ebx,6
.l:
  dec ebx
  js .e
  push rsi
  mov rsi,rdi
  mov rdx,rdi
  call mmul
  pop rsi
  mov ecx,ebx
  shr ecx,6
  lea rax,[fm]
  mov rax,[rax+rcx*8]
  test ecx,ecx
  jnz .b
  sub rax,2                     ; every modulus here has a low limb >= 2
.b:
  bt rax,rbx
  jnc .l
  mov rdx,rdi
  call mmul
  jmp .l
.e:
  pop rbx
  ret

tomont:                         ; [rdi] = [rsi]*R
  lea rdx,[frr]
  jmp mmul
unmont:                         ; [rdi] = [rsi]/R
  lea rdx,[fraw1]
  jmp mmul

; Formulas are byte code over 24 six-limb registers: op, dst, a, b
frun:
  push rbx
  mov rbx,rsi
.l:
  mov al,[rbx]
  test al,al
  jz .e
  movzx edi,byte [rbx+1]
  movzx esi,byte [rbx+2]
  movzx edx,byte [rbx+3]
  add rbx,4
  lea rcx,[fr]
%macro freg 1
  lea %1,[%1+%1*2]
  shl %1,4
  add %1,rcx
%endmacro
  freg rdi
  freg rsi
  freg rdx
  cmp al,2
  jb .m
  je .a
  call msub
  jmp .l
.m:
  call mmul
  jmp .l
.a:
  call madd
  jmp .l
.e:
  pop rbx
  ret
%define FR(n) fr+(n)*48
%define M 1,
%define A 2,
%define S 3,
p_ladder:                       ; 0:x1 1:x2 2:z2 3:x3 4:z3 13:a24
  db A 5,1,2,  M 6,5,5,  S 7,1,2,  M 8,7,7,  S 9,6,8       ; A AA B BB E
  db A 10,3,4, S 11,3,4, M 10,11+0,5, A 12,3,4, M 11,12,7  ; DA=(x3-z3)A, CB=(x3+z3)B
  db A 3,10,11, M 3,3,3, S 4,10,11, M 4,4,4, M 4,0,4
  db M 1,6,8,  M 2,13,9, A 2,6,2, M 2,9,2, 0
p_add:                          ; complete addition, see tools/gentables.py
  db M 16,10,13, M 17,11,14, M 18,12,15
  db A 19,10,11, A 20,13,14, M 19,19,20, A 20,16,17, S 19,19,20
  db A 20,11,12, A 0,14,15, M 20,20,0, A 0,17,18, S 20,20,0
  db A 0,10,12, A 1,13,15, M 0,0,1, A 1,16,18, S 1,0,1
  db M 2,9,18, S 0,1,2, A 2,0,0, A 0,0,2, S 2,17,0, A 0,17,0
  db M 1,9,1, A 17,18,18, A 18,17,18, S 1,1,18, S 1,1,16
  db A 17,1,1, A 1,17,1, A 17,16,16, A 16,17,16, S 16,16,18
  db M 17,20,1, M 18,16,1, M 1,0,2, A 1,1,18
  db M 0,19,0, S 0,0,17, M 2,20,2, M 17,19,16, A 2,2,17, 0
%undef M
%undef A
%undef S
align 8
fraw1: dq 1,0,0,0,0,0

x25519:                         ; rdi=out32 rsi=scalar32 rdx=u32. Constant time.
  push rbx
  push r12
  push r13
  mov r12,rdi
  push rdx
  lea rdi,[xk]
  mov ecx,4
  rep movsq
  and byte [xk],0xF8
  and byte [xk+31],0x7F
  or byte [xk+31],0x40
  lea rsi,[p25519]
  mov ecx,4
  call fset
  pop rsi
  lea rdi,[fr]
  xor eax,eax
  mov ecx,24*6
  rep stosq
  lea rdi,[FR(5)]
  mov ecx,4
  rep movsq
  and byte [FR(5)+31],0x7F
  lea rsi,[FR(5)]
  lea rdi,[fr]
  call tomont
  mov rsi,rdi
  lea rdi,[FR(3)]
  call fcopy
  lea rsi,[fone]
  lea rdi,[FR(1)]
  call fcopy
  lea rdi,[FR(4)]
  call fcopy
  mov dword [FR(5)],121665
  lea rsi,[FR(5)]
  lea rdi,[FR(13)]
  xor eax,eax
  mov [FR(5)+8],rax
  mov [FR(5)+16],rax
  mov [FR(5)+24],rax
  mov dword [FR(5)+4],eax
  call tomont
  mov ebx,254
  xor r13d,r13d
.l:
  mov ecx,ebx
  shr ecx,3
  lea rax,[xk]
  movzx eax,byte [rax+rcx]
  mov ecx,ebx
  and ecx,7
  shr eax,cl
  and eax,1
  xor r13d,eax
  push rax
  call .swap
  pop r13
  lea rsi,[p_ladder]
  call frun
  dec ebx
  jns .l
  call .swap
  lea rsi,[FR(2)]
  lea rdi,[FR(5)]
  call finv
  mov rsi,rdi
  lea rdx,[FR(1)]
  call mmul
  call unmont
  mov rdi,r12
  mov ecx,4
  rep movsq
  pop r13
  pop r12
  pop rbx
  ret
.swap:                          ; exchange (x2,z2) with (x3,z3) if r13=1
  mov r8,r13
  neg r8
  lea rsi,[FR(1)]
  mov ecx,12
.w:
  mov rax,[rsi]
  xor rax,[rsi+96]
  and rax,r8
  xor [rsi],rax
  xor [rsi+96],rax
  add rsi,8
  dec ecx
  jnz .w
  ret

beload:                         ; big-endian rsi,rcx (<=48) -> six limbs at rdi. CF if too long.
  push rdi
  push rcx
  xor eax,eax
  mov ecx,6
  rep stosq
  pop rcx
  pop rdi
  cmp rcx,48
  ja .bad
.l:
  sub rcx,1
  jb .ok
  mov al,[rsi+rcx]
  stosb
  jmp .l
.ok:
  clc
  ret
.bad:
  stc
  ret

flt:                            ; CF if [rsi] < field modulus. Clobbers rax rcx r9.
  lea r9,[fm]
  mov ecx,[fn]
  xor eax,eax
.l:
  mov rax,[rsi]
  sbb rax,[r9]
  lea rsi,[rsi+8]
  lea r9,[r9+8]
  dec ecx
  jnz .l
  ret

; eax = curve (0 P-256, 1 P-384), rsi,rcx = hash, rdi = public x|y (big-endian),
; rdx,r8 = DER signature. CF = reject. All inputs are public, so branches are fine.
ecdsa:
  push rbx
  push r12
  push r13
  push r14
  push r15
  lea rbx,[p256]
  mov r12d,4
  test eax,eax
  jz .c
  lea rbx,[p384]
  mov r12d,6
.c:
  lea r13,[r12*8]               ; coordinate size, bytes
  mov r14,rdx
  lea r15,[rdx+r8]
  push rdi
  cmp rcx,r13                   ; leftmost bits of the hash
  cmova rcx,r13
  lea rdi,[ev_z]
  call beload
  pop rsi
  push rsi
  mov rcx,r13
  lea rdi,[ev_x]
  call beload
  pop rsi
  add rsi,r13
  mov rcx,r13
  lea rdi,[ev_y]
  call beload

  lea rsi,[rbx+r13]             ; work modulo the group order n
  mov ecx,r12d
  call fset
  mov rsi,r14                   ; SEQUENCE { INTEGER r, INTEGER s }
  mov r10,r15
  call der
  jc .bad
  cmp al,0x30
  jne .bad
  lea r10,[rsi+rcx]
  lea rdi,[ev_r]
  call .int
  jc .bad
  lea rdi,[ev_s]
  call .int
  jc .bad
  lea rsi,[ev_s]
  lea rdi,[ev_t]
  call tomont
  mov rsi,rdi
  lea rdi,[ev_w]
  call finv                     ; 1/s, in Montgomery form
  mov rdx,rdi
  lea rsi,[ev_z]
  lea rdi,[ev_z]
  call mmul                     ; u1 = z/s
  lea rsi,[ev_r]
  lea rdi,[ev_w]
  mov rdx,rdi
  call mmul                     ; u2 = r/s

  mov rsi,rbx                   ; work modulo p
  mov ecx,r12d
  call fset
  lea rsi,[ev_x]
  call flt
  jnc .bad
  lea rsi,[ev_y]
  call flt
  jnc .bad
  lea rdi,[fr]
  xor eax,eax
  mov ecx,24*6
  rep stosq
  lea rsi,[fone]
  lea rdi,[FR(1)]               ; R = (0:1:0), infinity
  call fcopy
  lea rdi,[FR(5)]
  call fcopy
  lea rdi,[FR(8)]
  call fcopy
  lea rsi,[ev_x]
  lea rdi,[FR(6)]
  call tomont
  lea rsi,[ev_y]
  lea rdi,[FR(7)]
  call tomont
  lea rsi,[rbx+r13*2]           ; b
  lea rdi,[FR(21)]
  call .load
  lea rdi,[FR(9)]
  lea rsi,[FR(21)]
  call tomont
  lea rsi,[rbx+r13*2]
  add rsi,r13
  lea rdi,[FR(21)]
  call .load
  lea rdi,[FR(3)]
  lea rsi,[FR(21)]
  call tomont
  lea rsi,[rbx+r13*4]
  lea rdi,[FR(21)]
  call .load
  lea rdi,[FR(4)]
  lea rsi,[FR(21)]
  call tomont

  mov r14d,r12d
  shl r14d,6
.bit:                           ; R = u1*G + u2*Q
  dec r14d
  js .fin
  lea rsi,[fr]
  call .addto
  lea rax,[ev_z]
  bt [rax],r14d
  jnc .b2
  lea rsi,[FR(3)]
  call .addto
.b2:
  lea rax,[ev_w]
  bt [rax],r14d
  jnc .bit
  lea rsi,[FR(6)]
  call .addto
  jmp .bit
.fin:
  lea rsi,[FR(2)]
  mov ecx,6
  xor eax,eax
.zz:
  or rax,[rsi]
  add rsi,8
  dec ecx
  jnz .zz
  test rax,rax
  jz .bad
  lea rsi,[FR(2)]
  lea rdi,[FR(21)]
  call finv
  mov rsi,rdi
  lea rdx,[fr]
  call mmul
  call unmont                   ; affine x
  lea rdi,[ev_t]
  call fcopy
  mov rsi,rbx
  add rsi,r13
  mov ecx,r12d
  call fset
  lea rdi,[ev_t]                ; x mod n: x < p < 2n, one reduction through R and back
  mov rsi,rdi
  call tomont
  call unmont
  lea rdi,[ev_r]
  lea rsi,[ev_t]
  mov ecx,6
  repe cmpsq
  jne .bad
  clc
  jmp .out
.bad:
  stc
.out:
  pop r15
  pop r14
  pop r13
  pop r12
  pop rbx
  ret
.load:                          ; r12 limbs, rsi -> rdi (upper limbs already zero)
  mov ecx,r12d
  rep movsq
  ret
.addto:                         ; R += point at rsi
  lea rdi,[FR(13)]
  mov ecx,18
  rep movsq
  lea rsi,[fr]
  lea rdi,[FR(10)]
  mov ecx,18
  rep movsq
  lea rsi,[p_add]
  jmp frun
.int:                           ; INTEGER at rsi -> limbs at rdi; require 0 < v < n
  call der
  jc .ib
  cmp al,2
  jne .ib
.iz:
  test rcx,rcx
  jz .ib
  cmp byte [rsi],0
  jne .ig
  inc rsi
  dec rcx
  jmp .iz
.ig:
  cmp rcx,r13
  ja .ib
  push rsi
  push rcx
  push rdi
  call beload
  pop rsi
  call flt
  cmc                           ; CF if not below n
  pop rcx
  pop rsi
  lea rsi,[rsi+rcx]
  ret
.ib:
  stc
  ret

der:                            ; element at rsi, limit r10 -> al tag, rsi content, rcx length
  lea rcx,[rsi+2]               ; CF on overrun. Clobbers rdx.
  cmp rcx,r10
  ja .bad
  mov al,[rsi]
  movzx ecx,byte [rsi+1]
  add rsi,2
  cmp cl,0x80
  jb .got
  cmp cl,0x82
  ja .bad
  sub ecx,0x80
  jz .bad
  mov edx,ecx
  xor ecx,ecx
.l:
  cmp rsi,r10
  jae .bad
  shl ecx,8
  mov cl,[rsi]
  inc rsi
  dec edx
  jnz .l
.got:
  lea rdx,[rsi+rcx]
  cmp rdx,r10
  ja .bad
  clc
  ret
.bad:
  stc
  ret

; ---- SHA-2, one shot: rsi, rcx -> digest at rdi ----
%macro rotx 5                   ; %1 = ror(%2,%3) ^ ror(%2,%4) ^ ror(%2,%5); uses tmp
  mov %1,%2
  ror %1,%3
  mov tmp,%2
  ror tmp,%4
  xor %1,tmp
  mov tmp,%2
  ror tmp,%5
  xor %1,tmp
%endmacro
%macro shsig 5                    ; same, but the last term is a shift
  mov %1,%2
  ror %1,%3
  mov tmp,%2
  ror tmp,%4
  xor %1,tmp
  mov tmp,%2
  shr tmp,%5
  xor %1,tmp
%endmacro
%macro sha2 4                   ; name, iv, rounds, digest bytes
%1:
  push rbx
  push rbp
  push r12
  push r13
  push r14
  push r15
  push rdi
  mov r12,rsi                   ; input
  mov r13,rcx                   ; bytes left
  mov r14,rcx
  shl r14,3                     ; length in bits
  xor r15d,r15d                 ; 0 data, 1 length still owed, 2 finished
  lea rsi,[%2]
  lea rdi,[sh_h]
  mov ecx,8*WB/8
  rep movsq
.block:
  mov rsi,r12
  add r12,WB*16
  sub r13,WB*16
  jae .go
  lea rdi,[sh_pad]
  xor eax,eax
  mov ecx,WB*2
  rep stosq
  test r15d,r15d
  jnz .len
  lea rdi,[sh_pad]
  lea rcx,[r13+WB*16]
  rep movsb
  mov byte [rdi],0x80
  inc r15d
  cmp r13,-WB*2
  jge .padded                   ; no room for the length: it gets its own block
.len:
  mov rax,r14
  bswap rax
  mov [sh_pad+WB*16-8],rax
  mov r15d,2
.padded:
  xor r13d,r13d
  lea rsi,[sh_pad]
.go:
  lea rdi,[sh_w]
  xor ecx,ecx
.w0:
  mov ra,[rsi+rcx*WB]
  bswap ra
  mov [rdi+rcx*WB],ra
  inc ecx
  cmp ecx,16
  jb .w0
.w1:
  mov rb,[rdi+rcx*WB-15*WB]
  shsig ra,rb,SS0
  mov rb,[rdi+rcx*WB-2*WB]
  shsig rd,rb,SS1
  add ra,rd
  add ra,[rdi+rcx*WB-16*WB]
  add ra,[rdi+rcx*WB-7*WB]
  mov [rdi+rcx*WB],ra
  inc ecx
  cmp ecx,%3
  jb .w1
  push r12
  push r13
  xor r12d,r12d
  lea r13,[sha_k]
  mov ra,[sh_h]
  mov rb,[sh_h+WB]
  mov rc,[sh_h+2*WB]
  mov rd,[sh_h+3*WB]
  mov re,[sh_h+4*WB]
  mov rf,[sh_h+5*WB]
  mov rg,[sh_h+6*WB]
  mov rh,[sh_h+7*WB]
.r:
  rotx t1,re,BS1
  add t1,rh
  add t1,[r13+r12*8+8-WB]       ; high half of the constant for SHA-256
  lea rdi,[sh_w]
  add t1,[rdi+r12*WB]
  mov t2,rf
  xor t2,rg
  and t2,re
  xor t2,rg                     ; Ch
  add t1,t2
  mov rh,rg
  mov rg,rf
  mov rf,re
  mov re,rd
  add re,t1
  rotx t2,ra,BS0
  add t1,t2
  mov t2,ra
  or t2,rb
  and t2,rc
  mov tmp,ra
  and tmp,rb
  or t2,tmp                     ; Maj
  add t1,t2
  mov rd,rc
  mov rc,rb
  mov rb,ra
  mov ra,t1
  inc r12d
  cmp r12d,%3
  jb .r
  add [sh_h],ra
  add [sh_h+WB],rb
  add [sh_h+2*WB],rc
  add [sh_h+3*WB],rd
  add [sh_h+4*WB],re
  add [sh_h+5*WB],rf
  add [sh_h+6*WB],rg
  add [sh_h+7*WB],rh
  pop r13
  pop r12
  cmp r15d,2
  jne .block
  pop rdi
  lea rsi,[sh_h]
  mov ecx,%4/WB
.out:
  mov ra,[rsi]
  bswap ra
  mov [rdi],ra
  add rsi,WB
  add rdi,WB
  dec ecx
  jnz .out
  pop r15
  pop r14
  pop r13
  pop r12
  pop rbp
  pop rbx
  ret
%endmacro
%define WB 8
%define SS0 1,8,7
%define SS1 19,61,6
%define BS0 28,34,39
%define BS1 14,18,41
%define ra rax
%define rb rbx
%define rc rcx
%define rd rdx
%define re r8
%define rf r9
%define rg r10
%define rh r11
%define t1 rsi
%define t2 rdi
%define tmp rbp
sha2 sha384,iv384,80,48
%define WB 4
%define SS0 7,18,3
%define SS1 17,19,10
%define BS0 2,13,22
%define BS1 6,11,25
%define ra eax
%define rb ebx
%define rc ecx
%define rd edx
%define re r8d
%define rf r9d
%define rg r10d
%define rh r11d
%define t1 esi
%define t2 edi
%define tmp ebp
sha2 sha256,iv256,64,32
%undef ra
%undef rb
%undef rc
%undef rd
%undef re
%undef rf
%undef rg
%undef rh
%undef t1
%undef t2
%undef tmp

hmac:                           ; HMAC-SHA-256: r8 = 32-byte key, rsi,rcx = data (<=256), rdi = out
  push rbx
  push r12
  mov rbx,rdi
  mov r12,rcx
  lea rdi,[hm_buf+64]
  rep movsb
  mov al,0x36
  call .pad
  lea rsi,[hm_buf]
  lea rcx,[r12+64]
  lea rdi,[hm_in]
  push r8
  call sha256
  pop r8
  mov al,0x5C
  call .pad
  lea rsi,[hm_in]
  lea rdi,[hm_buf+64]
  mov ecx,4
  rep movsq
  lea rsi,[hm_buf]
  mov ecx,96
  mov rdi,rbx
  pop r12
  pop rbx
  jmp sha256
.pad:
  lea rdi,[hm_buf]
  mov ecx,64
  rep stosb
  lea rdi,[hm_buf]
  mov ecx,32
.x:
  mov dl,[r8+rcx-1]
  xor [rdi+rcx-1],dl
  dec ecx
  jnz .x
  ret

label:                          ; HKDF-Expand-Label: r8 secret, rsi label (asciz), rdx context,
  push rbx                      ; r9 context length, ecx output length <= 32, rdi out
  push r12
  push rdi
  mov ebx,ecx
  mov r12,rdx
  lea rdi,[lb_buf]
  mov [rdi],ch
  mov [rdi+1],cl
  mov dword [rdi+3],'tls1'
  mov word [rdi+7],'3 '
  add rdi,9
.l:
  lodsb
  test al,al
  jz .e
  stosb
  jmp .l
.e:
  lea rax,[lb_buf+3]
  mov rcx,rdi
  sub rcx,rax
  mov [lb_buf+2],cl
  mov eax,r9d
  stosb
  mov rsi,r12
  mov ecx,r9d
  rep movsb
  mov al,1
  stosb
  lea rsi,[lb_buf]
  mov rcx,rdi
  sub rcx,rsi
  lea rdi,[lb_out]
  call hmac
  lea rsi,[lb_out]
  pop rdi
  mov ecx,ebx
  rep movsb
  pop r12
  pop rbx
  ret

; ---- ChaCha20-Poly1305 ----
chacha:                         ; one block into cc_ks: r8 = key, r9 = 12-byte nonce, eax = counter
  movdqa xmm0,[cc_sigma]
  movdqu xmm1,[r8]
  movdqu xmm2,[r8+16]
  mov [cc_st+48],eax
  mov edx,[r9]
  mov [cc_st+52],edx
  mov rdx,[r9+4]
  mov [cc_st+56],rdx
  movdqa xmm3,[cc_st+48]
  mov ecx,10
%macro rotl 2
  movdqa xmm4,%1
  pslld %1,%2
  psrld xmm4,32-%2
  por %1,xmm4
%endmacro
%macro qround 0
  paddd xmm0,xmm1
  pxor xmm3,xmm0
  rotl xmm3,16
  paddd xmm2,xmm3
  pxor xmm1,xmm2
  rotl xmm1,12
  paddd xmm0,xmm1
  pxor xmm3,xmm0
  rotl xmm3,8
  paddd xmm2,xmm3
  pxor xmm1,xmm2
  rotl xmm1,7
%endmacro
.r:
  qround
  pshufd xmm1,xmm1,0x39
  pshufd xmm2,xmm2,0x4E
  pshufd xmm3,xmm3,0x93
  qround
  pshufd xmm1,xmm1,0x93
  pshufd xmm2,xmm2,0x4E
  pshufd xmm3,xmm3,0x39
  dec ecx
  jnz .r
  paddd xmm0,[cc_sigma]
  movdqu xmm4,[r8]
  paddd xmm1,xmm4
  movdqu xmm4,[r8+16]
  paddd xmm2,xmm4
  paddd xmm3,[cc_st+48]
  movdqa [cc_ks],xmm0
  movdqa [cc_ks+16],xmm1
  movdqa [cc_ks+32],xmm2
  movdqa [cc_ks+48],xmm3
  ret

cxor:                           ; rsi,rcx ^= keystream from block 1 on. r8 key, r9 nonce
  push rbx
  push r12
  mov rbx,rcx
  mov r12d,1
.b:
  test rbx,rbx
  jz .e
  mov eax,r12d
  inc r12d
  call chacha
  mov ecx,64
  cmp rbx,rcx
  cmovb rcx,rbx
  sub rbx,rcx
  lea rdx,[cc_ks]
.x:
  mov al,[rdx]
  xor [rsi],al
  inc rdx
  inc rsi
  dec ecx
  jnz .x
  jmp .b
.e:
  pop r12
  pop rbx
  ret

atag:                           ; tag of aad (rdi, 5 bytes) and ciphertext (rsi, rcx) -> po_tag
  push rbx                      ; r8 key, r9 nonce
  push rcx
  push rsi
  push rdi
  xor eax,eax
  call chacha                   ; one-time Poly1305 key
  mov rax,0x0FFFFFFC0FFFFFFF
  and [cc_ks],rax
  mov rax,0x0FFFFFFC0FFFFFFC
  and [cc_ks+8],rax
  lea rsi,[p1305]
  mov ecx,3
  call fset
  xor eax,eax
  lea rdi,[po_r]
  mov ecx,18                    ; po_r, po_h, po_t
  rep stosq
  mov rax,[cc_ks]
  mov [po_t],rax
  mov rax,[cc_ks+8]
  mov [po_t+8],rax
  lea rsi,[po_t]
  lea rdi,[po_r]
  call tomont
  pop rsi
  mov ecx,5
  call .seg
  pop rsi
  mov rcx,[rsp]
  call .seg
  pop rcx
  mov qword [po_len],5
  mov [po_len+8],rcx
  lea rsi,[po_len]
  mov ecx,16
  call .seg
  mov rax,[po_h]
  mov rdx,[po_h+8]
  add rax,[cc_ks+16]
  adc rdx,[cc_ks+24]
  mov [po_tag],rax
  mov [po_tag+8],rdx
  pop rbx
  ret
.seg:                           ; absorb rsi,rcx zero-padded to 16 bytes
  mov rbx,rcx
.s:
  test rbx,rbx
  jz .r
  xor eax,eax
  mov [po_t],rax
  mov [po_t+8],rax
  mov byte [po_t+16],1
  mov ecx,16
  cmp rbx,rcx
  cmovb rcx,rbx
  sub rbx,rcx
  lea rdi,[po_t]
  rep movsb
  push rsi
  lea rdi,[po_h]
  mov rsi,rdi
  lea rdx,[po_t]
  call madd
  lea rdx,[po_r]
  call mmul
  pop rsi
  jmp .s
.r: ret

align 16
cc_sigma: db 'expand 32-byte k'
%include "tables.inc"
