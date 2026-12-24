"""Build a test copy of the game: big files hardlinked (read-only use), small files copied,
so the original install is never written to. Usage: make_testcopy.py SRC DST"""
import os, sys, shutil
src, dst = sys.argv[1], sys.argv[2]
SKIP_TOP = {'Soundtrack', 'portal2_linux', 'portal2_osx', 'sdk_content'}
LIMIT = 1 << 20
n_link = n_copy = 0
for root, dirs, files in os.walk(src):
    rel = os.path.relpath(root, src)
    top = rel.split(os.sep)[0]
    if rel == '.':
        dirs[:] = [d for d in dirs if d not in SKIP_TOP and not (d.startswith('portal2_') and d not in ('portal2_dlc1', 'portal2_dlc2'))]
    out = os.path.join(dst, rel)
    os.makedirs(out, exist_ok=True)
    for f in files:
        s = os.path.join(root, f); d = os.path.join(out, f)
        if os.path.exists(d): continue
        if os.path.getsize(s) >= LIMIT and not f.lower().endswith(('.cfg', '.txt', '.ini', '.sav', '.tga')):
            os.link(s, d); n_link += 1
        else:
            shutil.copy2(s, d); n_copy += 1
print('linked', n_link, 'copied', n_copy)
