; ---- conversation ----
hist_reset:                     ; REQ = everything up to the (empty) messages array
  mov rax,[REQ]
  mov [wp],rax
  emit '{"max_tokens":64000,"stream":true,"cache_control":{"type":"ephemeral"},"tools":'
  lea rsi,[tools]
  call wraw
  emit ',"system":"'
  lea rsi,[prompt]
  mov ecx,prompt_len
  xor edx,edx
  call wesc
  emit '","messages":['
  mov rax,[wp]
  mov [rend],rax
  mov [hbase],rax
  ret

wcomma:                         ; ',' unless at the start of an array
  mov rdi,[wp]
  cmp byte [rdi-1],'['
  je .r
  mov byte [rdi],','
  inc qword [wp]
.r: ret

choose_model:                   ; eax: 0 chosen, 1 key rejected, 2 other failure
  push rbx
  push r12
  mov qword [ntries],0
.req:
  lea rsi,[url_models]
  xor edi,edi
  xor ecx,ecx
  lea rdx,[sink_resp]
  call http_do
  test rax,rax
  jz .http
  call net_retry                ; a network hiccup: quietly once more
  jnc .req
  jmp .bad
.http:
  cmp dword [rdata],H200
  je .ok
.bad:
  call http_report
  mov eax,2
  cmp dword [rdata],H401
  jne .ret
  call key_clear
  mov eax,1
  jmp .ret
.ok:
  cmp byte [keynew],0
  je .list
  call key_save
.list:
  mov rsi,[RESP]
  key 'data'
  jc .empty
  inc rsi                       ; into the array
  xor ebx,ebx
  mov eax,10
  call outc
.item:
  call jws
  cmp al,'{'
  jne .ask
  cmp ebx,128
  jae .ask
  mov r12,rsi
  key 'id'
  jc .skip
  lea rax,[mlist]
  mov [rax+rbx*8],r12
  inc ebx
  mov eax,' '
  call outc
  cmp ebx,10
  jae .two
  call outc
.two:
  mov eax,ebx
  call putdec
  mov eax,' '
  call outc
  call outc
  call putj
  mov eax,10
  call outc
.skip:
  mov rsi,r12
  call jskip
  call jws
  cmp al,','
  jne .ask
  inc rsi
  jmp .item
.empty:
  xor ebx,ebx
.ask:
  test ebx,ebx
  jnz .ask1
  print `no models available to this key\n`
  mov eax,2
  jmp .ret
.ask1:
  print `model number: `
  lea rdi,[inbuf]
  mov ecx,16
  xor edx,edx
  call readline
  lea rsi,[inbuf]
  call atoi
  dec rax
  cmp rax,rbx
  jae .ask1
  lea rcx,[mlist]
  mov r12,[rcx+rax*8]
  mov qword [adapt],0           ; only models that say so get a thinking setting
  mov rsi,r12
  key 'capabilities'
  jc .noadapt
  key 'thinking'
  jc .noadapt
  key 'types'
  jc .noadapt
  key 'adaptive'
  jc .noadapt
  key 'supported'
  jc .noadapt
  cmp dword [rsi],'true'
  jne .noadapt
  inc qword [adapt]
.noadapt:
  mov rsi,r12
  key 'id'
  lea rdi,[model]
  inc rsi
  mov ecx,128
.cp:
  lodsb
  cmp al,'"'
  je .cpd
  stosb
  dec ecx
  jnz .cp
.cpd:
  mov byte [rdi],0
  print `using `
  lea rsi,[model]
  call puts
  mov eax,10
  call outc
  call flush
  xor eax,eax
.ret:
  pop r12
  pop rbx
  ret

chat_turn:                      ; user text in inbuf, rax = length
  push rbx
  mov rbx,rax
  mov rax,[rend]
  mov [turn],rax
  mov rdx,[REQ]
  add rdx,REQ_SIZE*3/4
  cmp rax,rdx
  jb .room
  print `conversation too long: /new\n`
  pop rbx
  ret
.room:
  mov [wp],rax
  call wcomma
  emit '{"role":"user","content":['
  lea rsi,[p_apps]              ; remind the model what is already on the stick
  lea rdi,[rbuf]
  mov ecx,4096
  mov edx,1
  call flist
  test rax,rax
  jz .noapps
  emit '{"type":"text","text":"[Kept apps on this machine: '
  lea rsi,[rbuf]
  call wstr
  emit ']"},'
.noapps:
  mov qword [tries],0
  mov qword [ntries],0
  mov qword [paused],0
  mov qword [pauses],0
  emit '{"type":"text","text":"'
  lea rsi,[inbuf]
  mov rcx,rbx
  xor edx,edx
  call wesc
  emit '"}]}'
  mov rax,[wp]
  mov [rend],rax
.loop:
  call ask
  test eax,eax                  ; CF/ZF: nonzero = run tools and continue
  jz .r
  cmp eax,2                     ; 2: ask again as things stand
  je .loop
  mov qword [tries],0
  mov qword [ntries],0
  mov qword [paused],0
  mov qword [pauses],0
  call run_tools
  jmp .loop
.r:
  pop rbx
  ret

chat_resume:                    ; carry on with the conversation as it stands
  push rbx
  mov qword [tries],0
  mov qword [ntries],0
  mov qword [paused],0
  mov qword [pauses],0
  jmp chat_turn.loop

; One request. Streams the reply into ABUF, then appends it to the history.
; Until it has arrived whole the history is untouched, so any failure can be retried
; by simply talking again. eax=1 if tools must run.
ask:
  mov rax,[rend]
  mov [wp],rax
  emit '],"model":"'
  lea rsi,[model]
  call wstr
  emit '"'
  cmp qword [adapt],0
  je .plain
  emit ',"thinking":{"type":"adaptive","display":"summarized"}'
.plain:
  emit '}'
  mov rcx,[wp]
  mov rax,[ABUF]
  mov byte [rax],'['
  inc rax
  mov [wp],rax
  xor eax,eax
  mov [stop],rax
  mov [kind],rax
  mov [thk],rax
  mov rdi,[REQ]
  sub rcx,rdi
  lea rsi,[url_msgs]
  lea rdx,[sink_sse]
  call http_do
  push rax
  call think_end
  mov eax,10
  call outc
  call flush
  pop rax
  test rax,rax
  jz .http
  call net_retry                ; a network hiccup: nothing is lost, quietly ask again
  jc .fail
  mov eax,2
  ret
.http:
  mov ecx,[rdata]
  cmp ecx,H200
  je .got
  cmp ecx,H400                  ; a malformed or oversized request would fail forever
  jne .not400
  call web_refused              ; unless it is only the web tools this key may not use
  mov eax,0                     ; the report below wants rax=0 for an HTTP error; flags kept
  jc .undo
  print `[web search is off for this API key; carrying on without it]\n`
  mov eax,2
  ret
.not400:
  cmp ecx,H413
  je .undo
  cmp ecx,429                   ; busy or broken for the moment: wait, then try again
  je .again
  cmp ecx,500
  jb .fail
.again:
  cmp qword [tries],4
  jae .fail
  inc qword [tries]
  xor eax,eax
  call http_report
  print `[retrying]\n`
  push rbx
  mov rbx,[tries]
  imul rbx,40
  call busy_start
.nap:
  bs Stall,100000
  call tick
  dec rbx
  jnz .nap
  call busy_end
  pop rbx
  mov eax,2
  ret
.undo:
  mov rdx,[turn]
  mov [rend],rdx
.fail:
  call http_report
.zero:
  xor eax,eax
  ret
.got:
  cmp qword [stop],0
  jne .whole
  print `[reply was cut short]\n`
  jmp .zero
.whole:
  cmp qword [stop],4
  jne .notref
  print `[the model declined; that message was dropped from the conversation]\n`
  mov rdx,[turn]
  mov [rend],rdx
  jmp .zero
.notref:
  cmp qword [stop],3
  jne .keep
  print `[output limit reached]\n`
  cmp qword [kind],1            ; half a tool call is useless; half a text is not
  je .keep
  cmp qword [tries],2           ; tell the model and let it carry on in smaller pieces
  jae .zero
  inc qword [tries]
  mov rax,[rend]
  mov [wp],rax
  emit ',{"role":"user","content":[{"type":"text","text":"[Automatic note: your last reply hit the output limit and was discarded. Continue with smaller parts.]"}]}'
  mov rax,[wp]
  mov [rend],rax
  mov eax,2
  ret
.keep:
  mov rdi,[wp]
  mov rax,[ABUF]
  inc rax
  cmp rdi,rax
  je .zero                      ; nothing said
  mov word [rdi],']'
  mov rax,[rend]
  cmp qword [paused],0
  je .newmsg
  sub rax,2                     ; reopen the paused reply: drop its "]}" and carry on inside it
  mov [wp],rax
  emit ','
  mov rsi,[ABUF]
  inc rsi
  call wstr
  jmp .endmsg
.newmsg:
  mov [wp],rax
  emit ',{"role":"assistant","content":'
  mov rsi,[ABUF]
  call wstr
.endmsg:
  emit '}'
  mov rax,[wp]
  mov [rend],rax
  mov qword [paused],0
  cmp qword [stop],5
  jne .done
  cmp qword [pauses],8          ; a turn that keeps pausing: stop asking
  jae .zero
  inc qword [pauses]
  mov qword [paused],1
  mov eax,2
  ret
.done:
  xor eax,eax
  cmp qword [stop],1
  sete al
  ret

run_tools:                      ; execute every tool_use in ABUF, append the results
  push rbx
  call jrn_save
  mov rax,[rend]
  mov [wp],rax
  emit ',{"role":"user","content":['
  mov rbx,[ABUF]
  inc rbx
.item:
  mov rsi,rbx
  key 'type'
  jc .next
  isstr 'tool_use'
  jne .next
  call wcomma
  emit '{"type":"tool_result","tool_use_id":'
  mov rsi,rbx
  key 'id'
  call wraw
  mov rax,[wp]
  push rax
  sub rsp,8
  mov rsi,rbx
  call tool_exec                ; -> result in rbuf, rcx=length, eax=1 on error
  add rsp,8
  pop rdx
  mov [wp],rdx
  push rcx
  test eax,eax
  jz .good
  emit ',"is_error":true'
.good:
  emit ',"content":"'
  pop rcx
  lea rsi,[rbuf]
  mov edx,1
  call wesc
  emit '"}'
.next:
  mov rsi,rbx
  call jskip
  call jws
  cmp al,','
  jne .end
  lea rbx,[rsi+1]
  jmp .item
.end:
  emit ']}'
  mov rax,[wp]
  mov [rend],rax
  call jrn_clear
  pop rbx
  ret

; ---- server-sent events ----
sink_sse:                       ; al = next byte; preserves rsi rcx
  mov rdi,[LINE]
  mov rdx,[linen]
  cmp al,10
  je .line
  cmp rdx,LINE_SIZE-8
  jae .r
  mov [rdi+rdx],al
  inc qword [linen]
.r: ret
.line:
  mov word [rdi+rdx],0
  mov qword [linen],0
  cmp dword [rdi],'data'
  jne .r
  push rsi
  push rcx
  lea rsi,[rdi+5]
  call event
  pop rcx
  pop rsi
  ret

event:                          ; rsi = one event's JSON
  push rbx
  call jws
  mov rbx,rsi
  key 'type'
  jc .r
  isstr 'content_block_delta'
  je .delta
  isstr 'content_block_start'
  je .start
  isstr 'content_block_stop'
  je .stop
  isstr 'message_delta'
  je .mdelta
  isstr 'message_stop'
  je .mstop
  isstr 'error'
  jne .r
  mov rsi,rbx
  key 'error'
  jc .mstop
  key 'message'
  jc .mstop
  call putj
  mov qword [stop],0
.mstop:
  mov byte [hdone],1
.r:
  pop rbx
  ret

.start:
  mov rsi,rbx
  key 'content_block'
  jc .r
  mov rbx,rsi
  mov rax,[wp]
  mov [blk],rax
  mov qword [sig],0
  call wcomma
  mov rsi,rbx
  key 'type'
  jc .r
  isstr 'text'
  je .s_text
  isstr 'thinking'
  je .s_think
  isstr 'tool_use'
  je .s_tool
  isstr 'server_tool_use'       ; web search or fetch: the API runs it; we keep the call
  je .s_srv
  mov qword [kind],4            ; unknown (their results too): keep verbatim
  mov rsi,rbx
  call wraw
  jmp .r
.s_text:
  mov qword [kind],1
  mov qword [phase],0
  emit '{"type":"text","text":"'
  jmp .s_mark
.s_think:
  mov qword [kind],2
  mov qword [phase],1
  emit '{"type":"thinking","thinking":"'
  jmp .s_mark
.s_srv:
  mov qword [srv],1
  emit '{"type":"server_tool_use","id":'
  jmp .s_call
.s_tool:
  mov qword [srv],0
  emit '{"type":"tool_use","id":'
.s_call:
  mov qword [kind],3
  mov qword [phase],2
  mov rsi,rbx
  key 'id'
  call wraw
  emit ',"name":'
  mov rsi,rbx
  key 'name'
  call wraw
  emit ',"input":'
  cmp qword [srv],0
  jne .s_mark
  print `\n[writing machine code]\n`
  xor eax,eax
  lea rdi,[pgstr]
  mov ecx,6
  rep stosq
.s_mark:
  mov rax,[wp]
  mov [pay],rax
  jmp .r

.delta:
  mov rsi,rbx
  key 'delta'
  jc .r
  mov rbx,rsi
  cmp qword [kind],2
  je .d_think
  cmp qword [kind],3
  je .d_tool
  cmp qword [kind],1
  jne .r
  key 'text'
  jc .r
  push rsi
  call wbody
  pop rsi
  call putj
  jmp .r
.d_think:
  key 'signature'
  jc .d_th
  cmp qword [sig],0
  jne .d_copy
  mov qword [sig],1
  push rsi
  emit '","signature":"'
  pop rsi
.d_copy:
  call wbody
  jmp .r
.d_th:
  mov rsi,rbx
  key 'thinking'
  jc .r
  cmp byte [rsi+1],'"'          ; nothing in it
  je .d_copy
  push rsi
  call wbody
  cmp qword [thk],0
  jne .d_show
  mov qword [thk],1
  call flush
  proto SetAttribute,[CONOUT],3 ; cyan, to tell it from the answer
.d_show:
  pop rsi
  call putj
  jmp .r
.d_tool:
  key 'partial_json'
  jc .r
  push qword [wp]
  call wdecoded
  pop rsi
  cmp qword [srv],0
  jne .r
  call progress
  jmp .r

.stop:
  mov rax,[wp]
  cmp qword [kind],1
  je .p_text
  cmp qword [kind],2
  je .p_think
  cmp qword [kind],3
  jne .r
  mov byte [rax],0              ; eager streaming leaves checking the JSON to us, and bad JSON
  mov rsi,[pay]                 ; in the history would spoil every later request
  cmp byte [rsi],'{'
  jne .p_empty
  call jvalid
  jc .p_empty
  cmp rsi,[wp]
  je .p_close
.p_empty:
  mov rax,[pay]
  mov [wp],rax
  emit '{}'
.p_close:
  emit '}'
  cmp qword [srv],0
  jne .p_web
  call progress_end
  jmp .r
.p_web:                         ; say what is being looked up
  mov rsi,[pay]
  key 'query'
  jc .p_url
  push rsi
  print `\n[searching the web: `
  pop rsi
  jmp .p_what
.p_url:
  mov rsi,[pay]
  key 'url'
  jc .r
  push rsi
  print `\n[reading `
  pop rsi
.p_what:
  call putj
  print `]\n`
  jmp .r
.p_text:
  cmp rax,[pay]
  je .p_drop                    ; the API refuses empty text blocks on the way back
.p_quote:
  emit '"}'
  jmp .r
.p_think:
  call think_end
  mov rax,[wp]
  cmp qword [sig],0
  jne .p_quote
.p_drop:
  mov rax,[blk]
  mov [wp],rax
  jmp .r

.mdelta:
  mov rsi,rbx
  key 'delta'
  jc .r
  key 'stop_reason'
  jc .r
  mov ebx,1
  isstr 'tool_use'
  je .m_set
  inc ebx
  isstr 'end_turn'
  je .m_set
  isstr 'stop_sequence'
  je .m_set
  inc ebx
  isstr 'max_tokens'
  je .m_set
  isstr 'model_context_window_exceeded'
  je .m_set
  inc ebx
  isstr 'refusal'
  je .m_set
  inc ebx                       ; 5: the API paused its own tool loop; send the reply back as it is
  isstr 'pause_turn'
  je .m_set
  mov ebx,2
.m_set:
  mov [stop],rbx
  jmp .r

web_refused:                    ; after a 400: was it the web tools? Then blank them out of the
  mov rsi,[RESP]                ; request (JSON allows the spaces) and CF clear. CF set: no
  key 'error'
  jc .no
  key 'message'
  jc .no
.find:                          ; does the message mention web_search or web_fetch?
  inc rsi
  mov al,[rsi]
  cmp al,'"'
  je .no
  test al,al
  jz .no
  cmp dword [rsi],'web_'
  jne .find
  mov rsi,[REQ]                 ; the web tools are the last ones in the list
  mov rcx,[hbase]
.tool:
  cmp rsi,rcx
  jae .no
  cmp dword [rsi],',{"t'
  jne .next
  cmp dword [rsi+10],'web_'
  je .blank
.next:
  inc rsi
  jmp .tool
.blank:
  cmp word [rsi],'],'           ; up to the end of the tools array
  je .yes
  mov byte [rsi],' '
  inc rsi
  cmp rsi,rcx
  jb .blank
.no:
  stc
  ret
.yes:
  clc
  ret

think_end:                      ; back to normal text if thoughts were showing
  cmp qword [thk],0
  je .r
  mov qword [thk],0
  mov eax,10
  call outc
  call flush
  proto SetAttribute,[CONOUT],7
.r: ret

; ---- progress: the source line just finished, each drawn over the one before ----
PG_WIDTH equ 62                  ; leaves room for the timer
progress:                       ; rsi = first new byte of tool input JSON, up to [wp]
  mov rdx,[wp]
  lea rdi,[pgbuf]
  mov rcx,[pglen]
.l:
  cmp rsi,rdx
  jae .done
  lodsb
  cmp byte [pgesc],0
  jne .esc
  cmp al,'\'
  je .bs
  cmp al,'"'
  je .q
  cmp byte [pgstr],0
  je .l
.add:
  cmp ecx,PG_WIDTH
  jae .l
  cmp al,' '
  jb .l
  cmp al,127
  jae .l
  mov [rdi+rcx],al
  inc ecx
  jmp .l
.bs:
  mov byte [pgesc],1
  jmp .l
.q:                             ; a string starts or ends: keys and short values are not lines
  xor byte [pgstr],1
  xor ecx,ecx
  jmp .l
.esc:
  mov byte [pgesc],0
  cmp al,'n'
  je .nl
  cmp al,'t'
  jne .add
  mov al,' '
  jmp .add
.nl:
  test ecx,ecx
  jz .l
  push rsi
  push rdi
  mov [pgshow],rcx
  mov rsi,rdi
  lea rdi,[pgout]
  rep movsb                     ; leaves rcx = 0: a new line
  pop rdi
  pop rsi
  inc qword [pgnum]
  mov byte [pgnew],1
  jmp .l
.done:
  mov [pglen],rcx
  cmp byte [pgnew],0            ; at most one redraw per network event
  je .r
  mov byte [pgnew],0
  mov eax,13
  call outc
  mov eax,[pgnum]
  mov ecx,1000                  ; right-align the line number
.pad:
  cmp eax,ecx
  jae .num
  push rax
  mov eax,' '
  call outc
  pop rax
  push rax
  push rdx
  mov eax,ecx
  xor edx,edx
  mov ecx,10
  div ecx
  mov ecx,eax
  pop rdx
  pop rax
  jmp .pad
.num:
  call putdec
  mov eax,' '
  call outc
  call outc
  lea rsi,[pgout]
  xor ecx,ecx
.c:
  mov eax,' '
  cmp rcx,[pgshow]
  jae .blank
  movzx eax,byte [rsi+rcx]
.blank:
  call outc
  inc ecx
  cmp ecx,PG_WIDTH
  jb .c
  call flush
.r: ret

progress_end:                   ; replace the last line with a total
  cmp qword [pgnum],0
  je .r
  mov eax,13
  call outc
  mov eax,' '
  mov ecx,PG_WIDTH+7
.c:
  call outc
  dec ecx
  jnz .c
  mov eax,13
  call outc
  mov eax,[pgnum]
  inc eax                       ; the last line has no newline after it
  call putdec
  print ` lines written`
.r: ret
