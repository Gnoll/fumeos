; ---- networking: the firmware's TCP, our own DNS, TLS and HTTP on top ----
%macro nfail 1+                 ; return CF=1 with a reason
  call %%o
  db %1,0
%%o:
  pop qword [neterr]
  mov byte [ntrans],0
  stc
  ret
%endmacro
%macro nsoft 1+                 ; the same, for a failure that trying again may cure
  call %%o
  db %1,0
%%o:
  pop qword [neterr]
  mov byte [ntrans],1
  stc
  ret
%endmacro

find_tcp:                       ; handles offering TCP -> [nh],[hbuf], rax status
  bs LocateHandleBuffer,2,@g_tcpsb,0,@nh,@hbuf
  ret

net_init:                       ; CF on failure
  push rbx
  push r12
  push r13
  bs CreateEvent,0,0,0,0,@evc
  bs CreateEvent,0,0,0,0,@evio
  bs CreateEvent,0x80000000,0,0,0,@evt
  rdtsc
  mov [lport],ax
  print `network: `
  call find_tcp
  test rax,rax
  jz .have
  ; fast boot may have skipped the NIC: bind every driver to everything, look again
  bs LocateHandleBuffer,0,0,0,@nh,@hbuf
  test rax,rax
  jnz .nonet
  xor ebx,ebx
.conn:
  mov rax,[hbuf]
  mov rsi,[rax+rbx*8]
  bs ConnectController,rsi,0,0,1
  inc rbx
  cmp rbx,[nh]
  jb .conn
  call find_tcp
  test rax,rax
  jz .have
.nonet:
  print `this firmware offers no TCP on any network card.\nEnable the UEFI network stack (often under PXE) in setup.\n`
  jmp .fail

.have:
  mov r12d,300                  ; 30 s
.poll:
  xor ebx,ebx
.nic:
  mov rax,[hbuf]
  mov r13,[rax+rbx*8]
  bs HandleProtocol,r13,@g_ip4cfg,@ipcfg
  test rax,rax
  jnz .next
  mov qword [ipsz],1024
  proto IpGetData,[ipcfg],0,@ipsz,@ipinfo
  test rax,rax
  jnz .dhcp
  cmp dword [ipinfo+104],0
  jne .up
.dhcp:
  cmp r12d,300                  ; first pass: no address yet, so (re)start DHCP
  jne .next
  mov dword [policy],0
  proto IpSetData,[ipcfg],1,4,@policy
  mov dword [policy],1
  proto IpSetData,[ipcfg],1,4,@policy
.next:
  inc rbx
  cmp rbx,[nh]
  jb .nic
  bs Stall,100000
  dec r12d
  jnz .poll
  print `no address from DHCP; is the cable in?\n`
.fail:
  stc
  jmp .out
.up:
  xor ebx,ebx
.ip:
  lea rsi,[ipinfo+104]
  movzx eax,byte [rsi+rbx]
  call putdec
  inc ebx
  cmp ebx,4
  je .ipd
  mov eax,'.'
  call outc
  jmp .ip
.ipd:
  mov eax,10
  call outc
  call flush
  bs HandleProtocol,r13,@g_tcpsb,@tcpsb
  test rax,rax
  jnz .fail
  mov qword [ipsz],64           ; DNS servers, if DHCP named any
  proto IpGetData,[ipcfg],4,@ipsz,@dnsip
  clc
.out:
  pop r13
  pop r12
  pop rbx
  ret

; ---- TCP ----
wait_ev:                        ; rsi=event, rcx=seconds. CF on timeout or Esc.
  imul rcx,10000000
  mov rdi,rcx
  bs SetTimer,[evt],2,rdi
.l:
  proto TcpPoll,[tcp]
  bs CheckEvent,rsi
  test rax,rax
  jz .ok
  proto ReadKeyStroke,[CONIN],@keystroke
  test rax,rax
  jnz .t
  cmp word [keystroke],23
  jne .t
  nfail 'cancelled'
.t:
  call tick
  bs CheckEvent,[evt]
  test rax,rax
  jnz .l
  nsoft 'timed out'
.ok:
  clc
  ret

tcp_open:                       ; eax = IPv4 address, ecx = port. CF on failure.
  mov [tcfg+2+12],eax
  mov [tcfg+2+16],cx
  mov ax,[lport]                ; the firmware would reuse one port, colliding with the
  inc ax                        ; connection we just dropped: walk 49152-65535 instead
  or ax,0xC000
  mov [lport],ax
  mov [tcfg+2+10],ax
  mov byte [tcfg+1],64          ; TTL
  mov byte [tcfg+2],1           ; our default address
  mov byte [tcfg+2+18],1        ; active open
  xor eax,eax
  mov [rxn],rax
  mov [child],rax
  bs CheckEvent,[evc]           ; clear anything stale
  bs CheckEvent,[evio]
  proto CreateChild,[tcpsb],@child
  test rax,rax
  jnz .bad0
  bs HandleProtocol,[child],@g_tcp,@tcp
  test rax,rax
  jnz .bad
  proto TcpConfigure,[tcp],@tcfg
  test rax,rax
  jnz .bad
  mov rax,[evc]
  mov [ctok],rax
  proto TcpConnect,[tcp],@ctok
  test rax,rax
  jnz .bad
  mov rsi,[evc]
  mov ecx,20
  call wait_ev
  jc .undo
  cmp qword [ctok+8],0
  je wait_ev.ok
.bad:
  call tcp_close
.bad0:
  nsoft 'could not connect'
.undo:
  call tcp_close
  stc
  ret

tcp_close:                      ; drops the connection and anything outstanding
  cmp qword [child],0
  je .r
  proto TcpConfigure,[tcp],0
  proto DestroyChild,[tcpsb],[child]
  mov qword [child],0
.r: ret

tcp_send:                       ; rsi, rcx
  mov [txd+24],rsi
  mov [txd+4],ecx
  mov [txd+16],ecx
  mov dword [txd+8],1
  mov byte [txd],1              ; push
  lea rdx,[txd]
  mov [iotok+16],rdx
  mov rax,[evio]
  mov [iotok],rax
  proto TcpTransmit,[tcp],@iotok
  test rax,rax
  jnz tcp_lost
  mov rsi,[evio]
  mov ecx,60
  call wait_ev
  jc .r
  cmp qword [iotok+8],0
  jne tcp_lost
.r: ret
tcp_lost:
  nsoft 'the connection was closed early'

rx_need:                        ; have at least rcx bytes in rxb
  push rbx
  mov rbx,rcx
.l:
  cmp [rxn],rbx
  jae .ok
  lea rax,[rxb]
  add rax,[rxn]
  mov [rxd+24],rax
  mov eax,RX_SIZE
  sub eax,[rxn]
  mov [rxd+4],eax
  mov [rxd+16],eax
  mov dword [rxd+8],1
  lea rax,[rxd]
  mov [iotok+16],rax
  mov rax,[evio]
  mov [iotok],rax
  proto TcpReceive,[tcp],@iotok
  test rax,rax
  jnz .lost
  mov rsi,[evio]
  mov ecx,300                   ; the model may think for a while; the API sends pings
  call wait_ev
  jc .r
  cmp qword [iotok+8],0
  jne .lost
  mov eax,[rxd+4]
  add [rxn],rax
  jmp .l
.ok:
  clc
.r:
  pop rbx
  ret
.lost:
  pop rbx
  jmp tcp_lost

rx_drop:                        ; discard the first rcx bytes of rxb
  lea rdi,[rxb]
  lea rsi,[rdi+rcx]
  sub [rxn],rcx
  mov rcx,[rxn]
  rep movsb
  ret

; ---- DNS: one A query over TCP, so no second transport is needed ----
resolve:                        ; -> [hostip], CF on failure
%ifdef ADDR
  mov dword [hostip],ADDR
%endif
  cmp dword [hostip],0
  jne .have
  mov eax,[dnsip]
  test eax,eax
  jz .public
  call .ask
  jnc .have
.public:
  mov eax,0x01010101            ; the DHCP server's resolver may not speak TCP
  call .ask
  jnc .have
  nsoft 'could not look up the API host'
.have:
  clc
  ret
.ask:
  mov ecx,53
  call tcp_open
  jc .r
  lea rdi,[txb]
  add rdi,2                     ; id, recursion desired, one question
  mov dword [rdi],0x00016D66
  mov dword [rdi+4],0x00000100
  mov dword [rdi+8],0
  add rdi,12
  mov rsi,[host]
.lab:
  mov rdx,rdi                   ; length byte
  inc rdi
.ch:
  lodsb
  cmp al,'.'
  je .lend
  test al,al
  jz .lend
  stosb
  jmp .ch
.lend:
  lea rcx,[rdi-1]
  sub rcx,rdx
  mov [rdx],cl
  test al,al
  jnz .lab
  mov byte [rdi],0
  mov dword [rdi+1],0x01000100  ; type A, class IN
  add rdi,5
  lea rsi,[txb]
  mov rcx,rdi
  sub rcx,rsi
  lea eax,[rcx-2]
  xchg al,ah
  mov [rsi],ax
  call tcp_send
  jc .x
  mov ecx,2
  call rx_need
  jc .x
  movzx ecx,word [rxb]
  xchg cl,ch
  cmp ecx,4096
  ja .x
  cmp ecx,12
  jb .x
  add ecx,2
  push rcx
  call rx_need
  pop rcx
  jc .x
  lea rsi,[rxb+2]
  lea r10,[rxb-11]
  add r10,rcx          ; room for a fixed record header must remain
  mov ax,[rsi+6]
  xchg al,ah
  movzx r8d,ax                  ; answers
  add rsi,12
  call .name
  add rsi,4
.ans:
  dec r8d
  js .x
  call .name
  cmp rsi,r10
  jae .x
  movzx ecx,word [rsi+8]
  xchg cl,ch
  cmp dword [rsi],0x01000100
  je .a
  lea rsi,[rsi+rcx+10]
  jmp .ans
.a:
  cmp ecx,4
  jne .x
  mov eax,[rsi+10]
  mov [hostip],eax
  call tcp_close
  clc
  ret
.x:
  call tcp_close
  stc
.r: ret
.name:                          ; skip a possibly compressed name
  cmp rsi,r10
  jae .nr
  movzx eax,byte [rsi]
  inc rsi
  test eax,eax
  jz .nr
  cmp eax,0xC0
  jae .ptr
  add rsi,rax
  jmp .name
.ptr:
  inc rsi
.nr: ret

%include "tls.inc"

; ---- HTTP/1.1 ----
; rsi=path; rdi=body (0: GET), rcx=length; rdx=byte sink for a 200 response.
; rax = 0: [rdata] is the status code; other statuses' bodies land in RESP.
; rax = 1: [neterr] says what went wrong.
http_do:
  push rbx
  push r12
  push r13
  mov rbx,rsi
  mov r12,rdi
  mov r13,rcx
  mov [sink],rdx
  xor eax,eax
  mov [rdata],rax
  mov [hdone],rax
  mov [chunked],rax
  mov [haslen],rax
  mov [left],rax
  mov [ckst],rax
  mov [respn],rax
  mov [linen],rax
  mov byte [ckst],4
  mov [phase],rax
  call busy_start
  call resolve
  jc .fail
  call tls_open
  jc .fail
  push qword [wp]               ; request head
  lea rax,[head]
  mov [wp],rax
  test r12,r12
  jnz .post
  emit 'GET '
  jmp .path
.post:
  emit 'POST '
.path:
  mov rsi,rbx
  call wstr
  emit {' HTTP/1.1',13,10,'Host: '}
  mov rsi,[host]
  call wstr
  emit {13,10,'User-Agent: fumeos/0.1',13,10,'Connection: close',13,10}
  cmp qword [oai],0
  jne .bearer
  emit {'anthropic-version: 2026-10-21',13,10,'x-api-key: '}
  jmp .key
.bearer:
  emit 'Authorization: Bearer '
.key:
  lea rsi,[apikey]
  call wstr
  test r12,r12
  jz .endh
  emit {13,10,'Content-Type: application/json',13,10,'Content-Length: '}
  mov rax,r13
  call wdec
.endh:
  emit {13,10,13,10}
  mov rcx,[wp]
  pop qword [wp]
  lea rsi,[head]
  sub rcx,rsi
  mov al,23
  call tls_send
  jc .fail
  test r12,r12
  jz .read
  mov rsi,r12
  mov rcx,r13
  mov al,23
  call tls_send
  jc .fail
.read:
  cmp byte [hdone],0
  jne .ok
  call tls_next                 ; al=type rsi rcx
  jc .fail
  cmp al,22                     ; session tickets
  je .read
  cmp al,23
  jne .fail
  call feed
  jmp .read
.ok:
  call tcp_close
  xor eax,eax
  jmp .ret
.fail:
  call tcp_close
  mov dword [hostip],0          ; look the name up afresh next time
  mov eax,1
.ret:
  call busy_end
  mov rdx,[RESP]
  mov rcx,[respn]
  mov word [rdx+rcx],0
  pop r13
  pop r12
  pop rbx
  ret

wdec:                           ; rax in decimal to [wp]
  xor edx,edx
  mov ecx,10
  div rcx
  push rdx
  test rax,rax
  jz .d
  call wdec
.d:
  pop rax
  add al,'0'
  mov rdi,[wp]
  stosb
  mov [wp],rdi
  ret

ieq:                            ; ZF if rsi starts with lowercase asciz rdi, ignoring case
  mov al,[rdi]
  test al,al
  jz .r
  mov dl,[rsi]
  cmp dl,'A'
  jb .c
  cmp dl,'Z'
  ja .c
  or dl,0x20
.c:
  cmp al,dl
  jne .r
  inc rsi
  inc rdi
  jmp ieq
.r: ret

atoi:                           ; decimal at rsi -> rax
  xor eax,eax
.l:
  movzx edx,byte [rsi]
  sub edx,'0'
  cmp edx,9
  ja .r
  lea rax,[rax+rax*4]
  lea rax,[rdx+rax*2]
  inc rsi
  jmp .l
.r: ret

feed:                           ; rsi, rcx: undo framing, pass body bytes to the sink
  test rcx,rcx
  jz .r
  cmp qword [hdone],0
  jne .r
  lodsb
  dec rcx
  cmp byte [ckst],4
  je .head
  cmp byte [chunked],0
  jne .ck
  call [sink]
  cmp byte [haslen],0
  je feed
  dec qword [left]
  jnz feed
.fin:
  mov byte [hdone],1
.r: ret
.ck:
  mov edx,[ckst]                ; 0 size, 1 data, 2 after data, 3 chunk extension, 4 header
  cmp edx,1
  jb .size
  je .data
  cmp al,10
  jne feed
  cmp edx,3
  je .eol
  mov dword [ckst],0
  jmp feed
.data:
  call [sink]
  dec qword [left]
  jnz feed
  mov dword [ckst],2
  jmp feed
.size:
  cmp al,10
  je .eol
  call hexval
  jc .ext
  shl qword [left],4
  add [left],rax
  jmp feed
.ext:
  mov dword [ckst],3
  jmp feed
.eol:
  cmp qword [left],0
  je .fin
  mov dword [ckst],1
  jmp feed

.head:                          ; collect one header line in head
  mov rdx,[linen]
  lea rdi,[head]
  cmp al,13
  je feed
  cmp al,10
  je .hl
  cmp rdx,HEAD_SIZE-2
  jae feed
  mov [rdi+rdx],al
  inc qword [linen]
  jmp feed
.hl:
  mov byte [rdi+rdx],0
  mov qword [linen],0
  push rsi
  push rcx
  test rdx,rdx
  jz .blank
  cmp dword [rdata],0
  jne .field
  lea rsi,[head+9]              ; "HTTP/1.1 200"
  call atoi
  mov [rdata],eax
  jmp .hn
.field:
  lea rsi,[head]
  lea rdi,[n_te]
  call ieq
  jne .f2
  mov byte [chunked],1
.f2:
  lea rsi,[head]
  lea rdi,[n_cl]
  call ieq
  jne .hn
  mov byte [haslen],1
.sp:
  lodsb
  cmp al,' '
  je .sp
  dec rsi
  call atoi
  mov [left],rax
.hn:
  pop rcx
  pop rsi
  jmp feed
.blank:
  mov eax,[rdata]
  cmp eax,200
  jb .interim                   ; 1xx: the real status line follows
  mov dword [ckst],0
  cmp eax,200
  je .b2
  lea rax,[sink_resp]
  mov [sink],rax
.b2:
  cmp byte [haslen],0
  je .hn
  cmp qword [left],0
  jne .hn
  mov byte [hdone],1
  jmp .hn
.interim:
  mov dword [rdata],0
  jmp .hn
n_te: db 'transfer-encoding: chunked',0
n_cl: db 'content-length:',0

sink_resp:                      ; collect into RESP
  mov rdx,[respn]
  cmp rdx,RESP_SIZE-8
  jae .r
  mov rdi,[RESP]
  mov [rdi+rdx],al
  inc qword [respn]
.r: ret

net_retry:                      ; a request failed. CF clear: it was the network, we waited, try again
  cmp byte [ntrans],0           ; CF set: give up (said nothing; http_report explains)
  je .no
  cmp qword [ntries],4
  jae .no
  inc qword [ntries]
  push rbx
  mov rbx,[ntries]
  imul rbx,20                   ; 2, 4, 6, 8 seconds, with the timer showing
  call busy_start
.nap:
  bs Stall,100000
  call tick
  dec rbx
  jnz .nap
  call busy_end
  pop rbx
  clc
  ret
.no:
  stc
  ret

http_report:                    ; rax = http_do's result: explain a failure
  test rax,rax
  jnz .net
  print `HTTP `
  mov eax,[rdata]
  call putdec
  print `: `
  mov rsi,[RESP]
  key 'error'
  jc .nl
  push rsi
  key 'code'                    ; OpenAI quotes a refused key back: say it plainly instead
  jc .msg
  isstr 'invalid_api_key'
  jne .msg
  pop rsi
  print `invalid API key`
  jmp .nl
.msg:
  pop rsi
  key 'message'
  jc .nl
  call putj
  jmp .nl
.net:
  print `connection failed: `
  mov rsi,[neterr]
  call puts
.nl:
  mov eax,10
  call outc
  jmp flush
