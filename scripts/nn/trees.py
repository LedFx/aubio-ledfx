"""LightGBM boosters as src/nn/nn.c runs them (aubio_nn_trees_t) (2026-12-20)."""
from typing import NamedTuple, Protocol, cast

import numpy as np
import numpy.typing as npt

from nn.cheader import carr, ints, table


class Booster(Protocol):
    """what flatten() reads of a lightgbm.Booster"""
    def dump_model(self) -> dict[str, object]: ...


Node = dict[str, object]


def _node(v: object) -> Node:
    assert isinstance(v, dict)
    return cast(Node, v)


def _num(v: object) -> float:
    assert isinstance(v, (int, float))
    return float(v)


class Flat(NamedTuple):
    """a booster's trees flattened: internal nodes, and leaves as ~index"""
    roots: list[int]
    feat: list[int]
    thr: list[np.float32]
    left: list[int]
    right: list[int]
    leaf: list[float]


def flatten(bst: Booster) -> Flat:
    """flatten the boosted trees of a lightgbm.Booster: each split must be
    x <= threshold with no missing-value handling"""
    dm = bst.dump_model()
    f = Flat([], [], [], [], [], [])

    def walk(n: Node) -> int:
        if "leaf_value" in n:
            f.leaf.append(_num(n["leaf_value"]))
            return ~(len(f.leaf) - 1)
        assert n["decision_type"] == "<=", n["decision_type"]
        assert n.get("missing_type", "None") == "None", n.get("missing_type")
        i = len(f.feat)
        f.feat.append(int(_num(n["split_feature"])))
        # the largest float32 not above the threshold: x <= t then holds for
        # a float32 x exactly when LightGBM's double comparison does
        thr = _num(n["threshold"])
        t = np.float32(thr)
        if float(t) > thr:
            t = np.nextafter(t, np.float32(-np.inf))
        f.thr.append(t)
        f.left.append(0)
        f.right.append(0)
        f.left[i] = walk(_node(n["left_child"]))
        f.right[i] = walk(_node(n["right_child"]))
        return i
    info = dm["tree_info"]
    assert isinstance(info, list)
    for t in info:
        f.roots.append(walk(_node(_node(t)["tree_structure"])))
    assert max(len(f.feat), len(f.leaf)) < 32768, "tree indices are shorts"
    return f


def arrays(prefix: str, f: Flat) -> list[str]:
    """the six arrays of the trees, named prefix_root ... prefix_leaf"""
    return [carr(f"{prefix}_root", "short", f.roots, ints, 16),
            carr(f"{prefix}_feat", "unsigned char", f.feat, ints, 16),
            carr(f"{prefix}_thr", "float", f.thr),
            carr(f"{prefix}_left", "short", f.left, ints, 16),
            carr(f"{prefix}_right", "short", f.right, ints, 16),
            carr(f"{prefix}_leaf", "float", f.leaf)]


def trees_table(name: str, prefix: str, f: Flat, nclass: int) -> str:
    """the aubio_nn_trees_t of the arrays of arrays(prefix, f)"""
    return table("aubio_nn_trees_t", name, len(f.roots), nclass, *(f"{prefix}_{a}" for a in
                                                                   ("root", "feat", "thr", "left", "right", "leaf")))


def raw_scores(f: Flat, X: npt.ArrayLike, nclass: int = 1) -> npt.NDArray[np.float64]:
    """the summed leaves of each row of X by class, as aubio_nn_trees_sum
    gives them: float32 comparisons, a double sum of the float32 leaves"""
    F = np.asarray(X, np.float32)
    out = np.zeros((len(F), nclass))
    leaf = [float(np.float32(v)) for v in f.leaf]
    for k, x in enumerate(F):
        for t, n in enumerate(f.roots):
            while n >= 0:
                n = f.left[n] if x[f.feat[n]] <= f.thr[n] else f.right[n]
            out[k, t % nclass] += leaf[~n]
    return out
