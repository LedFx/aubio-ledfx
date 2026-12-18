
import numpy as np, json, warnings
warnings.filterwarnings("ignore")
import downbeat_proto as dp
for source in ("ref", "aubio"):
    data = dp.load(source)
    for decay in (0.98, 0.99, 0.995):
        for name, col in (("band_chg raw", 2),):
            preds = [dp.track(x["F"][:, col], decay) for x in data]
            print(source, name, decay, json.dumps(dp.evaluate(data, preds)))
    # trivial baseline: the first beat is a downbeat
    preds = [np.arange(len(x["tb"])) % 4 for x in data]
    print(source, "count from first beat", json.dumps(dp.evaluate(data, preds)))
