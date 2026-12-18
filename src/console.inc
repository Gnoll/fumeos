; ---- console ----
outc:                           ; al/ax = UTF-16 unit, buffered; '\n' -> CRLF. Preserves all.
  push rbx
  cmp ax,10
  jne .c
  push rax
  mov ax,13
  call .put
  pop rax
.c:
  call .put
  pop rbx
  ret
.put:
  mov qword [quiet],0
  cmp qword [stlen],0           ; a timer is showing: take it away first
  je .put1
  call status_erase
.put1:
  mov rbx,[obn]
  push rcx
  lea rcx,[ob]
  mov [rcx+rbx*2],ax
  pop rcx
  inc rbx
  mov [obn],rbx
  cmp rbx,126
  jb flush.r
flush:                          ; preserves all
  push rax
  push rcx
  push rdx
  push r8
  push r9
  push r10
  push r11
  mov rax,[obn]
  test rax,rax
  jz .e
  lea rcx,[ob]
  mov word [rcx+rax*2],0
  mov qword [obn],0
  proto OutputString,[CONOUT],@ob
.e:
  pop r11
  pop r10
  pop r9
  pop r8
  pop rdx
  pop rcx
  pop rax
.r: ret

puts:                           ; rsi = asciz
  push rax
  push rsi
.l:
  xor eax,eax
  lodsb
  test al,al
  jz .e
  call outc
  jmp .l
.e:
  call flush
  pop rsi
  pop rax
  ret

putj:                           ; print the JSON string at rsi; rsi -> past it
  push rcx
  push rdx
  push r9
  inc rsi
.l:
  call jchar
  jc .e
  cmp eax,0xFFFF
  jbe .p
  mov eax,'?'
.p:
  call outc
  jmp .l
.e:
  inc rsi
  call flush
  pop r9
  pop rdx
  pop rcx
  ret

putdec:                         ; eax
  push rax
  push rcx
  push rdx
  mov ecx,10
  xor edx,edx
  div ecx
  test eax,eax
  jz .d
  call putdec
.d:
  lea eax,[rdx+'0']
  call outc
  pop rdx
  pop rcx
  pop rax
  ret

; rdi=buffer rcx=max bytes edx=1 to mask -> rax=length, zero-terminated UTF-8
readline:
  push rbx
  push r12
  push r13
  push r14
  mov rbx,rdi
  mov r12,rdi
  lea r13,[rdi+rcx-4]
  mov r14d,edx
.wait:
  call flush                    ; echo only once the input queue is empty, so pastes survive
  mov rax,[CONIN]
  lea rsi,[rax+16]
  bs WaitForEvent,1,rsi,@evidx
.more:
  proto ReadKeyStroke,[CONIN],@keystroke
  test rax,rax
  jnz .wait
  movzx eax,word [keystroke+2]
  cmp word [keystroke],8        ; scan code Delete: what serial terminals send for backspace
  je .bs
  cmp eax,13
  je .done
  cmp eax,10
  je .done
  cmp eax,8
  je .bs
  cmp eax,127
  je .bs
  cmp eax,' '
  jb .more
  cmp r12,r13
  jae .more
  mov rdi,r12
  call utf8
  mov r12,rdi
  test r14d,r14d
  jz .echo
  mov eax,'*'
.echo:
  call outc
  jmp .more
.bs:
  cmp r12,rbx
  jbe .more
  dec r12
  mov al,[r12]
  and al,0xC0
  cmp al,0x80
  je .bs
  mov eax,8
  call outc
  mov eax,' '
  call outc
  mov eax,8
  call outc
  jmp .more
.done:
  mov eax,10
  call outc
  call flush
  mov byte [r12],0
  mov rax,r12
  sub rax,rbx
  pop r14
  pop r13
  pop r12
  pop rbx
  ret

; ---- sign of life: while a request is silent, a counting " [thinking 12s]" after the cursor ----
; Anything else printed through outc removes it first.
status_erase:                   ; preserves all
  push rax
  push rcx
  push rdx
  mov rdx,[stlen]
  mov qword [stlen],0
  call .back
  mov eax,' '
  call .rep
  call .back
  pop rdx
  pop rcx
  pop rax
  ret
.back:
  mov eax,8
.rep:
  mov ecx,edx
.l:
  test ecx,ecx
  jz .r
  call outc
  dec ecx
  jmp .l
.r: ret

busy_start:
  rdtsc
  shl rdx,32
  or rax,rdx
  mov [busyt0],rax
  xor eax,eax
  mov [quiet],rax
  mov [busysec],rax
  mov byte [busy],1
  ret

busy_end:                       ; preserves all
  mov byte [busy],0
  cmp qword [stlen],0
  je .r
  call status_erase
  call flush
.r: ret

tick:                           ; call often while waiting; draws at most once a second. Preserves rsi.
  cmp byte [busy],0
  je busy_end.r
  rdtsc
  shl rdx,32
  or rax,rdx
  sub rax,[busyt0]
  xor edx,edx
  div qword [tschz]
  cmp rax,[busysec]
  je busy_end.r
  mov [busysec],rax
  inc qword [quiet]
  cmp qword [quiet],2
  jb busy_end.r
  push rsi
  push rdi
  push qword [quiet]
  cmp qword [stlen],0
  je .clean
  call status_erase
.clean:
  call flush
  mov rax,[CONOUT]
  mov rax,[rax+72]
  mov eax,[rax+12]              ; cursor column
  cmp eax,52
  jb .fits
  cmp qword [phase],2           ; the code line leaves room for the short form
  je .fits
  mov eax,10
  call outc
.fits:
  push qword [wp]
  lea rax,[stbuf]
  mov [wp],rax
  cmp qword [phase],1
  ja .short
  je .think
  emit ' [waiting '
  jmp .num
.think:
  emit ' [thinking '
  jmp .num
.short:
  emit ' ['
.num:
  mov rax,[busysec]
  call wdec
  cmp qword [phase],2
  je .close
  emit 's, Esc cancels]'
  jmp .draw
.close:
  emit 's]'
.draw:
  mov rdi,[wp]
  mov byte [rdi],0
  lea rsi,[stbuf]
  sub rdi,rsi
  pop qword [wp]
  call puts
  mov [stlen],rdi
  pop qword [quiet]
  pop rdi
  pop rsi
  ret
