"""Parallel ranged download of one URL into a file (preallocated), then md5."""
import sys, os, threading, urllib.request, hashlib, time
url, out, nparts = sys.argv[1], sys.argv[2], int(sys.argv[3])
md5 = sys.argv[4] if len(sys.argv) > 4 else None
req = urllib.request.Request(url, method='HEAD')
size = None
with urllib.request.urlopen(urllib.request.Request(url, headers={'Range': 'bytes=0-0'})) as r:
    cr = r.headers.get('Content-Range'); size = int(cr.split('/')[1])
print('size', size, flush=True)
with open(out, 'ab') as f: f.truncate(size)
part = (size + nparts - 1) // nparts
done = [0]*nparts
def work(i):
    a = i*part; b = min(size, (i+1)*part) - 1
    pos = a
    while pos <= b:
        try:
            r = urllib.request.urlopen(urllib.request.Request(url, headers={'Range': f'bytes={pos}-{b}'}), timeout=120)
            with open(out, 'r+b') as f:
                f.seek(pos)
                while True:
                    chunk = r.read(1<<20)
                    if not chunk: break
                    f.write(chunk); pos += len(chunk); done[i] = pos - a
        except Exception as e:
            print('retry', i, pos, e, flush=True); time.sleep(5)
ts = [threading.Thread(target=work, args=(i,)) for i in range(nparts)]
[t.start() for t in ts]
t0 = time.time()
while any(t.is_alive() for t in ts):
    time.sleep(60); print(f'{sum(done)/1e9:.2f} GB in {time.time()-t0:.0f}s', flush=True)
if md5:
    h = hashlib.md5()
    with open(out, 'rb') as f:
        for c in iter(lambda: f.read(1<<24), b''): h.update(c)
    print('md5', h.hexdigest(), 'expected', md5, 'OK' if h.hexdigest()==md5 else 'MISMATCH', flush=True)
print('DONE', flush=True)
