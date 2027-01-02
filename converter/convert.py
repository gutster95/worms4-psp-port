#!/usr/bin/env python3
"""Makes the PSP folder of Worms 4: Mayhem from the user's own disc image (PS2, PAL, SLES-530.96).

    python converter/convert.py <image.iso> [--out output] [--install <drive or folder of the memory stick>] [--deflated]

Steps: check the disc, translate its program, take or build the loader, pack the data for the PSP, put the folder together.
Python's standard library only. Nothing of the game is in this repository."""
import argparse, concurrent.futures, hashlib, os, shutil, struct, subprocess, sys, time, zipfile, zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent)); import movies

HERE = Path(__file__).resolve().parent; ROOT = HERE.parent; WORK = ROOT / 'build' / 'converter'
PROGRAM, PROGRAM_SHA = 'SLES_530.96', '2360bfcec1fa651b435e6753004af40bf46799478f9fff1b3da4529baa6ff8a5'
FOLDER, TITLE = 'W4MPSP', 'Worms 4: Mayhem'
STEPS = ['Check the disc', 'Translate the program', 'Prepare the loader', 'Convert the videos', 'Pack the data', 'Put the folder together', 'Copy to the PSP']


class Problem(Exception):
    """Something the user can do something about; shown without a traceback."""


# ---------------------------------------------------------------- the disc
class Disc:
    def __init__(self, path):
        self.path = Path(path)
        if not self.path.is_file(): raise Problem(f'There is no file {path}')
        self.f = open(self.path, 'rb'); raw = self.f.read(12)
        self.size, self.off = (2352, 24) if raw == b'\0' + b'\xff' * 10 + b'\0' else (2048, 0)
        pvd = self.sectors(16, 2048)
        if pvd[1:6] != b'CD001': raise Problem('This is not a disc image (no ISO 9660 file system). An .iso or .bin of the PS2 disc is needed.')
        self.files = {}; root = pvd[156:190]; self._walk(*struct.unpack('<I', root[2:6]), *struct.unpack('<I', root[10:14]), '')

    def sectors(self, lbn, length):
        if self.size == 2048: self.f.seek(lbn * 2048); return self.f.read(length)
        out = bytearray()
        while len(out) < length:
            self.f.seek(lbn * self.size + self.off); part = self.f.read(2048)
            if not part: break
            out += part; lbn += 1
        return bytes(out[:length])

    def _walk(self, lbn, length, path, depth=0):
        b = self.sectors(lbn, length); i = 0
        while i < len(b):
            n = b[i]
            if not n: i = (i // 2048 + 1) * 2048; continue
            e = b[i:i + n]; i += n; name = e[33:33 + e[32]]
            if name in (b'\0', b'\1'): continue
            name = name.decode('latin1').split(';')[0].upper(); at, size = struct.unpack('<I', e[2:6])[0], struct.unpack('<I', e[10:14])[0]
            if e[25] & 2:
                if depth < 8: self._walk(at, size, path + name + '/', depth + 1)
            else: self.files[path + name] = (at, size)

    def chunks(self, name, step=1 << 20):
        at, size = self.files[name]; done = 0
        while done < size:
            b = self.sectors(at + done // 2048, min(step, size - done))
            if not b: raise Problem(f'The image ends in the middle of {name}: it is incomplete.')
            done += len(b); yield b

    def read(self, name): return b''.join(self.chunks(name))


def check(path):
    """The disc and its program, or a Problem that says what is wrong."""
    d = Disc(path)
    if PROGRAM not in d.files:
        other = [n for n in d.files if '/' not in n and n[:4] in ('SLES', 'SLUS', 'SCES', 'SLPM')]
        raise Problem(f'This is another disc ({other[0]}). Only the PAL version of Worms 4: Mayhem ({PROGRAM}) works.' if other else 'This is not a PS2 disc.')
    elf = d.read(PROGRAM)
    if hashlib.sha256(elf).hexdigest() != PROGRAM_SHA: raise Problem('The program on this disc differs from the known PAL version (changed, or a damaged image).')
    if 'DATA.ZIP' not in d.files: raise Problem('DATA.ZIP is missing on this disc.')
    return d, elf


# ---------------------------------------------------------------- the program
def run(cmd, log, limit, **kw):
    t = time.time(); r = subprocess.run([str(c) for c in cmd], cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=limit, **kw)
    text = r.stdout.decode('utf8', 'replace')
    if r.returncode: log(text[-3000:]); raise Problem(f'{Path(str(cmd[0])).name} failed, see the log.')
    return text, time.time() - t


def source_key(names):
    h = hashlib.sha256()
    for n in sorted(names): h.update(str(n.relative_to(ROOT)).replace('\\', '/').encode()); h.update(n.read_bytes().replace(b'\r\n', b'\n'))
    return h.hexdigest()


def translate(elf, log):
    out = WORK / 'program'; out.mkdir(parents=True, exist_ok=True); done = out / 'key.txt'
    key = source_key([*(ROOT / 'tools/recomp').glob('*.py'), *(ROOT / 'tools/recomp').glob('*.txt'), ROOT / 'tools/recomp/layout.json', ROOT / 'runtime/boot/hooks.c'])
    if done.exists() and done.read_text() == key and all((out / n).exists() for n in ('image.bin', 'stubs.bin', 'hot.bin')): log('already translated'); return out
    done.unlink(missing_ok=True); (out / 'original.elf').write_bytes(elf)
    clean = {k: v for k, v in os.environ.items() if k not in ('TRACE', 'NOLIVE', 'NOLAYOUT', 'LIVEMASK', 'W4_43')}
    for s in ('translate.py', 'stage2.py'): log(f'{s} ...'); _, t = run([sys.executable, '-I', ROOT / 'tools/recomp' / s, out / 'original.elf', out], log, 600, env=clean); log(f'{s}: {t:.0f} s')
    done.write_text(key); return out


def to_wsl(p):
    s = str(p).replace('\\', '/'); return f'/mnt/{s[0].lower()}{s[2:]}' if s[1:2] == ':' else s


def build_loader(log):
    """w4boot.prx holds our own code only. The release brings it along; in a copy of the repository it is built with pspdev: on Windows inside WSL, else directly."""
    ready = HERE / 'loader' / 'w4boot.prx'
    if ready.is_file(): log('comes with the converter'); return ready
    script = ROOT / 'tools/run/build_release.sh'; out = WORK / 'loader'; out.mkdir(parents=True, exist_ok=True); done = out / 'key.txt'; prx = out / 'w4boot.prx'
    src = [p for d in ('runtime/boot', 'runtime/core', 'third_party/me-core', 'third_party/pl_mpeg') for p in (ROOT / d).rglob('*') if p.suffix in ('.c', '.h', '.S', '.cmake', '.txt') or p.name == 'Makefile']; key = source_key([*src, script])
    if done.exists() and done.read_text() == key and prx.exists(): log('already built'); return prx
    done.unlink(missing_ok=True); prx.unlink(missing_ok=True)
    if os.name == 'nt':
        distro = os.environ.get('W4_WSL', 'GT2PSPDev'); cmd = ['wsl', '-d', distro, '--', 'bash', to_wsl(script), to_wsl(out)]
        if not shutil.which('wsl'): raise Problem('WSL is missing. Take the converter from the releases page, which needs no toolchain, or see README.md.')
    else: cmd = ['bash', script, out]
    text, t = run(cmd, log, 600)
    if not prx.exists(): log(text[-3000:]); raise Problem('The loader could not be built, see the log.')
    log(f'built in {t:.0f} s'); done.write_text(key); return prx


# ---------------------------------------------------------------- the videos
LANGUAGES = ('ENGLISH', 'FRENCH', 'GERMAN', 'ITALIAN', 'SPANISH')


def videos(disc, log, choice, progress=None):
    """choice: 'all', 'none' or names of LANGUAGES with commas. Returns name on the PSP -> file. The logos belong to every choice but 'none'; a missing video is left out by the game."""
    if choice == 'none': return {}
    want = set(LANGUAGES) if choice == 'all' else {x.strip().upper() for x in choice.split(',') if x.strip()}
    if want - set(LANGUAGES): raise Problem(f'Languages of the videos: {", ".join(LANGUAGES).lower()}, or all, none')
    out = WORK / 'videos'; out.mkdir(parents=True, exist_ok=True); names = [n for n in disc.files if n.startswith('FMV/') and n.endswith('.PSS') and (n.count('/') == 1 or n.split('/')[1] in want)]
    todo = {}; result = {}
    for n in names: key = hashlib.sha256((HERE / 'movies.py').read_bytes().replace(b'\r\n', b'\n') + repr((n, disc.files[n])).encode() + disc.sectors(disc.files[n][0], 65536)).hexdigest()[:16]; p = out / f'{n[4:-4].replace("/", "_")}_{key}.mpg'; result[n[:-4] + '.MPG'] = p; todo.update({} if p.exists() else {n: p})
    if not todo: log(f'{len(names)} videos, already converted'); return result
    program = movies.ffmpeg(WORK, log)
    if not program: log('no ffmpeg, so the videos are left out; the game skips them'); return {}
    def one(n): movies.convert(program, Disc(disc.path).chunks(n), todo[n]); return n
    with concurrent.futures.ThreadPoolExecutor(max(1, min(4, (os.cpu_count() or 2) // 2))) as pool:
        for i, n in enumerate(pool.map(one, todo)): progress and progress((i + 1) / len(todo)); log(f'{n}: {disc.files[n][1] / 1e6:.0f} -> {todo[n].stat().st_size / 1e6:.0f} MB')
    return result


# ---------------------------------------------------------------- the data
class Plain:
    """Stands for the packer of a zip file: 5 bytes, then the data as it is. Up to 65535 bytes that is a valid deflate stream of one plain block. Above it is not:
    only the PSP program reads it (n_zread in fast.c knows it by its size, 5 more than unpacked)."""
    def __init__(self): self.data = b''
    def compress(self, data): self.data += data; return b''
    def flush(self): n = min(len(self.data), 65535); return struct.pack('<BHH', 1, n, n ^ 65535) + self.data


# 16:9 (tools/recomp/patches.py): the picture shows 424 units to each side instead of 320. The displays at the sides of a match move out by the difference; how they come in from outside too
SIDES = ('HUD.Scanner.Position', 'HUD.Scanner.OffscreenPos', 'HUD.Wind.OnScreenPos', 'HUD.Wind.OffScreenPos', 'HUD.Powerbar.Position', 'HUD.AngleMeter.OnScreenX', 'HUD.AngleMeter.OffScreenX',
         'HUD.ActWormInfo.Pos', 'HUD.HPreview.Position', 'HUD.Armour.Position', 'HUD.Clock.Position', 'HUD.Counter.Position', 'Network.Indicator.OnScreenPos')
OUT = 320 * ((480 / 272) / (4 / 3) - 1)


def wide_displays(b):
    """HUDTWK.XOM: named values. A record is CTNR, 3 bytes, the value (one or three floats), the number of its name (7 bits a byte), 0x40."""
    at = b.find(b'STRS'); n, size = struct.unpack_from('<2I', b, at + 4); offs = struct.unpack_from(f'<{n}I', b, at + 12); base = at + 12 + 4 * n; names = [b[base + o:b.index(b'\0', base + o)].decode('latin1') for o in offs]
    out = bytearray(b); left = set(SIDES); at = base + size
    while (at := b.find(b'CTNR', at)) >= 0:
        for floats in (1, 3):
            p = at + 7; q = p + 4 * floats; number = shift = 0
            while q < len(b) and shift < 21:
                number |= (b[q] & 127) << shift; shift += 7; q += 1
                if b[q - 1] < 128: break
            if b[q:q + 4] != b'@\0\0\0' or number >= n or names[number] not in left or (floats == 1) != names[number].endswith('X'): continue
            x, = struct.unpack_from('<f', b, p); struct.pack_into('<f', out, p, x + (OUT if x > 0 else -OUT)); left.remove(names[number]); break
        at += 4
    if left: raise Problem(f'HUDTWK.XOM: not found: {", ".join(sorted(left))}')
    return bytes(out)


def wide_help(b):
    """MENUTWKXINGAME.XOM: the text of the box that explains a weapon (the box itself: tools/recomp/patches.py). Menus count in steps of two units."""
    old = struct.pack('<2f', -93, -55)
    if b.count(old) != 1: raise Problem('MENUTWKXINGAME.XOM: the weapon help is not where it was expected')
    return b.replace(old, struct.pack('<2f', -93 - 52, -55))


WIDE = {'HUDTWK.XOM': wide_displays, 'MENUTWKXINGAME.XOM': wide_help}


class Packed:
    def __init__(self): self.z = zlib.compressobj(9, zlib.DEFLATED, -15); self.data = b''
    def compress(self, data): self.data += self.z.compress(data); return b''
    def flush(self): return self.data + self.z.flush()


def rewrite(data, target, stored, log):
    """DATA.ZIP again, with the changed positions of the displays and, if stored, without compression: the PSP then reads straight to where the data belongs. Same order, names and dates."""
    with zipfile.ZipFile(data) as a, open(target, 'wb') as out:
        directory = []
        for i in a.infolist():
            b = a.read(i); crc = i.CRC
            if i.filename.upper() in WIDE: b = WIDE[i.filename.upper()](b); crc = zlib.crc32(b)
            p = Plain() if stored else Packed(); p.compress(b); body = p.flush(); name = i.filename.encode('ascii'); d = i.date_time; day = (d[0] - 1980) << 9 | d[1] << 5 | d[2]; time_ = d[3] << 11 | d[4] << 5 | d[5] // 2
            common = struct.pack('<HHHHHIIIHH', 20, 0, 8, time_, day, crc, len(body), i.file_size, len(name), 0)
            directory.append(struct.pack('<IH', 0x02014b50, 20) + common + struct.pack('<HHHII', 0, 0, 0, i.external_attr, out.tell()) + name); out.write(struct.pack('<I', 0x04034b50) + common + name + body)
        at = out.tell(); d = b''.join(directory); out.write(d + struct.pack('<IHHHHIIH', 0x06054b50, 0, 0, len(directory), len(directory), len(d), at, 0))
    log(f'DATA.ZIP {data.stat().st_size >> 20} MB -> {target.stat().st_size >> 20} MB' + (', unpacked' if stored else ''))


def wanted(name):
    """The videos come converted (videos), the PS2's own drivers are not used on the PSP."""
    return not name.startswith(('FMV/', 'MODULES/')) and name != PROGRAM


def write_image(target, files, log, mark):
    """A small ISO 9660 image. files: name -> (size, function that yields its bytes). Every file starts at a multiple of 32 KB, the size of the loader's reads.
    mark: what the image was made from, at its very start, where no file system looks: same() knows two images apart by it even if they differ in a few bytes only."""
    dirs = {''}
    for n in files:
        p = n.split('/')[:-1]
        for k in range(len(p)): dirs.add('/'.join(p[:k + 1]))
    dirs = sorted(dirs, key=lambda d: (d.count('/') + (d != ''), d)); entries = {d: [] for d in dirs}
    for d in dirs:
        if d: entries[d.rpartition('/')[0]].append((d.rpartition('/')[2].encode(), d, True))
    for n in files: entries[n.rpartition('/')[0]].append((n.rpartition('/')[2].encode() + b';1', n, False))
    def length(name): return 33 + len(name) + (1 - len(name) % 2)
    def dir_size(d):
        at = 68
        for name, _, _ in sorted(entries[d]):
            n = length(name)
            if at % 2048 + n > 2048: at = (at // 2048 + 1) * 2048
            at += n
        return (at + 2047) // 2048 * 2048
    both = lambda v: struct.pack('<I', v) + struct.pack('>I', v); short = lambda v: struct.pack('<H', v) + struct.pack('>H', v)
    def record(name, lbn, size, is_dir): r = bytes([length(name), 0]) + both(lbn) + both(size) + bytes([105, 1, 1, 0, 0, 0, 0, 2 if is_dir else 0, 0, 0]) + short(1) + bytes([len(name)]) + name; return r + b'\0' * (length(name) - len(r))
    lbn, at = 20, {}                                           # 16 volume, 17 end, 18 and 19 path tables
    for d in dirs: at[d] = (lbn, dir_size(d)); lbn += at[d][1] // 2048
    for n in files: lbn = (lbn + 15) // 16 * 16; at[n] = (lbn, files[n][0]); lbn += (files[n][0] + 2047) // 2048
    total = (lbn + 15) // 16 * 16
    def path_table(order):
        t = b''; number = {d: i + 1 for i, d in enumerate(dirs)}
        for d in dirs: name = d.rpartition('/')[2].encode() or b'\0'; t += bytes([len(name), 0]) + struct.pack(order + 'IH', at[d][0], number[d.rpartition('/')[0]]) + name + b'\0' * (len(name) % 2)
        return t
    small, big = path_table('<'), path_table('>'); assert len(small) <= 2048
    v = bytearray(2048); v[0:8] = b'\x01CD001\x01\0'; v[8:72] = b' ' * 32 + b'W4MPSP'.ljust(32); v[80:88] = both(total); v[120:132] = short(1) + short(1) + short(2048); v[132:140] = both(len(small)); v[140:144] = struct.pack('<I', 18); v[148:152] = struct.pack('>I', 19); v[156:190] = record(b'\0', *at[''], True); v[190:813] = b' ' * 623; v[881] = 1
    part = target.with_suffix('.part')
    with open(part, 'wb') as o:
        o.write(hashlib.sha256(mark.encode()).hexdigest().encode().ljust(32768, b'\0')); o.write(v); o.write((b'\xffCD001\x01').ljust(2048, b'\0')); o.write(small.ljust(2048, b'\0')); o.write(big.ljust(2048, b'\0'))
        for d in dirs:
            up = d.rpartition('/')[0]; b = record(b'\0', *at[d], True) + record(b'\1', *at[up], True)
            for name, full, is_dir in sorted(entries[d]):
                r = record(name, *at[full], is_dir)
                if len(b) % 2048 + len(r) > 2048: b = b.ljust((len(b) // 2048 + 1) * 2048, b'\0')
                b += r
            o.write(b.ljust(at[d][1], b'\0'))
        for n, (size, get) in files.items():
            o.write(b'\0' * (at[n][0] * 2048 - o.tell())); before = o.tell()
            for c in get(): o.write(c)
            if o.tell() - before != size: raise Problem(f'{n}: {o.tell() - before} bytes instead of {size}')
        o.write(b'\0' * (total * 2048 - o.tell()))
    os.replace(part, target); log(f'{len(files)} files, {total * 2048 >> 20} MB'); return at


def file_chunks(p):
    def get():
        with open(p, 'rb') as f:
            while b := f.read(1 << 20): yield b
    return get


def pack(disc, log, stored=True, films=None):
    out = WORK / 'data'; out.mkdir(parents=True, exist_ok=True); target, done = out / 'disc.iso', out / 'key.txt'
    films = films or {}; key = f'9 {stored} {SIDES} {OUT} {sorted((n, p.name) for n, p in films.items())} ' + hashlib.sha256(repr(sorted(disc.files.items())).encode() + disc.sectors(disc.files['DATA.ZIP'][0], 65536)).hexdigest()
    if done.exists() and done.read_text() == key and target.exists(): log('already packed'); return target
    done.unlink(missing_ok=True); names = [n for n in disc.files if wanted(n)]; files = {}; temp = [out / 'DATA.org', out / 'DATA.new']
    try:
        with open(temp[0], 'wb') as f:
            for c in disc.chunks('DATA.ZIP'): f.write(c)
        rewrite(temp[0], temp[1], stored, log)
        for n in sorted(names, key=lambda n: (n != 'DATA.ZIP', '/' in n, n)):
            files[n] = (temp[1].stat().st_size, file_chunks(temp[1])) if n == 'DATA.ZIP' else (disc.files[n][1], lambda n=n: disc.chunks(n))
        for n in sorted(films): files[n] = (films[n].stat().st_size, file_chunks(films[n]))
        write_image(target, files, log, key)
    finally:
        for t in temp: t.unlink(missing_ok=True)
    done.write_text(key); return target


# ---------------------------------------------------------------- pictures, EBOOT.PBP
ICON, BACK = (144, 80), (480, 272)

def png_size(b): return struct.unpack('>II', b[16:24]) if b[:8] == b'\x89PNG\r\n\x1a\n' else None


def pictures():
    """The pictures that come with the converter: converter/pictures/ICON0.PNG (144 x 80) and PIC1.PNG (480 x 272)."""
    got = {}
    for name, size in (('ICON0.PNG', ICON), ('PIC1.PNG', BACK)):
        p = HERE / 'pictures' / name; b = p.read_bytes() if p.is_file() else b''
        if png_size(b) != size: raise Problem(f'converter/pictures/{name} is missing or not a PNG of {size[0]} x {size[1]}')
        got[name] = b
    return got


def sfo(values):
    keys = data = index = b''
    for k in sorted(values):
        v = values[k]; raw = struct.pack('<I', v) if isinstance(v, int) else v.encode() + b'\0'; room = 4 if isinstance(v, int) else max((len(raw) + 3) & ~3, 128 if k == 'TITLE' else 4)
        index += struct.pack('<HBBIII', len(keys), 4, 4 if isinstance(v, int) else 2, len(raw), room, len(data)); keys += k.encode() + b'\0'; data += raw.ljust(room, b'\0')
    keys = keys.ljust((len(keys) + 3) & ~3, b'\0'); start = 20 + len(index); return struct.pack('<4sIIII', b'\0PSF', 0x101, start, start + len(keys), len(values)) + index + keys + data


def pbp(prx, pics):
    parts = [sfo({'BOOTABLE': 1, 'CATEGORY': 'MG', 'DISC_ID': 'W4MP53096', 'DISC_VERSION': '1.00', 'MEMSIZE': 1, 'PARENTAL_LEVEL': 1, 'PSP_SYSTEM_VER': '6.60', 'REGION': 0x8000, 'TITLE': TITLE}), pics.get('ICON0.PNG', b''), b'', b'', pics.get('PIC1.PNG', b''), b'', prx, b'']
    at, table = 40, []
    for p in parts: table.append(at); at += len(p)
    return struct.pack('<4sI8I', b'\0PBP', 0x10000, *table) + b''.join(parts)


# ---------------------------------------------------------------- the folder, the memory stick
def same(a, b):
    """Large files by size and 64 samples, small ones completely."""
    if not b.is_file() or a.stat().st_size != b.stat().st_size: return False
    n = a.stat().st_size
    with open(a, 'rb') as x, open(b, 'rb') as y:
        if n <= 16 << 20: return x.read() == y.read()
        for k in range(65):
            at = min(n - 4096, n * k // 64); x.seek(at); y.seek(at)
            if x.read(4096) != y.read(4096): return False
    return True


def copy_new(src, dst, log, progress=None):
    todo = [p for p in sorted(src.rglob('*')) if p.is_file() and not same(p, dst / p.relative_to(src))]; need = sum(p.stat().st_size for p in todo); dst.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(dst).free < need + (1 << 20): raise Problem(f'Not enough room: {need >> 20} MB are needed in {dst}')
    done = 0
    for d in [p for p in src.rglob('*') if p.is_dir()]: (dst / d.relative_to(src)).mkdir(parents=True, exist_ok=True)
    for p in todo:
        q = dst / p.relative_to(src); t = q.with_name(q.name + '.part')
        with open(p, 'rb') as a, open(t, 'wb') as b:
            while c := a.read(1 << 20): b.write(c); done += len(c); progress and progress(done / max(1, need))
        os.replace(t, q); log(f'{q.name}: {p.stat().st_size / 1e6:.1f} MB')
    if not todo: log('everything there already')


def stick_folder(place):
    """The game's folder for what the user names: a drive, its PSP folder or PSP/GAME."""
    p = Path(place)
    if not p.is_dir(): raise Problem(f'There is no folder {place}')
    if p.name.upper() == 'GAME': return p / FOLDER
    if p.name.upper() == 'PSP': return p / 'GAME' / FOLDER
    if (p / 'PSP').is_dir(): return p / 'PSP' / 'GAME' / FOLDER
    raise Problem(f'{place} has no folder PSP: is this the memory stick?')


def convert(iso, out=None, install=None, log=print, step=lambda i: None, progress=None, stored=True, films='all'):
    out = Path(out or ROOT / 'output'); step(0); disc, elf = check(iso); pics = pictures(); log(f'Worms 4: Mayhem, PAL ({PROGRAM}), {len(disc.files)} files')
    if install: stick_folder(install)                           # say so before the work, not after it
    step(1); program = translate(elf, log)
    step(2); prx = build_loader(log)
    step(3); made = videos(disc, log, films, progress)
    step(4); data = pack(disc, log, stored, made)
    step(5); folder = out / 'PSP' / 'GAME' / FOLDER; (folder / 'disc').mkdir(parents=True, exist_ok=True); (folder / 'walk').mkdir(exist_ok=True)
    (folder / 'EBOOT.PBP').write_bytes(pbp(prx.read_bytes(), pics))
    for n in ('image.bin', 'stubs.bin', 'hot.bin'): shutil.copyfile(program / n, folder / n)
    target = folder / 'disc' / 'disc.iso'
    if not same(data, target):
        target.unlink(missing_ok=True)
        try: os.link(data, target)                              # no second copy of the large file on the same drive
        except OSError: shutil.copyfile(data, target)
    log(f'finished: {folder}, {sum(p.stat().st_size for p in folder.rglob("*") if p.is_file()) >> 20} MB')
    if install: step(6); copy_new(folder, stick_folder(install), log, progress)
    return folder


if __name__ == '__main__':
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0]); a.add_argument('image'); a.add_argument('--out'); a.add_argument('--install', metavar='PLACE'); a.add_argument('--deflated', action='store_true', help='leave DATA.ZIP compressed: 200 MB less, longer loading')
    a.add_argument('--videos', default='all', metavar='LANGUAGES', help='all, none, or names with commas: ' + ', '.join(LANGUAGES).lower())
    o = a.parse_args(); t = time.time()
    try: convert(o.image, o.out, o.install, step=lambda i: print(f'[{i + 1}/{len(STEPS)}] {STEPS[i]}', flush=True), stored=not o.deflated, films=o.videos); print(f'{time.time() - t:.0f} s')
    except Problem as e: sys.exit(f'Problem: {e}')
