"""A stand-in for the Messages API: checks what fumeos sends, streams back scripted replies."""
import http.server, json, os, socket, ssl, threading, time

KEY = 'sk-test-0123456789abcdefghijklmnopqrstuvwxyz'
PROGRAMS = {
    'screen': ("53 4883EC20 488B4A40 488D15 %msg ; a comment: \"quoted\"\nFF5108 4883C420 5B C3\n"
               ":msg 'HELLO-FROM-MODEL-CODE' 0D00 0A00 0000", None),
    # rdi=out; copy a string through a short loop, return 0x2a
    'output': ('488D35 %s\n:l 8A06 418800 49FFC0 48FFC6 84C0 75 !l\nB82A000000 C3\n:s "abc\\xyz" 00', None),
    'fault': ("B878563412 ; mov eax,0x12345678\n31C9 48F7F1 ; div by zero\nC3", None),
    'pagefault': ("48B80000000000FFFF7F ; non-canonical\n8B00 C3", None),
    'loop': (":l EB !l", 2),
    'badhex': ("90 90 zz C3", None),
    'nolabel': ("E8 %nowhere C3", None),
}
if os.environ.get('ARCH') == 'arm':                 # the same tests in AArch64 words, labels patched by word@label
    PROGRAMS = {
        'screen': ("A9BF7BFD F9402020 10000001@msg ; a comment: \"quoted\"\nF9400410 D63F0200 A8C17BFD D65F03C0\n"
                   ":msg 'HELLO-FROM-MODEL-CODE' 0D00 0A00 0000", None),
        'output': ('10000001@s\n:l 38401423 38001443 35000003@l\nD2800540 D65F03C0\n:s "abc\\xyz" 00', None),
        'fault': ("D28ACF00 F2A24680 ; x0=0x12345678\n00000000 ; udf\nD65F03C0", None),
        'pagefault': ("D2DFFFE0 ; x0=0xffff00000000\nF9400001 D65F03C0", None),
        'loop': (":l 14000000@l", 2),
        'badhex': ("D503201F zz D65F03C0", None),
        'nolabel': ("94000000@nowhere D65F03C0", None),
        'nofix': ("D503201F@x :x D65F03C0", None),
        'unal': ('"abc" D65F03C0', None),
        # the example in the model's own instructions, as written there
        'example': (open('src/prompt-arm.txt').read().split('Example: print a line, wait for a key, return it\n')[1].split('\n\n')[0], None),
    }
NOP, RET, LOOP = ('D503201F', 'D65F03C0', ':l 14000000@l') if os.environ.get('ARCH') == 'arm' else ('90', 'C3', ':l EB !l')
RAW = '{"code": "C3", "seconds": }'               # malformed on purpose
ASM = {}                                            # goal -> hex, also from run.py
NOTEPAD = ''                                        # run.py fills this in with assembled hex
# a goal the fake model breaks into steps: each entry is one reply's tool call
def scenario(goal):
    if os.environ.get('ARCH') == 'arm': return scenario_arm(goal)
    if goal == 'write a letter': return [
        ('part', {'name': 'sum', 'code': ':sum 8D0411 C3 ; lea eax,[rcx+rdx]'}),
        ('exec', {'code': 'B905000000 BA07000000 E8 %sum C3 <sum'}),
        ('part', {'name': 'bad', 'code': 'E9 %elsewhere 4'}),
        ('exec', {'code': 'C3 <nosuch'}),
        ('part', {'name': 'pad', 'code': NOTEPAD}),
        ('app', {'code': '; "<sum" stays text in a comment <sum\n<pad'})]
    if goal == 'progress': return [('exec', {'code': '\n'.join(f'90 ; line {i} says "hi"' for i in range(1, 41)) + '\nC3'}), ('exec', RAW)]
    if goal == 'reuse': return [('kept', {'name': 'letter', 'action': 'source'}), ('kept', {'name': 'letter', 'action': 'run'}),
                                ('kept', {'name': '..', 'action': 'run'}), ('kept', {'name': 'gone', 'action': 'run'})]
    if goal in ASM: return [('exec', {'code': ASM[goal], 'seconds': 5})]
    if goal == 'die': return [('part', {'name': 'sum', 'code': ':sum 8D0411 C3'}), ('exec', {'code': ':l EB !l', 'seconds': 60}),
                              ('exec', {'code': 'B905000000 BA07000000 E8 %sum C3 <sum'})]
    if goal == 'spin': return [('app', {'code': ':l EB !l'})]
    if goal == 'crashapp': return [('app', {'code': '0F0B'})]
    # call print and key forever from inside services: Ctrl+Q must get out of there too
    if goal == 'stuck': return [('app', {'code': '4883EC28 4C89D3 :l 48C7C1FFFFFFFF FF5308 EB !l'})]
    # raw UEFI-free check of list, load of a missing file, and save with a path in the name
    if goal == 'docs': return [('exec', {'code': '''56 53 4883EC28 4C89D3 4C89C6
        4889F1 BA00040000 FF5320 ; list
        488D0D %no 4889F2 41B800010000 FF5310 48FFC0 75 !bad
        488D0D %evil 4889F2 41B801000000 FF5318 48FFC0 75 !bad
        B801000000 EB !out
        :bad 31C0 :out 4883C428 5B 5E C3
        :no "missing.txt" 00 :evil "../fumeos.key" 00'''})]

def scenario_arm(goal):
    if goal == 'write a letter': return [
        ('part', {'name': 'sum', 'code': ':sum 8B010000 D65F03C0 ; add x0,x0,x1'}),
        ('exec', {'code': 'A9BF7BFD D28000A0 D28000E1 94000000@sum A8C17BFD D65F03C0 <sum'}),
        ('part', {'name': 'bad', 'code': '14000000@elsewhere 4'}),
        ('exec', {'code': 'D65F03C0 <nosuch'}),
        ('part', {'name': 'pad', 'code': NOTEPAD}),
        ('app', {'code': '; "<sum" stays text in a comment <sum\n<pad'})]
    if goal == 'progress': return [('exec', {'code': '\n'.join(f'{NOP} ; line {i} says "hi"' for i in range(1, 41)) + '\n' + RET}), ('exec', RAW)]
    if goal == 'reuse': return [('kept', {'name': 'letter', 'action': 'source'}), ('kept', {'name': 'letter', 'action': 'run'}),
                                ('kept', {'name': '..', 'action': 'run'}), ('kept', {'name': 'gone', 'action': 'run'})]
    if goal in ASM: return [('exec', {'code': ASM[goal], 'seconds': 5})]
    if goal == 'die': return [('part', {'name': 'sum', 'code': ':sum 8B010000 D65F03C0'}), ('exec', {'code': LOOP, 'seconds': 60}),
                              ('exec', {'code': 'A9BF7BFD D28000A0 D28000E1 94000000@sum A8C17BFD D65F03C0 <sum'})]
    if goal == 'spin': return [('app', {'code': LOOP})]
    if goal == 'crashapp': return [('app', {'code': '00000000'})]
    if goal == 'stuck': return [('app', {'code': 'AA0403F3 :l 92800000 F9400670 D63F0200 14000000@l'})]
    if goal == 'docs': return [('exec', {'code': '''A9BE7BFD A90153F3 AA0403F3 AA0203F4
        AA1403E0 D2808001 F9401270 D63F0200 ; list
        10000000@no AA1403E1 D2802002 F9400A70 D63F0200 B100041F 54000001@bad
        10000000@evil AA1403E1 D2800022 F9400E70 D63F0200 B100041F 54000001@bad
        D2800020 14000000@out
        :bad D2800000 :out A94153F3 A8C27BFD D65F03C0
        :no "missing.txt" 00 :evil "../fumeos.key" 00'''})]

requests, errors, seen_keys = [], [], []
REFUSE_WEB = False                                  # run.py: the key's organization has web tools off

def check(cond, what):
    if not cond: errors.append(what)

class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def chunk(self, b):
        self.wfile.write(b'%x\r\n%s\r\n' % (len(b), b)); self.wfile.flush()
    def start(self, code, ctype):
        self.send_response(code); self.send_header('Content-Type', ctype)
        self.send_header('Transfer-Encoding', 'chunked'); self.end_headers()
    def fail(self, code, msg):
        b = json.dumps({'type': 'error', 'error': {'type': 'x', 'message': msg}}).encode()
        self.send_response(code); self.send_header('content-length', str(len(b)))
        self.end_headers(); self.wfile.write(b)

    def do_GET(self):
        seen_keys.append(self.headers.get('x-api-key'))
        if self.headers.get('x-api-key') != KEY: return self.fail(401, 'invalid x-api-key')
        b = json.dumps({'data': [
            {'type': 'model', 'capabilities': {'id': 'decoy', 'x': [1, {'a': ']'}]}, 'id': 'model-one', 'display_name': 'One'},
            {'type': 'model', 'capabilities': {'thinking': {'supported': True, 'types': {'enabled': {'supported': False}, 'adaptive': {'supported': True}}}}, 'id': 'model-two', 'display_name': 'Two "quoted"'}], 'has_more': False}).encode()
        self.start(200, 'application/json')
        for i in range(0, len(b), 37): self.chunk(b[i:i+37])
        self.chunk(b'')

    def do_POST(self):
        raw = self.rfile.read(int(self.headers['Content-Length']))
        try: r = json.loads(raw)
        except Exception as e:
            errors.append(f'bad request JSON: {e}'); return self.fail(400, 'bad json')
        requests.append(r)
        check(self.headers.get('anthropic-version') == '2026-10-21', 'version header')
        check(r['model'] in ('model-one', 'model-two') and r['stream'] is True, 'model/stream')
        check(r.get('thinking') == ({'type': 'adaptive', 'display': 'summarized'} if r['model'] == 'model-two' else None), 'thinking setting')
        names = [t['name'] for t in r['tools']]; client = ['exec', 'part', 'app', 'kept']
        check(names in (client, client + ['web_search', 'web_fetch']) and 'UEFI' in r['system'], f'tools/system: {names}')
        check(all(t['eager_input_streaming'] for t in r['tools'] if 'input_schema' in t), 'eager')
        if REFUSE_WEB and 'web_search' in names: return self.fail(400, 'web_search is not enabled for this organization')
        last = r['messages'][-1]; block = last['content'][-1]
        if last['role'] == 'assistant':                 # the continuation of a paused reply
            srv = [b for b in last['content'] if b['type'] == 'server_tool_use']
            check(srv and srv[0]['input'] == {'query': 'UEFI GOP "GUID"'}, f'server tool call kept: {srv}')
            check(any(b['type'] == 'web_search_tool_result' and b['tool_use_id'] == srv[0]['id'] for b in last['content']), 'result kept')
            return self.sse([('text', 'The GUID is 9042A9DE.')], 'end_turn')
        check(last['role'] == 'user', 'last role')
        for m in r['messages']:
            for b in m['content']:
                if b['type'] == 'thinking': check(b == THINK, f'thinking altered: {b}')
        users = [m['content'] for m in r['messages'] if m['role'] == 'user']
        typed = [(i, c[-1]['text']) for i, c in enumerate(users) if c[-1]['type'] == 'text' and not c[-1]['text'].startswith('[Auto')]
        steps = scenario(typed[-1][1])
        if steps:
            n = len([c for c in users[typed[-1][0] + 1:] if c[0]['type'] == 'tool_result'])
            if n == 1 and not self.server.tripped:      # fail once mid-build: overload, then a truncated reply
                self.server.tripped = 1; return self.fail(529, 'overloaded')
            if n == 1 and self.server.tripped == 1:
                self.server.tripped = 2; return self.sse([('call', steps[n])], 'max_tokens')
            if n < len(steps): return self.sse([('text', f'Step {n + 1}.'), ('call', steps[n])], 'tool_use')
            return self.sse([('text', 'Goal done.')], 'end_turn')
        if block['type'] == 'tool_result':
            if block['tool_use_id'].endswith('a') : check(False, 'ids')
            return self.sse([('text', f'result was: {len(last["content"])} block(s). Done.')], 'end_turn')
        t = block['text']
        if t == 'deny': return self.fail(400, 'mock says no')
        if t == 'lookup':                               # a web search the API pauses after
            return self.sse([('text', 'Let me check.'), ('srv', ('web_search', {'query': 'UEFI GOP "GUID"'})),
                             ('raw', {'type': 'web_search_tool_result', 'tool_use_id': f'srvtoolu_{len(requests)}_1',
                                      'content': [{'type': 'web_search_result', 'url': 'https://uefi.org/specs', 'title': 'UEFI "Spec"',
                                                   'encrypted_content': 'ZW5j/+==', 'page_age': None}]})], 'pause_turn')
        if t == 'drop' and not self.server.dropped:     # the line goes dead mid-reply, once
            self.server.dropped = 1; self.start(200, 'text/event-stream')
            self.chunk(b'event: message_start\ndata: {"type":"message_start","message":{"usage":{}}}\n\n')
            socket.socket.shutdown(self.connection, socket.SHUT_RDWR); return   # no TLS goodbye: a dead line
        if t == 'refuse': return self.sse([('text', 'partial')], 'refusal')
        if t == 'slow': return self.sse([('text', 'worth the wait')], 'end_turn', slow=True)
        if t == 'both': return self.sse([('tool', 'output'), ('tool', 'badhex')], 'tool_use')
        if t in PROGRAMS: return self.sse([('text', 'Running.'), ('tool', t)], 'tool_use')
        self.sse([('text', 'echo: ' + t + ' ✓')], 'end_turn')

    def sse(self, blocks, stop, slow=False):
        if slow: time.sleep(12)
        self.start(200, 'text/event-stream')
        def ev(d): self.chunk(f'event: {d["type"]}\ndata: {json.dumps(d)}\n\n'.encode())
        ev({'type': 'message_start', 'message': {'id': 'm', 'content': [], 'usage': {}}})
        ev({'type': 'ping'})
        i = 0
        def block(start, deltas):
            nonlocal i
            ev({'type': 'content_block_start', 'index': i, 'content_block': start})
            for d in deltas: ev({'type': 'content_block_delta', 'index': i, 'delta': d})
            ev({'type': 'content_block_stop', 'index': i}); i += 1
        block({'type': 'thinking', 'thinking': '', 'signature': ''},
              [{'type': 'thinking_delta', 'thinking': 'h"m'}, {'type': 'thinking_delta', 'thinking': 'm\n'},
               {'type': 'signature_delta', 'signature': 'c2ln/+=='}])
        if slow: time.sleep(12)
        for n, (k, v) in enumerate(blocks):
            if k == 'text':
                block({'type': 'text', 'text': ''}, [{'type': 'text_delta', 'text': v[j:j+5]} for j in range(0, len(v), 5)])
            elif k == 'srv':                            # a web tool call: streamed like a tool call
                inp = json.dumps(v[1])
                block({'type': 'server_tool_use', 'id': f'srvtoolu_{len(requests)}_{n}', 'name': v[0], 'input': {}},
                      [{'type': 'input_json_delta', 'partial_json': inp[j:j+7]} for j in range(0, len(inp), 7)])
            elif k == 'raw': block(v, [])               # a result block arrives whole
            else:
                if k == 'call': name, inp = v
                else:
                    code, secs = PROGRAMS[v]; name, inp = 'exec', {'code': code, **({'seconds': secs} if secs else {})}
                inp = inp if isinstance(inp, str) else json.dumps(inp); size = 7 if len(inp) < 2000 else 400
                block({'type': 'tool_use', 'id': f'toolu_{len(requests)}_{n}', 'name': name, 'input': {}},
                      [{'type': 'input_json_delta', 'partial_json': inp[j:j+size]} for j in range(0, len(inp), size)])
        ev({'type': 'message_delta', 'delta': {'stop_reason': stop, 'stop_sequence': None}, 'usage': {'output_tokens': 1}})
        ev({'type': 'message_stop'}); self.chunk(b'')

THINK = {'type': 'thinking', 'thinking': 'h"mm\n', 'signature': 'c2ln/+=='}

ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)

def serve(port=8443):
    s = http.server.ThreadingHTTPServer(('127.0.0.1', port), H)
    s.tripped = s.dropped = 0
    s.handle_error = lambda *a: None               # fumeos hanging up on a bad certificate is the point
    s.socket = ctx.wrap_socket(s.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=s.serve_forever, daemon=True).start()
