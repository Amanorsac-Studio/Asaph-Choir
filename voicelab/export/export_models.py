#!/usr/bin/env python3
"""export_models.py - trained models as ONNX files the app can run.

  python voicelab/export/export_models.py DIFFSINGER_DIR ACOUSTIC_EXP VARIANCE_EXP OUT_DIR

Run it with torch 2.5 (newer versions dropped the tracer DiffSinger's exporter needs).
BigVGAN must sit in DIFFSINGER_DIR/checkpoints/bigvgan, as voicelab/training/train.sh leaves it.
"""
import runpy
import sys
from pathlib import Path

import onnx
import onnxsim
import torch

_simplify = onnxsim.simplify


def simplify(*a, **k):
    model, ok = _simplify(*a, **k)
    del model.metadata_props[:]          # onnxsim's own counters stop two graphs from being merged
    return model, ok


def diffsinger(root, *args):
    sys.argv = [str(root / "scripts/export.py"), *map(str, args)]
    try:
        runpy.run_path(sys.argv[0], run_name="__main__")
    except SystemExit as e:
        if e.code:
            raise


class Up(torch.nn.Module):
    """BigVGAN's 2x up filter as a plain convolution that makes both output samples at once (much faster in
    ONNX Runtime than a transposed one). Channels go through as a batch, since they share the filter."""
    def __init__(self, old, channels):
        super().__init__()
        f, self.channels = old.filter.view(-1), channels
        taps = [[old.ratio * f[r + 11 - 2 * j] if 0 <= r + 11 - 2 * j < 12 else f.new_zeros(()) for j in range(7)]
                for r in range(2)]
        self.register_buffer("taps", torch.stack([torch.stack(t) for t in taps])[:, None])

    def forward(self, x):
        x = torch.nn.functional.pad(x.transpose(0, 1), (3, 3), mode="replicate")
        return torch.nn.functional.conv1d(x, self.taps).transpose(1, 2).reshape(1, self.channels, -1)


class Down(torch.nn.Module):
    def __init__(self, old):
        super().__init__()
        self.old = old.lowpass

    def forward(self, x):
        o = self.old
        x = torch.nn.functional.pad(x.transpose(0, 1), (o.pad_left, o.pad_right), mode="replicate")
        return torch.nn.functional.conv1d(x, o.filter, stride=o.stride).transpose(0, 1)


class Snake(torch.nn.Module):
    def __init__(self, old):
        super().__init__()
        self.register_buffer("a", old.alpha.detach().exp()[None, :, None])
        self.register_buffer("b", 1 / (old.beta.detach().exp()[None, :, None] + old.no_div_by_zero))

    def forward(self, x):
        s = torch.sin(x * self.a)
        return x + self.b * s * s


def exportable(model):
    for m in model.modules():
        if type(m).__name__ == "Activation1d":
            n = m.act.in_features
            m.upsample, m.downsample, m.act = Up(m.upsample, n), Down(m.downsample), Snake(m.act)
    return model


def expose_noise(path):
    """The random start becomes an input, so the same phrase is sung the same way every time."""
    m = onnx.load(str(path))
    (node,) = [n for n in m.graph.node if n.op_type.startswith("Random")]
    m.graph.node.remove(node)
    m.graph.input.append(onnx.helper.make_tensor_value_info(node.output[0], onnx.TensorProto.FLOAT, [1, 1, None, None]))

    def rename(graph):
        for n in graph.node:
            n.input[:] = ["noise" if i == node.output[0] else i for i in n.input]
            for a in n.attribute:
                if a.HasField("g"):
                    rename(a.g)
        for o in graph.output:
            if o.name == node.output[0]:
                raise SystemExit("the noise is handed straight out of a branch; give it a copy first")

    rename(m.graph)
    m.graph.input[-1].name = "noise"
    onnx.checker.check_model(m)
    onnx.save(m, str(path))


def vocoder(root, out):
    folder = root / "checkpoints/bigvgan"
    sys.path.insert(0, str(Path(__file__).parents[1] / "training"))
    from bigvgan_vocoder import load
    model, h = load(folder)
    model.load_state_dict(torch.load(folder / "bigvgan_generator.pt", map_location="cpu", weights_only=True)["generator"])
    model.eval().remove_weight_norm()
    mel = torch.randn(1, h.num_mels, 40) - 5
    with torch.no_grad():
        before = model(mel)
        after = exportable(model)(mel)
    if (before - after).abs().max() > 1e-4:
        raise SystemExit("the exportable vocoder does not match the original")
    torch.onnx.export(model, torch.randn(1, h.num_mels, 40), str(out), input_names=["mel"], output_names=["audio"],
                      dynamic_axes={"mel": {2: "frames"}, "audio": {2: "samples"}}, opset_version=17)
    m, _ = simplify(onnx.load(str(out)))
    onnx.save(m, str(out))


def main():
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    root, acoustic, variance, out = Path(sys.argv[1]).resolve(), sys.argv[2], sys.argv[3], Path(sys.argv[4]).resolve()
    import os
    onnxsim.simplify = simplify
    os.chdir(root)
    sys.path.insert(0, str(root))
    out.mkdir(parents=True, exist_ok=True)
    diffsinger(root, "variance", "--exp", variance, "--out", out / "variance")
    for name in [m for m in sys.modules if m.split(".")[0] in ("utils", "modules", "basics", "deployment")]:
        del sys.modules[name]            # DiffSinger keeps its settings in a module
    diffsinger(root, "acoustic", "--exp", acoustic, "--out", out / "acoustic")
    expose_noise(out / f"variance/{variance}.pitch.onnx")
    expose_noise(out / f"acoustic/{acoustic}.onnx")
    vocoder(root, out / "vocoder.onnx")


if __name__ == "__main__":
    main()
