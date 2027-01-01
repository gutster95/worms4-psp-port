"""Makes the zip for the GitHub release: python tools/run/release.py <version>  -> build/release/w4-psp-converter-<version>.zip
Only what the converter needs, and the loader ready built (our own code only), so that the user needs no toolchain. No tools for tests and measurements."""
import sys, zipfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(ROOT / 'converter')); import convert as c
FILES = ['README.md', 'LICENSE', 'convert.bat', 'convert.sh', 'convert.command', 'converter/convert.py', 'converter/movies.py', 'converter/server.py', 'converter/web/index.html',
         'converter/pictures/ICON0.PNG', 'converter/pictures/PIC1.PNG', 'runtime/boot/hooks.c',     # hooks.c: the translator reads from it which functions are replaced
         *(f'tools/recomp/{n}' for n in ('translate.py', 'stage2.py', 'functions.py', 'live.py', 'luiflow.py', 'patches.py', 'relayout.py', 'relocs.py', 'width.py', 'hot.txt', 'layout.json'))]
LICENCES = {'licences/me-core.txt': 'third_party/me-core/LICENSE.md', 'licences/pl_mpeg.txt': 'third_party/pl_mpeg/LICENSE'}
version = sys.argv[1]; name = f'w4-psp-converter-{version}'; out = ROOT / 'build' / 'release'; out.mkdir(parents=True, exist_ok=True); ready = c.HERE / 'loader' / 'w4boot.prx'
if ready.exists(): sys.exit(f'{ready} is in the way: the loader has to be built from the sources')
parts = {n: (ROOT / n).read_bytes() for n in FILES} | {n: (ROOT / p).read_bytes() for n, p in LICENCES.items()} | {'converter/loader/w4boot.prx': c.build_loader(print).read_bytes()}
with zipfile.ZipFile(out / f'{name}.zip', 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for n, b in sorted(parts.items()):
        if n.endswith(('.sh', '.command', '.py')): b = b.replace(b'\r\n', b'\n')
        if n.endswith('.bat'): b = b.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
        i = zipfile.ZipInfo(f'{name}/{n}', (2027, 1, 1, 0, 0, 0)); i.create_system = 3; i.external_attr = (0o100755 if n.endswith(('.sh', '.command')) else 0o100644) << 16; i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, b)
print(out / f'{name}.zip', (out / f'{name}.zip').stat().st_size, 'bytes,', len(parts), 'files')
