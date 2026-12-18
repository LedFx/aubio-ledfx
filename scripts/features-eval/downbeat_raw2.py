
import numpy as np, json, warnings
warnings.filterwarnings("ignore")
import downbeat_proto as dp
data = dp.load("ref")
for k in range(4):
    sub = [dict(x, tb=x["tb"][k:], F=x["F"][k:], y=x["y"][k:]) for x in data]
    for decay in (0.99, 0.995):
        preds = [dp.track(x["F"][:, 2], decay) for x in sub]
        print("start", k, decay, json.dumps(dp.evaluate(sub, preds)))
    preds = [np.arange(len(x["tb"])) % 4 for x in sub]
    print("start", k, "count", json.dumps(dp.evaluate(sub, preds)))
