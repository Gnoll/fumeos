; ---- JSON reading (rsi walks zero-terminated text) ----
jws:
  mov al,[rsi]
  cmp al,' '
  ja .r
  test al,al
  jz .r
  inc rsi
  jmp jws
.r: ret

jstr_end:                       ; rsi at '"' -> past the closing quote
  inc rsi
.l:
  mov al,[rsi]
  test al,al
  jz .r
  inc rsi
  cmp al,'"'
  je .r
  cmp al,'\'
  jne .l
  cmp byte [rsi],0
  je .r
  inc rsi
  jmp .l
.r: ret

jskip:                          ; skip one value; clobbers al, edx
  call jws
  cmp al,'"'
  je jstr_end
  xor edx,edx
  cmp al,'{'
  je .n
  cmp al,'['
  je .n
.p:
  mov al,[rsi]
  cmp al,' '
  jbe .r
  cmp al,','
  je .r
  cmp al,']'
  je .r
  cmp al,'}'
  je .r
  inc rsi
  jmp .p
.n:
  mov al,[rsi]
  test al,al
  jz .r
  cmp al,'"'
  jne .b
  call jstr_end
  jmp .n
.b:
  inc rsi
  cmp al,'{'
  je .in
  cmp al,'['
  je .in
  cmp al,'}'
  je .out
  cmp al,']'
  jne .n
.out:
  dec edx
  jnz .n
.r: ret
.in:
  inc edx
  jmp .n

jeq:                            ; ZF if string at rsi == asciz rdi. Preserves rsi.
  push rsi
  push rdi
  cmp byte [rsi],'"'
  jne .x
  inc rsi
.l:
  mov al,[rdi]
  test al,al
  jz .e
  cmp al,[rsi]
  jne .x
  inc rsi
  inc rdi
  jmp .l
.e:
  cmp byte [rsi],'"'
.x:
  pop rdi
  pop rsi
  ret

jget:                           ; rsi=object rdi=key -> rsi=value, CF if missing
  call jws
  cmp al,'{'
  jne .no
  inc rsi
.k:
  call jws
  cmp al,'"'
  jne .no
  call jeq
  sete r8b
  call jstr_end
  call jws
  cmp al,':'
  jne .no
  inc rsi
  call jws
  test r8b,r8b
  jnz .yes
  call jskip
  call jws
  cmp al,','
  jne .no
  inc rsi
  jmp .k
.yes:
  clc
  ret
.no:
  stc
  ret

jchar:                          ; next code point of a string body -> eax, CF at its end
  movzx eax,byte [rsi]          ; clobbers ecx edx r9
  test al,al
  jz .end
  cmp al,'"'
  je .end
  inc rsi
  cmp al,'\'
  je .esc
  cmp al,0xC0
  jb .ok
  mov ecx,1
  cmp al,0xE0
  jb .m
  inc ecx
  cmp al,0xF0
  jb .m
  inc ecx
.m:
  mov edx,0x3F
  shr edx,cl
  and eax,edx
.cont:
  movzx edx,byte [rsi]
  mov r9d,edx
  and r9d,0xC0
  cmp r9d,0x80
  jne .ok
  inc rsi
  and edx,0x3F
  shl eax,6
  or eax,edx
  dec ecx
  jnz .cont
.ok:
  clc
  ret
.end:
  stc
  ret
.esc:
  movzx eax,byte [rsi]
  test al,al
  jz .end
  inc rsi
  cmp al,'u'
  je .u
  cmp al,'n'
  jne .e1
  mov al,10
.e1:
  cmp al,'t'
  jne .e2
  mov al,9
.e2:
  cmp al,'r'
  jne .e3
  mov al,13
.e3:
  cmp al,'b'
  jne .e4
  mov al,8
.e4:
  cmp al,'f'
  jne .ok
  mov al,12
  jmp .ok
.u:
  call .hex4
  mov r9d,eax
  and r9d,0xFC00
  cmp r9d,0xD800
  jne .ok
  cmp word [rsi],'\u'
  jne .ok
  add rsi,2
  push rax
  call .hex4
  pop r9
  sub r9d,0xD800
  shl r9d,10
  lea eax,[r9+rax-0xDC00+0x10000]
  jmp .ok
.hex4:
  xor edx,edx
  mov ecx,4
.h:
  mov al,[rsi]
  call hexval
  jc .hx
  inc rsi
  shl edx,4
  or edx,eax
  dec ecx
  jnz .h
.hx:
  mov eax,edx
  ret

hexval:                         ; al -> eax, CF if not a hex digit
  movzx eax,al
  sub eax,'0'
  jb .r
  cmp eax,10
  jb .ok
  or eax,0x20                   ; fold case ('A'-'0' = 0x11, 'a'-'0' = 0x31)
  sub eax,0x31
  jb .r
  add eax,10
  cmp eax,16
  jb .ok
  stc
.r: ret
.ok:
  clc
  ret

utf8:                           ; eax -> bytes at rdi. Preserves eax.
  push rax
  push rcx
  mov ecx,eax
  cmp eax,0x80
  jb .b1
  cmp eax,0x800
  jb .b2
  cmp eax,0x10000
  jb .b3
  shr eax,18
  or al,0xF0
  stosb
  mov eax,ecx
  shr eax,12
  and al,0x3F
  or al,0x80
  stosb
  jmp .t2
.b3:
  shr eax,12
  or al,0xE0
  stosb
.t2:
  mov eax,ecx
  shr eax,6
  and al,0x3F
  or al,0x80
  stosb
.t1:
  mov eax,ecx
  and al,0x3F
  or al,0x80
.b1:
  stosb
  pop rcx
  pop rax
  ret
.b2:
  shr eax,6
  or al,0xC0
  stosb
  jmp .t1

jvalid:                         ; strict check of the value at rsi -> rsi past it, CF if malformed
  xor edx,edx                   ; depth
.v:
  call jws
  cmp al,'"'
  je .s
  cmp al,'{'
  je .o
  cmp al,'['
  je .a
  call .scalar
  jc .bad
  jmp .after
.s:
  call .string
  jc .bad
.after:                         ; a value just ended; the open containers are on the stack
  test edx,edx
  jz .ok
  call jws
  inc rsi
  cmp al,','
  je .more
  cmp al,[rsp]                  ; the closer we are waiting for
  jne .bad
.close:
  pop rax
  dec edx
  jmp .after
.more:
  cmp byte [rsp],'}'
  jne .v
.k:
  call jws
  call .string
  jc .bad
  call jws
  inc rsi
  cmp al,':'
  je .v
  jmp .bad
.o:
  inc rsi
  push '}'
  inc edx
  call jws
  cmp al,'}'
  jne .k
  inc rsi
  jmp .close
.a:
  inc rsi
  push ']'
  inc edx
  cmp edx,64
  ja .bad
  call jws
  cmp al,']'
  jne .v
  inc rsi
  jmp .close
.ok:
  clc
  ret
.bad:
  lea rsp,[rsp+rdx*8]           ; drop the containers still open
  stc
  ret
.string:
  cmp byte [rsi],'"'
  jne .no
  inc rsi
.c:
  lodsb
  cmp al,' '
  jb .no
  cmp al,'"'
  je .yes
  cmp al,'\'
  jne .c
  lodsb
  cmp al,'u'
  je .u
  push rdi
  push rcx
  lea rdi,[.escs]
  mov ecx,8
  repne scasb
  pop rcx
  pop rdi
  je .c
.no:
  stc
  ret
.yes:
  clc
  ret
.u:
  mov ecx,4
.h:
  mov al,[rsi]
  call hexval
  jc .no
  inc rsi
  dec ecx
  jnz .h
  jmp .c
.escs: db '"\/bfnrt'
.scalar:                        ; true false null, or a plain integer: all our tools use
  mov eax,[rsi]
  cmp eax,'true'
  je .w4
  cmp eax,'null'
  je .w4
  cmp eax,'fals'
  je .w5
  cmp al,'-'
  jne .d0
  inc rsi
.d0:
  mov al,[rsi]
  sub al,'0'
  cmp al,9
  ja .no
  mov ah,al
.d:
  inc rsi
  mov al,[rsi]
  sub al,'0'
  cmp al,9
  ja .yes
  test ah,ah                    ; no leading zeros
  jnz .d
  jmp .no
.w5:
  inc rsi
  cmp byte [rsi+3],'e'
  jne .no
.w4:
  add rsi,4
  clc
  ret

; ---- writing at [wp] ----
wstr:                           ; asciz rsi
  mov rdi,[wp]
.l:
  lodsb
  test al,al
  jz .e
  stosb
  jmp .l
.e:
  mov [wp],rdi
  ret

wbytes:                         ; rsi, rcx
  mov rdi,[wp]
  rep movsb
  mov [wp],rdi
  ret

wraw:                           ; copy the JSON value at rsi verbatim
  push rbx
  mov rbx,rsi
  call jskip
  mov rcx,rsi
  mov rsi,rbx
  sub rcx,rbx
  call wbytes
  pop rbx
  ret

wbody:                          ; copy the inside of the JSON string at rsi, still escaped
  push rbx
  lea rbx,[rsi+1]
  call jstr_end
  lea rcx,[rsi-1]
  mov rsi,rbx
  sub rcx,rbx
  call wbytes
  pop rbx
  ret

wdecoded:                       ; write the JSON string at rsi, unescaped
  inc rsi
  mov rdi,[wp]
.l:
  call jchar
  jc .e
  call utf8
  jmp .l
.e:
  mov [wp],rdi
  ret

wesc:                           ; write rcx bytes at rsi as a JSON string body; dl=1: bytes are Latin-1
  mov rdi,[wp]
.l:
  test rcx,rcx
  jz .e
  dec rcx
  xor eax,eax
  lodsb
  cmp al,'"'
  je .q
  cmp al,'\'
  je .q
  cmp al,' '
  jb .u
  cmp al,0x7F
  jb .p
  test dl,dl
  jnz .u
.p:
  stosb
  jmp .l
.q:
  mov byte [rdi],'\'
  inc rdi
  stosb
  jmp .l
.u:
  mov dword [rdi],'\u00'
  add rdi,4
  mov ah,al
  shr al,4
  call .nib
  mov al,ah
  and al,15
  call .nib
  jmp .l
.nib:
  cmp al,10
  jb .d
  add al,'a'-'0'-10
.d:
  add al,'0'
  stosb
  ret
.e:
  mov [wp],rdi
  ret

whex:                           ; rax as 0x..., no leading zeros
  push rcx
  push rdx
  mov rdi,[wp]
  mov word [rdi],'0x'
  add rdi,2
  mov rdx,rax
  mov ecx,60
.z:
  mov rax,rdx
  shr rax,cl
  jnz .l
  test ecx,ecx
  jz .l
  sub ecx,4
  jmp .z
.l:
  mov rax,rdx
  shr rax,cl
  and al,15
  call wesc.nib
  sub ecx,4
  jns .l
  mov [wp],rdi
  pop rdx
  pop rcx
  ret
