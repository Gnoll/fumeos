; ---- apps: parts joined into one source, launched, kept on the stick if the user likes them ----

; CBUF -> XBUF with every <name replaced by that part. CF on error: [xerrmsg], rsi.
expand:
  push rbx
  push r12
  mov rsi,[CBUF]
  mov rdi,[XBUF]
  lea r12,[rdi+XBUF_SIZE-16]
.n:
  mov rbx,rsi
  lodsb
  cmp al,'<'
  je .part
  cmp rdi,r12
  jae .big
  stosb
  test al,al
  jz .end
  cmp al,';'
  je .com
  cmp al,'#'
  je .com
  cmp al,'"'
  je .str
  cmp al,"'"
  jne .n
.str:
  mov dl,al
.s:
  cmp rdi,r12
  jae .big
  lodsb
  stosb
  test al,al
  jz .end
  cmp al,dl
  jne .s
  jmp .n
.com:
  cmp rdi,r12
  jae .big
  lodsb
  stosb
  test al,al
  jz .end
  cmp al,10
  jne .com
  jmp .n
.part:
  push rdi
  call assemble.ident           ; rdi start, rcx length
  mov rdx,rdi
  pop rdi
  call part_find
  jc .none
  push rsi
  mov rsi,[rax+PT_PTR]
  mov rcx,[rax+PT_LEN]
  lea rdx,[rdi+rcx]
  cmp rdx,r12
  jae .big1
  rep movsb
  mov al,10
  stosb
  pop rsi
  jmp .n
.end:
  mov byte [rdi],0
  dec rdi
  sub rdi,[XBUF]
  mov [xsrcn],rdi
  clc
  jmp .out
.none:
  str_rsi 'no part with this name'
  jmp .err
.big1:
  pop rsi
.big:
  str_rsi 'source too large'
.err:
  mov [xerrmsg],rsi
  mov rsi,rbx
  stc
.out:
  pop r12
  pop rbx
  ret

part_find:                      ; rdx, rcx = name -> rax entry, CF if absent. Preserves rsi rdi rcx rdx.
  push rsi
  push rdi
  push rbx
  lea rax,[parts]
  mov ebx,[nparts]
.l:
  test ebx,ebx
  jz .no
  cmp [rax+PT_NLEN],rcx
  jne .x
  push rcx
  mov rsi,rdx
  lea rdi,[rax+PT_NAME]
  repe cmpsb
  pop rcx
  je .yes
.x:
  add rax,PT_SIZE
  dec ebx
  jmp .l
.no:
  stc
  jmp .r
.yes:
  clc
.r:
  pop rbx
  pop rdi
  pop rsi
  ret

part_put:                       ; store XBUF as the part called tname. CF if out of room.
  lea rdx,[tname]
  mov rcx,[tnlen]
  call part_find
  jnc .have
  mov eax,[nparts]
  cmp eax,MAXPART
  jae .full
  inc dword [nparts]
  imul eax,PT_SIZE
  lea rdi,[parts]
  add rax,rdi
  mov [rax+PT_NLEN],rcx
  mov rsi,rdx
  lea rdi,[rax+PT_NAME]
  rep movsb
.have:
  mov rcx,[xsrcn]
  mov rdi,[ppos]
  lea rdx,[rdi+rcx]
  mov rsi,[PBUF]
  add rsi,PBUF_SIZE
  cmp rdx,rsi
  jae .full
  mov [ppos],rdx
  mov [rax+PT_PTR],rdi
  mov [rax+PT_LEN],rcx
  mov rsi,[XBUF]
  rep movsb
  clc
  ret
.full:
  stc
  ret

parts_reset:
  mov dword [nparts],0
  mov rax,[PBUF]
  mov [ppos],rax
  ret

jname:                          ; JSON string at rsi -> tname, tnlen. CF unless it is a valid name.
  cmp byte [rsi],'"'
  jne .bad
  inc rsi
  lea rdi,[tname]
  mov ecx,41
.l:
  lodsb
  test al,al
  jz .bad
  cmp al,'"'
  je .e
  stosb
  dec ecx
  jnz .l
.bad:
  stc
  ret
.e:
  mov byte [rdi],0
  lea rsi,[tname]
  sub rdi,rsi
  mov [tnlen],rdi
  jmp mkapp                     ; same alphabet

app_launch:                     ; run the assembled app until it returns or is stopped
  print `\n[starting, Ctrl+Q force-quits]\n`
  mov qword [secs],0
  call xrun
  proto SetAttribute,[CONOUT],7
  proto EnableCursor,[CONOUT],1
.drain:                         ; keys meant for the app must not answer our questions
  proto ReadKeyStroke,[CONIN],@keystroke
  test rax,rax
  jz .drain
  ret

keep_ask:                       ; offer to keep XBUF. CF if not kept; tname = its name.
  print `\nKeep this app? Type a name to keep it, or just Enter to discard it: `
  lea rdi,[inbuf]
  mov ecx,64
  xor edx,edx
  call readline
  test rax,rax
  jz .no
  lea rsi,[inbuf]
  call mkapp
  jnc .named
  print `use letters, digits, - and _ only\n`
  jmp keep_ask
.named:
  mov edx,1
  xor r8d,r8d
  call fopen
  jc .write
  proto FileClose,[fh]
  print `There is already an app with that name. Replace it? (y/n) `
  lea rdi,[inbuf+64]
  mov ecx,16
  xor edx,edx
  call readline
  mov al,[inbuf+64]
  or al,0x20
  cmp al,'y'
  jne keep_ask
.write:
  lea rsi,[p_apps]
  call mkdir
  lea rsi,[apath]
  mov rdi,[XBUF]
  mov rcx,[xsrcn]
  call fwrite
  jc .fail
  lea rsi,[inbuf]
  lea rdi,[tname]
  mov ecx,41
  rep movsb
  print `kept. Run it any time with /run `
  lea rsi,[tname]
  call puts
  mov eax,10
  call outc
  call flush
  clc
  ret
.fail:
  print `could not write it to the stick\n`
  jmp keep_ask
.no:
  stc
  ret

app_load:                       ; rsi = name -> XBUF, xsrcn. CF if there is no such app.
  call mkapp
  jc .r
  mov rdi,[XBUF]
  mov ecx,XBUF_SIZE-16
  call fread
  jc .r
  mov [xsrcn],rax
  mov rdi,[XBUF]
  mov byte [rdi+rax],0
.r: ret

cmd_run:                        ; rsi = name: run a kept app without involving the model
  call app_load
  jc cmd_none
  call assemble
  jc .bad
  call app_launch
  cmp dword [xhow],1
  jne .r
  print `\n[the app crashed]\n`
.r: ret
.bad:
  print `that app no longer loads\n`
  ret
cmd_none:
  print `no such app; /apps lists them\n`
  ret

cmd_drop:                       ; rsi = name
  call mkapp
  jc cmd_none
  call fdelete
  jc cmd_none
  print `deleted\n`
  ret

cmd_apps:
  lea rsi,[p_apps]
  lea rdi,[inbuf]
  mov ecx,4096
  mov edx,1
  call flist
  test rax,rax
  jz .none
  lea rsi,[inbuf]
  call puts
  print `\n/run NAME starts one, /drop NAME deletes it\n`
  ret
.none:
  print `nothing kept yet\n`
  ret

; ---- services for programs: r10 on entry points at this table (filled in at boot) ----
; Microsoft x64 convention, like the firmware.
%ifndef ARM
%macro service 1
%1:
  push rbx
  push rsi
  push rdi
  push r12
  cmp byte [xkill],0
  jne svc_kill
%endmacro
%endif
%ifdef ARM                      ; programs call with AAPCS: x0-x3 arrive as rcx rdx r8 r9
%macro service 1
%1:
  armenter 8192                 ; our stack for the service, below the program's
  push rbx
  push rsi
  push rdi
  push r12
  cmp byte [xkill],0
  jne svc_kill
%endmacro
%endif
svc_ret:
  pop r12
  pop rdi
  pop rsi
  pop rbx
  ret
svc_kill:                       ; Ctrl+Q was pressed: leave the program from here
  mov byte [xhow],3
  jmp xabort

service sv_print                ; rcx = ASCII/UTF-8 text, zero-terminated
  mov rsi,rcx
.l:
  movzx eax,byte [rsi]
  test al,al
  jz .e
  call uchar
  call outc
  jmp .l
.e:
  call flush
  jmp svc_ret

service sv_key                  ; rcx = milliseconds to wait, -1 forever -> eax = scan<<16 | char, 0 none
  mov r12,rcx
.l:
  cmp byte [xkill],0
  jne svc_kill
  proto ReadKeyStroke,[CONIN],@keystroke
  test rax,rax
  jz .got
  test r12,r12
  jz .none
  js .wait
  dec r12
  bs Stall,1000
  jmp .l
.wait:
  mov rax,[CONIN]
  lea rsi,[rax+16]
  bs WaitForEvent,1,rsi,@evidx
  jmp .l
.got:
  mov eax,[keystroke]
  rol eax,16
  cmp ax,8
  jne .k
  movzx eax,ax                  ; backspace is always plain 8...
.k:
  cmp eax,0x80000
  jne svc_ret                   ; ...even when a serial terminal sends it as Delete
  mov eax,8
  jmp svc_ret
.none:
  xor eax,eax
  jmp svc_ret

service sv_load                 ; rcx = document name, rdx = buffer, r8 = room -> rax = bytes or -1
  mov rsi,rcx
  mov rbx,rdx
  mov r12,r8
  call mkdoc
  jc svc_bad
  mov rdi,rbx
  mov rcx,r12
  call fread
  jc svc_bad
  jmp svc_ret
svc_bad:
  or rax,-1
  jmp svc_ret

service sv_save                 ; rcx = document name, rdx = data, r8 = length -> rax = 0 or -1
  mov rsi,rcx
  mov rbx,rdx
  mov r12,r8
  call mkdoc
  jc svc_bad
  lea rsi,[p_docs]
  call mkdir
  lea rsi,[apath]
  mov rdi,rbx
  mov rcx,r12
  call fwrite
  jc svc_bad
  xor eax,eax
  jmp svc_ret

service sv_list                 ; rcx = buffer, rdx = room (>= 100) -> rax = length; names end in spaces
  mov rdi,rcx
  mov rcx,rdx
  lea rsi,[p_docs]
  xor edx,edx
  call flist
  jmp svc_ret

service sv_goto                 ; rcx = column, rdx = row, from 0
  mov rsi,rcx
  mov rdi,rdx
  proto SetCursorPosition,[CONOUT],rsi,rdi
  jmp svc_ret

service sv_clear
  proto ClearScreen,[CONOUT]
  jmp svc_ret

uchar:                          ; UTF-8 at rsi -> eax (BMP), rsi advanced
  movzx eax,byte [rsi]
  inc rsi
  cmp al,0xC0
  jb .r
  dec rsi
  call jchar
  cmp eax,0xFFFF
  jbe .r
  mov eax,'?'
.r: ret

svc_init:
  lea rdi,[svct]
%macro svc 1
  lea rax,[%1]
  stosq
%endmacro
  svc sv_print
  svc sv_key
  svc sv_load
  svc sv_save
  svc sv_list
  svc sv_goto
  svc sv_clear
  ; Ctrl+Q, as USB keyboards and as serial terminals report it
  mov rax,[ST]
  mov rsi,[rax+40]
  bs HandleProtocol,rsi,@g_inex,@inex
  test rax,rax
  jnz .r
  proto RegisterKeyNotify,[inex],@kq1,@on_quit,@khnd
  proto RegisterKeyNotify,[inex],@kq2,@on_quit,@khnd
  proto RegisterKeyNotify,[inex],@kq3,@on_quit,@khnd
.r: ret
on_quit:
%ifdef ARM
  armenter 1024
%endif
  mov byte [xkill],1
  xor eax,eax
  ret
align 4
kq1: dw 0,17
  dd 0,0
kq2: dw 0,'q'
  dd 0x80000008,0
kq3: dw 0,'q'
  dd 0x80000004,0
