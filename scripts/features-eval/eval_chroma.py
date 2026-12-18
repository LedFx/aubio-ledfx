
"""Chroma on RWC Popular with chord annotations: major/minor triad template matching (2026-12-18)."""
import glob, json, numpy as np, warnings, time
warnings.filterwarnings("ignore")
import mir_eval, aubio, librosa
import fp
D = fp.FD + "/rwc-chords"
NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
T = []; L = []
for r in range(12):
    for q, nm in ((4, "maj"), (3, "min")):
        v = np.zeros(12); v[[r, (r + q) % 12, (r + 7) % 12]] = 1; T.append(v / np.linalg.norm(v)); L.append(f"{NAMES[r]}:{nm}")
T = np.array(T)

def label(C, times, alpha):
    """causal: exponential smoothing with factor alpha per hop, then the nearest triad"""
    out = []; s = np.zeros(12)
    for c in C:
        s = alpha * s + (1 - alpha) * c
        n = np.linalg.norm(s)
        out.append("N" if n < 1e-6 else L[int(np.argmax(T @ (s / n)))])
    return out

def score(times, labs, ann, start, length):
    ref = [(a - start, b - start, c) for a, b, c in ann if b > start and a < start + length]
    ri = np.array([[max(0, a), min(length, b)] for a, b, _ in ref]); rl = [c for _, _, c in ref]
    ei = np.stack([times - fp.HOP / fp.SR, times], 1)
    ri2, rl2 = mir_eval.util.adjust_intervals(ri, rl, t_min=0, t_max=length, start_label="N", end_label="N")
    ei2, el2 = mir_eval.util.adjust_intervals(ei, labs, t_min=0, t_max=length, start_label="N", end_label="N")
    I, r_, e_ = mir_eval.util.merge_labeled_intervals(ri2, rl2, ei2, el2)
    d = mir_eval.util.intervals_to_durations(I)
    return mir_eval.chord.weighted_accuracy(mir_eval.chord.majmin(r_, e_), d)

def main():
  res = {"aubio": [], "librosa_stft": [], "librosa_cqt": []}; cost = []
  for wav in sorted(glob.glob(f"{D}/RWC_P*.wav")):
      if wav.endswith(".full.wav"): continue
      key = wav[:-4]; meta = json.load(open(key + ".json"))
      ann = [(float(a), float(b), c) for a, b, c in (l.split(";") for l in open(key + ".chords.csv").read().split("\n")[1:] if l.strip())]
      x = fp.load(wav); n = len(x) // fp.HOP; times = (np.arange(n) + 1) * fp.HOP / fp.SR
      pv = aubio.pvoc(4096, fp.HOP); ch = aubio.chroma(4096, fp.SR)
      C = np.empty((n, 12)); t0 = time.perf_counter()
      for i in range(n):
          C[i] = ch(pv(x[i * fp.HOP:(i + 1) * fp.HOP]))
      cost.append((time.perf_counter() - t0) / n)
      a = 0.97  # about 0.55 s
      res["aubio"].append(score(times, label(C, times, a), ann, meta["start"], meta["length"]))
      Cs = librosa.feature.chroma_stft(y=x, sr=fp.SR, n_fft=4096, hop_length=fp.HOP, center=False).T
      ts = (np.arange(len(Cs)) * fp.HOP + 4096) / fp.SR
      res["librosa_stft"].append(score(ts, label(Cs, ts, a), ann, meta["start"], meta["length"]))
      Cq = librosa.feature.chroma_cqt(y=x, sr=fp.SR, hop_length=fp.HOP).T
      tq = (np.arange(len(Cq)) * fp.HOP) / fp.SR + fp.HOP / fp.SR
      res["librosa_cqt"].append(score(tq, label(Cq, tq, a), ann, meta["start"], meta["length"]))
      print(key[-8:], {k: round(v[-1], 3) for k, v in res.items()}, flush=True)
  print("majmin weighted accuracy, mean of", len(res["aubio"]), "excerpts:", {k: round(float(np.mean(v)), 3) for k, v in res.items()})
  print("pvoc(4096)+chroma per hop, python loop, us:", round(np.median(cost) * 1e6, 1))

if __name__ == "__main__":
  main()
