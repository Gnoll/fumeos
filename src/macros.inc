; Calling conventions
;   internal: args in rsi/rdi/rcx/..., result in rax; rbx rbp r12-r15 survive
;   firmware: Microsoft x64, through the macros below (rsi rdi also survive)
; Macro arguments: '@label' passes an address, '[label]' passes a value.

%macro loada 2
  %defstr _s %2
  %substr _c _s 1
  %if _c == '@'
    %substr _r _s 2,-1
    %deftok _t _r
    lea %1,[rel _t]
  %else
    mov %1,%2
  %endif
%endmacro

; ecall K_BS|K_RT|K_PROTO, OFFSET, args...
%ifdef ARM                      ; tools/arm.py turns this into an AAPCS call
%macro ecall 2-*
  armcall %{1:-1}
%endmacro
%else
%macro ecall 2-*
  push rbp
  mov rbp,rsp
  and rsp,-16
  %assign _n %0-2
  %if _n > 4
    %assign _k ((_n-4)*8+15) & ~15
  %else
    %assign _k 0
  %endif
  sub rsp,32+_k
  %define _kind %1
  %define _off %2
  %rotate 2
  %assign _i 0
  %rep _n
    %if _i == 0
      loada rcx,%1
    %elif _i == 1
      loada rdx,%1
    %elif _i == 2
      loada r8,%1
    %elif _i == 3
      loada r9,%1
    %else
      loada rax,%1
      mov [rsp+_i*8],rax
    %endif
    %rotate 1
    %assign _i _i+1
  %endrep
  %ifidn _kind,K_BS
    mov rax,[BS]
    call [rax+_off]
  %elifidn _kind,K_RT
    mov rax,[RT]
    call [rax+_off]
  %else
    call [rcx+_off]
  %endif
  mov rsp,rbp
  pop rbp
%endmacro
%endif
%define bs ecall K_BS,
%define rt ecall K_RT,
%define proto ecall K_PROTO,

; inline zero-terminated string -> rsi
%macro str_rsi 1+
  call %%over
  db %1,0
%%over:
  pop rsi
%endmacro
%macro print 1+          ; to the console
  str_rsi %1
  call puts
%endmacro
%macro emit 1+           ; to [wp]
  str_rsi %1
  call wstr
%endmacro
%macro key 1             ; jget with a literal key: rsi=object -> rsi=value, CF=missing
  call %%over
  db %1,0
%%over:
  pop rdi
  call jget
%endmacro
%macro isstr 1           ; ZF if the JSON string at rsi equals the literal
  call %%over
  db %1,0
%%over:
  pop rdi
  call jeq
%endmacro

%macro guid 4            ; d32, d16, d16, 'b8 as qword, big-endian'
  dd %1
  dw %2,%3
  %assign _g 56
  %rep 8
    db (%4 >> _g) & 0xFF
    %assign _g _g-8
  %endrep
%endmacro
%macro wz 1              ; UTF-16 string, zero-terminated
  dw __?utf16?__(%1),0
%endmacro

; Boot services
%define AllocatePages 40
%define GetMemoryMap 56
%define AllocatePool 64
%define FreePool 72
%define CreateEvent 80
%define SetTimer 88
%define WaitForEvent 96
%define CheckEvent 120
%define HandleProtocol 152
%define RaiseTPL 24
%define RestoreTPL 32
%define Stall 248
%define SetWatchdogTimer 256
%define ConnectController 264
%define LocateHandleBuffer 312
%define LocateProtocol 320
; Runtime services
%define GetTime 24
%define ResetSystem 104
; Protocol members
%define ReadKeyStroke 8
%define OutputString 8
%define ClearScreen 48
%define CCSetMode 8               ; console control: GetMode, SetMode, LockStdIn
%define SetAttribute 40
%define SetCursorPosition 56
%define EnableCursor 64
%define RegisterKeyNotify 32
%define CreateChild 0
%define DestroyChild 8
%define TcpConfigure 8
D_COUNT equ 12
%define TcpRoutes 16
%define DhMode 0                 ; DHCP4: GetModeData, Configure, Start
%define DhConfigure 8
%define DhStart 16
%define Ip4OldStart 0
%define Ip4OldStop 8
%define Ip4OldGet 16            ; Ip4Config (old): Start, Stop, GetData
%define TcpConnect 24
%define TcpTransmit 40
%define TcpReceive 48
%define TcpPoll 72
%define GetRNG 8
%define IpSetData 0
%define IpGetData 8
%define OpenVolume 8
%define FileOpen 8
%define FileClose 16
%define FileDelete 24
%define FileRead 32
%define FileWrite 40

%define ERR 0x8000000000000000
%define H200 200
%define H400 400
%define H401 401
%define H413 413

REQ_SIZE  equ 16<<20
ABUF_SIZE equ 4<<20
CBUF_SIZE equ 4<<20
RESP_SIZE equ 4<<20
LINE_SIZE equ 4<<20
XBUF_SIZE equ 4<<20
PBUF_SIZE equ 8<<20
BIG_SIZE  equ REQ_SIZE+ABUF_SIZE+CBUF_SIZE+RESP_SIZE+LINE_SIZE+XBUF_SIZE+PBUF_SIZE+PTP_SIZE+GUARD+PSTK_SIZE+GUARD+IST_SIZE+IRQ_SIZE
PTP_SIZE  equ 2<<20             ; page tables
GUARD     equ 65536             ; out of reach, to catch a stack that grows too far
PSTK_SIZE equ 256<<10           ; a program's stack
IST_SIZE  equ 32<<10
IRQ_SIZE  equ 64<<10
MM_SIZE   equ 65536
TSS_SIZE  equ 104+8192+1
SVC_COUNT equ 7
PRT_HEAD  equ 24+MAXPART*PT_SIZE
; a named part
PT_NLEN equ 0
PT_PTR  equ 8
PT_LEN  equ 16
PT_NAME equ 24
PT_SIZE equ 72
MAXPART equ 128
ARENA_SIZE equ 4<<20
M2        equ 2<<20
OUT_SIZE  equ 65536
RBUF_SIZE equ 1<<18
RX_SIZE   equ 32768            ; more than one TLS record
TB_SIZE   equ 32768            ; handshake transcript
HEAD_SIZE equ 2048
IN_SIZE   equ 65536
MAXLAB    equ 2048

; parsed certificate
%define C_TBS 0
%define C_TBSN 8
%define C_SIG 16
%define C_SIGN 24
%define C_HASH 32               ; 0 SHA-256, 1 SHA-384
%define C_CURVE 40
%define C_PUB 48
%define C_EXT 56
%define C_EXTN 64
