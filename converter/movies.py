"""The videos of the disc for the PSP: MPEG-2 with plain PCM (.PSS) -> MPEG-1 480 x 272 at most with MP2 sound (.MPG), which runtime/boot/movie.c plays."""
import struct


def split(chunks, video, sound):
    """Takes a PSS apart: the pictures as they are to the file video, the PCM as 16 bits stereo to sound. Returns (rate, bytes of sound, ms the sound starts after the pictures)."""
    b = bytearray(); first = {}; head = bytearray(); info = None; left = b''; done = 0
    def pts(p): return ((p[3] >> 1 & 7) << 30 | p[4] << 22 | p[5] >> 1 << 15 | p[6] << 7 | p[7] >> 1) if p[1] & 0x80 else None
    end = False; source = iter(chunks)
    while not end:
        part = next(source, None)
        if part is None: end = True
        else: b += part
        i = 0
        while i + 14 <= len(b):
            if b[i:i + 3] != b'\0\0\1':
                j = b.find(b'\0\0\1', i + 1)
                if j < 0: i = max(i, len(b) - 2); break
                i = j; continue
            k = b[i + 3]
            if k == 0xba: n = 14 + (b[i + 13] & 7)
            elif k == 0xb9: n = 4
            elif k < 0xbb: n = 4                              # not a packet: damaged, look on
            else: n = 6 + (b[i + 4] << 8 | b[i + 5])
            if i + n > len(b): break
            if k in (0xe0, 0xbd):
                p = bytes(b[i + 6:i + n]); t = pts(p); data = p[3 + p[2]:]
                if t is not None: first.setdefault(k, t)
                if k == 0xe0: video.write(data)
                else:
                    data = data[4:]                            # stream number of the PS2 library
                    if info is None:
                        head += data
                        if len(head) < 40: i += n; continue
                        if head[:4] != b'SShd' or head[32:36] != b'SSbd': raise ValueError('unknown sound in the video')
                        kind, rate, channels, gap = struct.unpack('<4I', head[8:24]); info = (rate, gap)
                        if kind != 1 or channels != 2 or not gap: raise ValueError(f'unknown sound in the video ({kind}, {channels})')
                        data = bytes(head[40:])
                    left += data; whole = len(left) // (2 * info[1]) * 2 * info[1]
                    for o in range(0, whole, 2 * info[1]):
                        l, r = left[o:o + info[1]], left[o + info[1]:o + 2 * info[1]]; m = bytearray(2 * info[1]); m[0::4], m[1::4], m[2::4], m[3::4] = l[0::2], l[1::2], r[0::2], r[1::2]; sound.write(m)
                    done += whole; left = left[whole:]
            i += n
        del b[:i]
    return (info[0] if info else 0), done, (first.get(0xbd, 0) - first.get(0xe0, 0)) / 90


def size_for(w, h):
    """All videos are made for 4:3. 368 x 272 is that on the PSP's screen (to 1.5 %) in whole blocks of 16."""
    return 368, 272


def ffmpeg(work, log):
    """ffmpeg of the system, else the one of the Python package imageio-ffmpeg, fetched once into the work folder. None: there is none."""
    import shutil, subprocess, sys
    own = shutil.which('ffmpeg')
    if own: return own
    place = work / 'ffmpeg'
    def there(): return next(iter(sorted((place / 'imageio_ffmpeg' / 'binaries').glob('ffmpeg*'))), None)
    if not there():
        log('ffmpeg is fetched (Python package imageio-ffmpeg, about 30 to 100 MB) ...')
        r = subprocess.run([sys.executable, '-m', 'pip', 'install', '--quiet', '--disable-pip-version-check', '--no-deps', '--only-binary', ':all:', '--target', str(place), 'imageio-ffmpeg'], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=600)
        if r.returncode: log(r.stderr[-500:])
    return there()


def convert(program, chunks, target):
    """One PSS to one MPG. The bit rate is limited: the PSP reads and decodes it on the side."""
    import subprocess
    pic, snd, part = (target.with_suffix(s) for s in ('.m2v', '.pcm', '.part'))
    try:
        with open(pic, 'wb') as v, open(snd, 'wb') as a: rate, n, late = split(chunks, v, a)
        w, h = size_for(0, 0); sound = ['-itsoffset', f'{late / 1000:.3f}', '-f', 's16le', '-ar', str(rate), '-ac', '2', '-i', str(snd)] if n else ['-f', 'lavfi', '-i', 'anullsrc=r=44100:cl=stereo', '-shortest']
        r = subprocess.run([str(program), '-loglevel', 'error', '-y', '-i', str(pic), *sound, '-map', '0:v', '-map', '1:a', '-vf', f'scale={w}:{h}:flags=lanczos', '-r', '25', '-c:v', 'mpeg1video', '-q:v', '4', '-maxrate', '2000k', '-bufsize', '700k',
                            '-bf', '2', '-g', '25', '-threads', '2', '-c:a', 'mp2', '-ar', '44100', '-ac', '2', '-b:a', '160k', '-f', 'mpeg', str(part)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=600)
        if r.returncode or not part.stat().st_size: raise ValueError(f'ffmpeg: {r.stderr[-400:]}')
        part.replace(target)
    finally:
        for p in (pic, snd, part): p.unlink(missing_ok=True)
