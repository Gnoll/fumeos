; ---- files on the volume we booted from: \fumeos.key, \apps\NAME.hex, \docs\NAME ----
fs_open:                        ; -> [fdir], rax status
  bs HandleProtocol,[IMG],@g_loaded,@fsp
  test rax,rax
  jnz .r
  mov rsi,[fsp]
  bs HandleProtocol,[rsi+24],@g_fs,@fsp
  test rax,rax
  jnz .r
  proto OpenVolume,[fsp],@fdir
.r: ret

fopen:                          ; rsi = asciz path, rdx = mode, r8 = attributes -> [fh], CF on failure
  push rbx
  push r12
  mov rbx,rdx
  mov r12,r8
  lea rdi,[wpath]
  xor eax,eax
.w:
  lodsb
  stosw
  test al,al
  jnz .w
  call fs_open
  test rax,rax
  jnz .bad
  proto FileOpen,[fdir],@fh,@wpath,rbx,r12
  mov rbx,rax
  proto FileClose,[fdir]
  test rbx,rbx
  jnz .bad
  clc
  jmp .out
.bad:
  stc
.out:
  pop r12
  pop rbx
  ret

fread:                          ; rsi = path, rdi = buffer, rcx = room -> rax = bytes, CF on failure
  push rbx
  mov rbx,rdi
  mov [fsz],rcx
  mov edx,1
  xor r8d,r8d
  call fopen
  jc .r
  proto FileRead,[fh],@fsz,rbx
  mov rbx,rax
  proto FileClose,[fh]
  mov rax,[fsz]
  neg rbx                       ; CF if the status was nonzero
.r:
  pop rbx
  ret

fdelete:                        ; rsi = path. CF if it was not there.
  mov edx,3
  xor r8d,r8d
  call fopen
  jc .r
  proto FileDelete,[fh]
  clc
.r: ret

fwrite:                         ; rsi = path, rdi = data, rcx = length. Replaces. CF on failure.
  push rbx
  push r12
  push r13
  mov rbx,rdi
  mov r12,rsi
  mov r13,rcx
  call fdelete
  mov rsi,r12
  mov rdx,ERR|3
  xor r8d,r8d
  call fopen
  jc .r
  mov [fsz],r13
  proto FileWrite,[fh],@fsz,rbx
  mov rbx,rax
  proto FileClose,[fh]
  or rbx,rax
  mov rax,[fsz]
  xor rax,r13                   ; a short write is a failure too
  or rbx,rax
  neg rbx
.r:
  pop r13
  pop r12
  pop rbx
  ret

mkdir:                          ; rsi = path
  mov rdx,ERR|3
  mov r8d,0x10
  call fopen
  jc .r
  proto FileClose,[fh]
.r: ret

; List a directory: rsi = path, rdi = output, rcx = room, rdx = 1 for apps of this machine only.
; Names end in spaces; an app's suffix is dropped.
; -> rax = bytes written (zero-terminated)
flist:
  push rbx
  push r12
  push r13
  mov rbx,rdi
  mov r12,rdi
  lea r13,[rdi+rcx-80]
  mov [fapps],rdx
  mov edx,1
  xor r8d,r8d
  call fopen
  jc .end
.next:
  mov qword [fsz],1024
  proto FileRead,[fh],@fsz,@finfo
  test rax,rax
  jnz .close
  cmp qword [fsz],0
  je .close
  test byte [finfo+72],0x10     ; directories, "." and ".." included
  jnz .next
  cmp r12,r13
  jae .close
  lea rsi,[finfo+80]
  mov rdi,r12
  mov ecx,64
.c:
  lodsw
  test ax,ax
  jz .e
  cmp ax,127
  jae .next                     ; not a name our programs can type
  stosb
  dec ecx
  jnz .c
.e:
  cmp qword [fapps],0
  je .keep
  lea rax,[rdi-4]
  cmp rax,r12
  jbe .next
  mov eax,[rdi-4]
  or eax,0x20202000
  cmp eax,[sfx_hex]
  jne .next                     ; another machine's app, or no app at all
  sub rdi,4
.keep:
  mov al,' '
  stosb
  mov r12,rdi
  jmp .next
.close:
  proto FileClose,[fh]
.end:
  mov byte [r12],0
  mov rax,r12
  sub rax,rbx
  pop r13
  pop r12
  pop rbx
  ret

; Build a path in apath from an asciz name. CF if the name is not 1-40 of A-Z a-z 0-9 - _ .
mkapp:                          ; rsi -> \apps\NAME.hex
  mov rax,'\apps\'
  lea rdx,[sfx_hex]
  jmp mkpath
mkdoc:                          ; rsi -> \docs\NAME
  mov rax,'\docs\'
  lea rdx,[sfx_hex+4]
mkpath:
  lea rdi,[apath]
  mov [rdi],rax
  add rdi,6
  cmp byte [rsi],'.'
  je .bad
  mov ecx,41
.c:
  lodsb
  test al,al
  jz .e
  cmp al,'-'
  je .ok
  cmp al,'.'
  je .ok
  cmp al,'_'
  je .ok
  cmp al,'0'
  jb .bad
  cmp al,'9'
  jbe .ok
  mov ah,al
  or ah,0x20
  cmp ah,'a'
  jb .bad
  cmp ah,'z'
  ja .bad
.ok:
  stosb
  dec ecx
  jnz .c
.bad:
  stc
  ret
.e:
  cmp ecx,41
  je .bad
  mov eax,[rdx]
  stosd
  mov byte [rdi],0
  lea rsi,[apath]
  clc
  ret
%ifdef ARM
sfx_hex: db '.a64',0,0,0,0          ; apps are machine code: one suffix per machine
%else
sfx_hex: db '.hex',0,0,0,0
%endif
p_apps: db '\apps',0
p_docs: db '\docs',0
p_key:  db '\fumeos.key',0
p_net:  db '\fumeos.net',0         ; address/prefix gateway, typed in when DHCP fails

key_load:
  mov qword [keylen],0
  lea rsi,[p_key]
  lea rdi,[apikey]
  mov ecx,255
  call fread
  jc .r
  ; the file may have been dropped there by hand: stop at the first blank
  lea rsi,[apikey]
  mov rcx,rax
  xor eax,eax
.t:
  cmp rax,rcx
  jae .z
  cmp byte [rsi+rax],' '
  jbe .z
  inc rax
  jmp .t
.z:
  mov byte [rsi+rax],0
  mov [keylen],rax
.r: ret

key_clear:                      ; forget the key, in memory and on disk
  mov qword [keylen],0
  lea rsi,[p_key]
  jmp fdelete

key_save:
  mov byte [keynew],0
  lea rsi,[p_key]
  lea rdi,[apikey]
  mov rcx,[keylen]
  call fwrite
  jc .bad
  print `key saved to \\fumeos.key on the boot volume (plain text)\n`
  ret
.bad:
  print `could not save the key; it will be asked for again next boot\n`
  ret
