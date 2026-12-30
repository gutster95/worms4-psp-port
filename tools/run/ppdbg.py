"""Ask a running PPSSPP (RemoteDebuggerOnStartup = True) for CPU state and threads. usage: ppdbg.py [port] [event json ...]"""
import socket, os, base64, json, struct, sys
port = int(sys.argv[1]); s = socket.create_connection(('127.0.0.1', port), 5); s.settimeout(5)
k = base64.b64encode(os.urandom(16)).decode()
s.sendall(('GET /debugger HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: debugger.ppsspp.org\r\n\r\n' % (port, k)).encode())
buf = b''
while b'\r\n\r\n' not in buf: buf += s.recv(4096)
buf = buf.split(b'\r\n\r\n', 1)[1]
def need(n):
    global buf
    while len(buf) < n:
        d = s.recv(65536)
        if not d: raise EOFError
        buf += d
    r, buf = buf[:n], buf[n:]; return r
def recv():
    m = b''
    while 1:
        h = need(2); n = h[1] & 127
        if n == 126: n, = struct.unpack('>H', need(2))
        elif n == 127: n, = struct.unpack('>Q', need(8))
        m += need(n)
        if h[0] & 0x80: return m
def ask(event, **a):
    p = json.dumps(dict(event=event, ticket='t', **a)).encode(); mask = os.urandom(4); n = len(p)
    s.sendall(bytes([0x81]) + (bytes([0x80 | n]) if n < 126 else bytes([0xfe]) + struct.pack('>H', n)) + mask + bytes(c ^ mask[i & 3] for i, c in enumerate(p)))
    while 1:
        r = json.loads(recv())
        if r.get('ticket') == 't' or r.get('event') in ('error', event): return r
D = 0x8800000
def chain(tid, sp):
    """return addresses on the stack, as addresses of the original program"""
    import os.path; T = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../build/stage1/image.bin'), 'rb').read(4872160); out = []
    m = b''
    while len(m) < 0x1400:                                        # page by page, up to the end of the stack
        q = sp + len(m); r = ask('memory.read', address=q, size=0x1000 - (q & 0xfff))
        if 'base64' not in r: break
        m += base64.b64decode(r['base64'])
    for k in range(0, len(m) - 3, 4):
        v, = struct.unpack_from('<I', m, k); a = v - D - 0x100000
        if 8 <= a < len(T) and a & 3 == 0:
            w, = struct.unpack_from('<I', T, a - 8)
            if w >> 26 in (2, 3) or w >> 26 == 0 and w & 63 == 9: out.append('%x' % (v - D))
    return ' '.join(out[:26])
if __name__ == '__main__':
    st = ask('cpu.status'); print('running' if not st.get('stepping') else 'STOPPED', 'pc %x' % st['pc'])
    if not st.get('stepping'): ask('cpu.stepping')
    name = lambda v: '%x' % (v - D) if 0x8900000 <= v < 0x91935a4 else 'stub/%x' % v if 0xa800000 <= v < 0xaa00000 else 'psp/%x' % v
    for t in ask('hle.thread.list').get('threads', []):
        if t['name'].startswith('idle') or t['name'] == 'watchdog': continue
        g = ask('cpu.getAllRegs', thread=t['id'])['categories'][0]; v = dict(zip(g['registerNames'], g['uintValues']))
        print(t['name'], 'status', t['status'], 'wait', t['waitType'], 'pc', name(t['pc']), 'ra', name(v['ra']), 'sp %x' % v['sp'], 'v0 %x a0 %x a1 %x a2 %x a3 %x s0 %x s1 %x s2 %x s3 %x s4 %x s5 %x' % tuple(v[k] for k in ('v0', 'a0', 'a1', 'a2', 'a3', 's0', 's1', 's2', 's3', 's4', 's5'))); print('   calls:', chain(t['id'], v['sp']))
    for a in sys.argv[2:]: print(json.dumps(ask(**json.loads(a)))[:1500])
