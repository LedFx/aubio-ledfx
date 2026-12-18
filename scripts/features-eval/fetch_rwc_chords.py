
import sys, json, urllib.request, os, numpy as np, soundfile as sf
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fp  # noqa: E402  (puts the rig on sys.path)
from ledfx_rig import corpus  # noqa: E402
OUT = Path(fp.FD + "/rwc-chords")
URL = "https://zenodo.org/api/records/18656623/files/RWC-P.zip/content"
ANN = "https://raw.githubusercontent.com/rwc-music/rwc-annotations/0a1a6c31dbe73a7f5d44f7caef8cd0999402a4c2/01_annotations_preprocessed/chords/RWC-P/RWC_P{:03d}.csv"
rfs = {}
rfm = corpus._rangefile(URL, rfs)
rf, members = rfm
START, LEN = 20.0, 60.0
for i in [int(a) for a in sys.argv[1:]] or range(1, 13):
    key = f"RWC_P{i:03d}"
    if (OUT / f"{key}.wav").exists(): continue
    name = f"RWC-P/{key}.wav"
    print(key, members[name], flush=True)
    tmp = OUT / f"{key}.full.wav"
    corpus._zip_member_to(rfm, name, tmp)
    x, sr, bits = corpus.read_file_excerpt(tmp, START, LEN)
    y = corpus.to_target(x, sr, 30000)
    sf.write(str(OUT / f"{key}.wav"), y, 30000, subtype="FLOAT")
    tmp.unlink()
    ann = urllib.request.urlopen(ANN.format(i)).read()
    (OUT / f"{key}.chords.csv").write_bytes(ann)
    json.dump({"start": START, "length": LEN, "member": name}, open(OUT / f"{key}.json", "w"))
    print(key, len(y)/30000, flush=True)
