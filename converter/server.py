#!/usr/bin/env python3
"""The converter as a page in the browser: python converter/server.py [--port 8764] [--no-browser]. Only this computer can reach it."""
import argparse, json, os, string, subprocess, sys, threading, time, traceback, webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent)); import convert as c

SETTINGS = c.WORK / 'settings.json'
lock = threading.Lock(); job = dict(running=False, step=-1, part=0, lines=[], error='', folder='', done=False, install=False, seconds=0)


def settings():
    try: return json.loads(SETTINGS.read_text('utf8'))
    except (OSError, ValueError): return {}


def remember(**new):
    s = settings(); s.update(new); SETTINGS.parent.mkdir(parents=True, exist_ok=True); SETTINGS.write_text(json.dumps(s), 'utf8')


def find_disc():
    """What was used last, else an image in ISO/ or input/."""
    last = settings().get('iso', '')
    if last and Path(last).is_file(): return last
    for d in ('ISO', 'input'):
        for p in sorted((c.ROOT / d).glob('*')):
            if p.suffix.lower() in ('.iso', '.bin'): return str(p)
    return ''


def sticks():
    """Drives and mounted folders that hold PSP/GAME."""
    if os.name == 'nt':
        import ctypes
        ctypes.windll.kernel32.SetErrorMode(0x8001); mask = ctypes.windll.kernel32.GetLogicalDrives()      # no dialog for empty card readers
        roots = [f'{l}:\\' for i, l in enumerate(string.ascii_uppercase) if mask >> i & 1 and l != 'C']
    else: roots = [str(p) for base in ('/Volumes', '/media', '/run/media', '/mnt') if os.path.isdir(base) for p in [*Path(base).glob('*'), *Path(base).glob('*/*')]]
    def has(r):
        try: return os.path.isdir(os.path.join(r, 'PSP', 'GAME'))
        except OSError: return False
    return [r for r in roots if has(r)]


DIALOG = '''import sys, tkinter as t, tkinter.filedialog as f
r = t.Tk(); r.withdraw(); r.attributes('-topmost', True)
p = f.askopenfilename(title='Worms 4: Mayhem (PS2, PAL)', filetypes=[('Disc image', '*.iso *.bin'), ('All files', '*')]) if sys.argv[1] == 'disc' else f.askdirectory(title='Memory stick of the PSP')
sys.stdout.buffer.write((p or '').encode('utf8'))'''


def pick(kind):
    """The system's own dialog, in a process of its own: tkinter wants a main thread."""
    try: r = subprocess.run([sys.executable, '-I', '-c', DIALOG, kind], stdin=subprocess.DEVNULL, capture_output=True, timeout=600)
    except subprocess.TimeoutExpired: return ''
    if r.returncode: raise c.Problem('There is no file dialog on this system. Type the path into the field.')
    return r.stdout.decode('utf8')


def work(iso, install, fetch, stored, films):
    t = time.time()
    def log(s):
        with lock: job['lines'] = (job['lines'] + str(s).splitlines())[-400:]
    def step(i):
        with lock: job['step'], job['part'] = i, 0
        log(f'-- {c.STEPS[i]}')
    def part(x):
        with lock: job['part'] = x
    try:
        folder = c.convert(iso, None, install or None, log, step, part, fetch, stored, films)
        with lock: job.update(done=True, folder=str(folder))
    except c.Problem as e:
        with lock: job['error'] = str(e)
    except Exception as e:
        log(traceback.format_exc())
        with lock: job['error'] = f'{type(e).__name__}: {e}'
    finally:
        with lock: job.update(running=False, seconds=round(time.time() - t))


def api(what, q):
    if what == 'start': return dict(iso=find_disc(), stick=settings().get('stick', ''), sticks=sticks(), steps=c.STEPS)
    if what == 'check': c.check(q['iso'].strip().strip('"')); return dict(text=f'PAL version recognised ({c.PROGRAM})')
    if what == 'pick': return dict(path=pick('disc' if q['kind'] == 'disc' else 'stick'))
    if what == 'sticks': return dict(sticks=sticks())
    if what == 'state':
        with lock: return dict(job)
    if what == 'convert':
        iso, stick = q['iso'].strip().strip('"'), q.get('stick', '').strip().strip('"'); c.check(iso)
        films = str(q.get('videos', 'all'))
        if films not in ('all', 'none') and films not in map(str.lower, c.LANGUAGES): raise c.Problem('unknown language of the videos')
        if stick: c.stick_folder(stick)
        with lock:
            if job['running']: raise c.Problem('A conversion is running already.')
            job.update(running=True, step=0, part=0, lines=[], error='', folder='', done=False, install=bool(stick), seconds=0)
        remember(iso=iso, stick=stick); threading.Thread(target=work, args=(iso, stick, bool(q.get('pictures', True)), bool(q.get('stored', True)), films), daemon=True).start(); return {}
    raise c.Problem('unknown request')


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def answer(self, code, kind, body):
        self.send_response(code); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(body))); self.send_header('Cache-Control', 'no-store'); self.end_headers(); self.wfile.write(body)

    def local(self): return self.headers.get('Host', '') in (f'127.0.0.1:{self.server.server_port}', f'localhost:{self.server.server_port}')

    def do_GET(self):
        if not self.local() or self.path != '/': return self.answer(404, 'text/plain', b'not found')
        self.answer(200, 'text/html; charset=utf-8', (c.HERE / 'web' / 'index.html').read_bytes())

    def do_POST(self):
        # other pages in the same browser must not start anything here: they cannot send this header
        if not self.local() or self.headers.get('X-Converter') != '1' or not self.path.startswith('/api/'): return self.answer(403, 'text/plain', b'no')
        try: r = api(self.path[5:], json.loads(self.rfile.read(min(int(self.headers.get('Content-Length') or 0), 1 << 16)) or b'{}'))
        except c.Problem as e: r = dict(problem=str(e))
        except (KeyError, ValueError, AttributeError, OSError) as e: r = dict(problem=f'{type(e).__name__}: {e}')
        self.answer(200, 'application/json', json.dumps(r).encode())


if __name__ == '__main__':
    a = argparse.ArgumentParser(); a.add_argument('--port', type=int, default=8764); a.add_argument('--no-browser', action='store_true'); o = a.parse_args()
    try: s = ThreadingHTTPServer(('127.0.0.1', o.port), Handler)
    except OSError: sys.exit(f'Port {o.port} is taken: is the converter open already? Otherwise: --port <number>')
    print(f'Worms 4 converter: http://127.0.0.1:{o.port}/   (Ctrl+C ends it)', flush=True)
    if not o.no_browser: threading.Timer(0.5, webbrowser.open, [f'http://127.0.0.1:{o.port}/']).start()
    try: s.serve_forever()
    except KeyboardInterrupt: pass
