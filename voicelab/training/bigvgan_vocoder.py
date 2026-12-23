"""Lets DiffSinger play its results through NVIDIA BigVGAN (MIT).

train.sh copies this into DiffSinger's modules/vocoders/. BigVGAN's own files sit
beside the weights in checkpoints/bigvgan/. They use plain names such as `utils`,
which DiffSinger uses too, so they are loaded with DiffSinger's set aside.
"""
import json
import sys
from pathlib import Path

import torch

from basics.base_vocoder import BaseVocoder
from modules.vocoders.registry import register_vocoder
from utils.hparams import hparams

CLASHING = {"utils", "env", "activations", "alias_free_activation", "bigvgan", "meldataset"}


def load(folder):
    aside = {k: sys.modules.pop(k) for k in list(sys.modules) if k.split(".")[0] in CLASHING}
    sys.path.insert(0, str(folder))
    try:
        from bigvgan import BigVGAN
        from env import AttrDict
        settings = AttrDict(json.loads((folder / "config.json").read_text()))
        return BigVGAN(settings, use_cuda_kernel=False), settings
    finally:
        sys.path.remove(str(folder))
        for k in [k for k in sys.modules if k.split(".")[0] in CLASHING]:
            del sys.modules[k]
        sys.modules.update(aside)


@register_vocoder
class BigVGANVocoder(BaseVocoder):
    def __init__(self):
        weights = Path(hparams["vocoder_ckpt"])
        self.model, h = load(weights.parent.resolve())
        ours = [hparams[k] for k in ("audio_sample_rate", "audio_num_mel_bins", "fft_size", "win_size", "hop_size",
                                     "fmin", "fmax")]
        theirs = [h.sampling_rate, h.num_mels, h.n_fft, h.win_size, h.hop_size, h.fmin, h.fmax or h.sampling_rate / 2]
        if ours != theirs or hparams["mel_base"] != "e":
            raise ValueError(f"sound settings {ours} do not match the vocoder's {theirs}")
        self.model.load_state_dict(torch.load(weights, map_location="cpu", weights_only=True)["generator"])
        self.model.eval()
        self.model.remove_weight_norm()

    def to_device(self, device):
        self.model.to(device)

    def get_device(self):
        return next(self.model.parameters()).device

    @torch.no_grad()
    def spec2wav_torch(self, mel, **_):             # mel: [1, frames, bins]
        return self.model(mel.transpose(1, 2)).view(-1)

    def spec2wav(self, mel, **_):
        return self.spec2wav_torch(torch.from_numpy(mel)[None].to(self.get_device())).cpu().numpy()
