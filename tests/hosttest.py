#!/usr/bin/env python3
"""hosttest.py [-t] [-o OUTDIR] [TEST...]

Builds the 386 / PC-9821 variant for the host (C drawing and sound code, no KMS)
with AddressSanitizer + UBSan (-t: ThreadSanitizer) and runs tests/t_*.c against it.
Needs gcc and the SDL 1.2 headers and library of the host."""
import os, subprocess, sys, glob
from concurrent.futures import ThreadPoolExecutor
top = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]; san = ['-fsanitize=address,undefined', '-fno-sanitize=shift,alignment,signed-integer-overflow']
out = os.path.join(top, 'obj', 'hosttest'); names = []
while args:
    a = args.pop(0)
    if a == '-t': san = ['-fsanitize=thread']; out += '-tsan'
    elif a == '-f': f = args.pop(0); san = san + [f]; out += f
    elif a == '-o': out = os.path.abspath(args.pop(0))
    else: names.append(a)
tdir = os.path.join(top, 'tests')
os.makedirs(out + '/inc', exist_ok=True); os.chdir(top + '/sdl')
h = open('raspberrypi386/compiler.h').read().replace('#define\tOPNGENARM', '')
p = out + '/inc/compiler.h'
if not os.path.exists(p) or open(p).read() != h: open(p, 'w').write(h)
open(out + '/inc/SDL_ttf.h', 'w').write('typedef struct _TTF_Font TTF_Font;\n' if False else open(tdir + '/SDL_ttf_stub.h').read())
c = {'arm/parts.s': '../common/parts.c', 'arm/opngeng.s': '../sound/opngeng.c', 'arm/psggeng.s': '../sound/psggeng.c',
     'arm/sdraw.s': '../vram/sdraw.c', 'arm/makegrph.s': '../vram/makegrph.c'}
src = [c.get(s, s) for s in open('sources-386.txt').read().split() if s != './kmsdisp.c']
src += [s for s in open('sources-pc9821.txt').read().split() if 'sdrawex' not in s] + [tdir + '/kmsstub.c']
inc = [out + '/inc'] + ('.. ../common ../codecnv ../i386c ../i386c/ia32 ../i386c/ia32/instructions ../i386c/ia32/instructions/fpu '
    '../mem ../io ../cbus ../bios ../lio ../vram ../sound ../sound/vermouth ../sound/getsnd ../fdd ../font ../generic '
    '../embed ../embed/menu ../embed/menubase .').split()
fl = ['-std=gnu17', '-g', '-O1', '-fno-pie', '-fsigned-char', '-fno-strict-aliasing', '-w', '-fpermissive', '-Darm_pc=gregs[REG_RIP]',
      '-D_GNU_SOURCE=1', '-D_REENTRANT', '-DSUPPORT_PC9821', '-DSUPPORT_CRT31KHZ'] + ['-I' + i for i in inc] + san
fl += subprocess.check_output(['sdl-config', '--cflags'], text=True).split()
def cc(s):
    o = out + '/' + os.path.basename(s)[:-2] + '.o'
    if os.path.exists(o) and os.path.getmtime(o) > newest: return o, s, 0, ''
    x = ['-Dmain=np2_main', '-DSDL_main=np2_main'] if s.endswith('/np2.c') else []
    r = subprocess.run(['gcc', '-c'] + fl + x + ['-o', o, s], capture_output=True, text=True)
    return o, s, r.returncode, r.stderr
newest = max(os.path.getmtime(f) for d, _, fs in os.walk(top) if '/obj' not in d and '/.git' not in d and '/tests' not in d
             for f in (os.path.join(d, x) for x in fs))
objs = []
with ThreadPoolExecutor(os.cpu_count()) as ex:
    for o, s, rc, err in ex.map(cc, src):
        objs.append(o)
        if rc: sys.exit('FAIL ' + s + '\n' + err[:2000])
bad = 0
for t in sorted(glob.glob(tdir + '/t_*.c')):
    n = os.path.basename(t)[2:-2]
    if names and n not in names: continue
    if ('tsan' in open(t).readline()) != ('-fsanitize=thread' in san): continue
    r = subprocess.run(['gcc'] + fl + ['-no-pie', '-o', out + '/t_' + n, t]  + [o for o in objs if not (n == 'upsample' and o.endswith('/soundmng.o'))] + ['-lm', '-lSDL', '-lpthread'] + (['-Wl,--wrap=exception'] if n in ('paging', 'vmem') else []), capture_output=True, text=True)
    if r.returncode: sys.exit('LINK ' + n + '\n' + r.stderr[-3000:])
    w = out + '/work'; os.makedirs(w, exist_ok=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ASAN_OPTIONS='detect_leaks=0',
               UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1', TSAN_OPTIONS='exitcode=66:detect_deadlocks=0')
    r = subprocess.run([out + '/t_' + n], cwd=w, env=env, capture_output=True, text=True, timeout=300)
    print(('ok   ' if not r.returncode else 'FAIL ') + n, r.stdout.strip()[-400:])
    if 'checked' in r.stderr: print(r.stderr.strip()[-60:])
    if r.returncode: bad = 1; print(r.stderr[:int(os.environ.get("ERRMAX", 3500))])
sys.exit(bad)
