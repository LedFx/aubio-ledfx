"""The order of the network's weights in the model file of aubio.livebeat, for a model
of github.com/CPJKU/beat_this_live. src/tempo/livebeat_net.h reads them in this order."""

from collections.abc import Callable, Iterator

import torch
from torch import Tensor, nn

# a parameter, and how its values are arranged in the file
Part = tuple[Tensor, Callable[[Tensor], Tensor]]


def plain(w: Tensor) -> Tensor:
    return w


def panels(w: Tensor) -> Tensor:
    """[panel of 16 outputs][input][16]"""
    outputs, inputs = w.shape
    return w.reshape(outputs // 16, 16, inputs).permute(0, 2, 1)


def fold_norms(model: nn.Module) -> None:
    """Bring each batch norm into the convolution before it, so that only its bias is
    left. That of the input keeps its scale, too."""
    with torch.no_grad():
        front = model.frontend
        norm = front.stem.bn1d
        scale = norm.weight / torch.sqrt(norm.running_var + norm.eps)
        norm.bias -= norm.running_mean * scale
        norm.weight.copy_(scale)
        forget(norm)
        pairs = [(front.stem.conv2d, front.stem.bn2d)]
        pairs += [(block.conv2d, block.norm) for block in front.blocks]
        for conv, norm in pairs:
            scale = norm.weight / torch.sqrt(norm.running_var + norm.eps)
            conv.conv.weight *= scale[:, None, None, None]
            norm.bias -= norm.running_mean * scale
            norm.weight.fill_(1.0)
            forget(norm)


def forget(norm: nn.Module) -> None:
    norm.running_mean.zero_()
    norm.running_var.fill_(1.0 - norm.eps)


def attention(a: nn.Module) -> Iterator[Part]:
    yield a.norm.gamma, plain
    yield a.to_qkv.weight, panels
    yield a.to_gates.weight, plain
    yield a.to_gates.bias, plain
    yield a.to_out[0].weight, panels


def feed_forward(f: nn.Module) -> Iterator[Part]:
    yield f.net[0].gamma, plain
    yield f.net[1].weight, panels
    yield f.net[1].bias, plain
    yield f.net[4].weight, panels
    yield f.net[4].bias, plain


def convolution(c: nn.Module, norm: nn.Module) -> Iterator[Part]:
    for t in range(3):  # output, input, frequency, time

        def at(w: Tensor, t: int = t) -> Tensor:
            return panels(w[..., t].permute(0, 2, 1).reshape(w.shape[0], -1))

        yield c.conv.weight, at
    yield norm.bias, plain


def parts(model: nn.Module) -> Iterator[Part]:
    """All but the last, the frequencies of the rotations."""
    front = model.frontend
    yield front.stem.bn1d.weight, plain
    yield front.stem.bn1d.bias, plain
    yield from convolution(front.stem.conv2d, front.stem.bn2d)
    for block in front.blocks:
        yield from attention(block.partial.attnF)
        yield from feed_forward(block.partial.ffF)
        yield from attention(block.partial.attnT)
        yield from feed_forward(block.partial.ffT)
        yield from convolution(block.conv2d, block.norm)
    yield (
        front.linear.weight,
        lambda w: panels(w.reshape(128, 256, 4).permute(0, 2, 1).reshape(128, 1024)),
    )
    yield front.linear.bias, plain
    for a, f in model.transformer_blocks.layers:
        yield from attention(a)
        yield from feed_forward(f)
    yield model.transformer_blocks.norm.gamma, plain
    yield model.task_heads.beat_downbeat_lin.weight, plain
    yield model.task_heads.beat_downbeat_lin.bias, plain


def padded(n: int) -> int:
    return (n + 15) // 16 * 16


def read(model: nn.Module) -> Tensor:
    """The weights of a model whose norms are folded, in the file's order."""
    values = []
    for w, arrange in parts(model):
        flat = arrange(w.detach()).reshape(-1)
        values.append(nn.functional.pad(flat, (0, padded(len(flat)) - len(flat))))
    values.append(rotations(model)[0].detach().reshape(-1))
    return torch.cat(values)


def write(model: nn.Module, values: Tensor, frequencies: Tensor) -> None:
    """The other way: give a model the weights of a file."""
    at = 0
    with torch.no_grad():
        model.frontend.stem.bn1d.weight.fill_(1.0)
        fold_norms(model)
        for w, arrange in parts(model):
            places = arrange(torch.arange(w.numel()).view(w.shape)).reshape(-1)
            w.view(-1)[places] = values[at : at + len(places)]
            at += padded(len(places))
        for f in rotations(model):
            f.copy_(frequencies)
    if at + 16 != len(values):
        raise ValueError(f"{len(values)} weights, not {at + 16}")


def rotations(model: nn.Module) -> list[Tensor]:
    """each only once, as layers share them"""
    found = {
        id(m.rotary_embed.freqs): m.rotary_embed.freqs
        for m in model.modules()
        if getattr(m, "rotary_embed", None) is not None
    }
    return list(found.values())
