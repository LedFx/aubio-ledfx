"""Train the kick-vs-bass classifier of aubio.drums (2026-12-19).

usage: train_kick.py TRAIN.npz MODELDIR

TRAIN.npz holds, for the kick hits of many tracks in order: X, their stage 1
features from kick_features.kick_hits() (n, 114, or more: the rest is
ignored), t, their times in seconds, track, the index of their track, and y,
their labels: 1 a kick drum, 0 not a kick (a bass note or anything else), -1
unknown (left out). The model was trained on four sets:

- synth: 441 synthetic 30 s mixtures of drum stems (Slakh2100, E-GMD) with
  bass and other stems (Slakh2100), labelled from the drum MIDI: a hit is a
  kick if a kick note starts 60 ms before to 30 ms after it
  (kick_features.label);
- fmaweak: 198 dance tracks of the Free Music Archive (CC BY / BY-SA), 120 s
  each, labelled from their beats (Beat This!): a hit 30 ms before to 70 ms
  after a beat inside a groove, where at least 6 of the 8 beats around have
  a hit, is a kick; one more than 100 ms from any beat is not;
- rfweak: 77 four-to-the-floor tracks of the Raveform dataset, labelled the
  same way from their annotated beats, within the drops;
- rfstem: the 99 Raveform tracks of the training split (those 77 among
  them), labelled from kick onsets found in a separated kick stem (Demucs
  htdemucs, then drumsep on its drum stem; both MIT), in a 4-minute window:
  the rule of synth with those onsets for the MIDI kicks.

The model has two stages, each LightGBM's binary classifier with 60 rounds
of 7 leaves (the hyper-parameters of the research model it ports):

- stage 1 on the 114 features of the hit;
- stage 2 on those and the template features (kick_features.
  template_features): how the hit's band and low bin levels differ from an
  average of the earlier hits of its track that stage 1 found likely kicks.
  To train it, stage 1's probabilities on the training tracks are
  out-of-fold: 4 folds of the tracks, drawn with numpy's default_rng(0).

Writes MODELDIR/stage1.txt and MODELDIR/stage2.txt for export_kick_model.py.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kick_features as kf  # noqa: E402


def fit(X, y):
    import lightgbm as lgb
    m = y >= 0
    return lgb.LGBMClassifier(n_estimators=60, num_leaves=7, learning_rate=0.1, min_child_samples=40,
                              subsample=0.8, subsample_freq=1, colsample_bytree=0.6, verbose=-1, n_jobs=4,
                              is_unbalance=True).fit(X[m], y[m])


def train(X, t, track, y, nfold=4, seed=0):
    """the two stages; returns them and the training set of stage 2"""
    X = np.asarray(X, np.float32)[:, :kf.NFEAT1]
    ids, first = np.unique(track, return_index=True)
    ids = ids[np.argsort(first)]             # the tracks in their order
    fold = dict(zip(ids, np.random.default_rng(seed).integers(0, nfold, len(ids))))
    f = np.array([fold[k] for k in track])
    p0 = np.zeros(len(X))
    for k in range(nfold):
        m = fit(X[f != k], y[f != k])
        p0[f == k] = m.predict_proba(X[f == k])[:, 1]
    stage1 = fit(X, y)
    X2 = np.zeros((len(X), kf.NFEAT), np.float32)
    for k in ids:
        i = np.flatnonzero(track == k)
        X2[i] = np.hstack([X[i], kf.template_features(X[i], t[i], p0[i])])
    return stage1, fit(X2, y), X2


if __name__ == "__main__":
    z = np.load(sys.argv[1])
    y = z["y"]
    stage1, stage2, _ = train(z["X"], z["t"], z["track"], y)
    os.makedirs(sys.argv[2], exist_ok=True)
    stage1.booster_.save_model(os.path.join(sys.argv[2], "stage1.txt"))
    stage2.booster_.save_model(os.path.join(sys.argv[2], "stage2.txt"))
    print("trained on %d hits of %d tracks: %d kicks, %d not"
          % ((y >= 0).sum(), len(np.unique(z["track"])), (y == 1).sum(), (y == 0).sum()))
