import json, sys
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
B = os.path.join(DATA_WORK, 'scores')
ms = ['chroma', 'chroma_ema', 'yinfft', 'pyinfft', 'notes', 'nfdsp', 'nnraw', 'nfnn']
sets = ['maestro', 'musicnet', 'guitarset', 'rwcpop', 'babyslakh']
setting = sys.argv[1]; metric = sys.argv[2] if len(sys.argv) > 2 else 'F1'
print(f'{setting} test {metric} [95% CI]; thr/lag chosen on validation')
print('method'.ljust(11), 'lag'.ljust(6), ' '.join(s.ljust(20) for s in sets))
for m in ms:
    r = json.load(open(f'{B}/final-{m}.json'))[f'{m}-{setting}']
    hop_ms = 500 / 30 if setting != '44k' else 512 / 44.1
    cells: list[str] = []
    for s in sets:
        t = r['test'].get(s)
        if not t: cells.append('-'.ljust(20)); continue
        p = t['point'][metric]; lo, hi = t['ci'][metric]
        cells.append(f'{p:.3f} [{lo:.3f},{hi:.3f}]'.ljust(20))
    print(m.ljust(11), f"{r['lag'] * hop_ms:.0f}ms".ljust(6), ' '.join(cells))
