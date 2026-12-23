#!/usr/bin/env bash
# One training run, start to finish. Safe to run again: finished steps are skipped
# and training resumes from its last checkpoint.
#
#   train.sh WORK_DIR DATASET_DIR RUN_NAME
#
# WORK_DIR     storage that survives a restart; DiffSinger and the results go here
# DATASET_DIR  output of ds_dataset.py + notes.py
# Settings (environment): PYTHON, HPARAMS_BINARIZE / HPARAMS_VARIANCE / HPARAMS_ACOUSTIC
#   (extra DiffSinger settings, "a=1,b=2"), MIN_MINUTES, BIGVGAN_DIR (ready-made
#   copy of the voice engine), SKIP_INSTALL=1, STEP (setup | prepare | variance |
#   acoustic | audition | all)
set -euo pipefail
work=$(realpath "$1"); data=$(realpath "$2"); run=$3
here=$(cd "$(dirname "$0")" && pwd); repo=$(cd "$here/../.." && pwd)
py=${PYTHON:-python3}; step=${STEP:-all}
commit=17d8140b04baf8ad0cff8338bb59d3c6325e3ead
bigvgan_url=https://huggingface.co/nvidia/bigvgan_v2_44khz_128band_512x/resolve/main/bigvgan_generator.pt
bigvgan_sha=d9fe7ec6bd0b44ed9d66973d5012d8181c1570b01e5c72df51973e241dccd357
[[ $run =~ ^[A-Za-z0-9_-]{1,40}$ ]] || { echo "bad run name"; exit 1; }
wants() { [[ $step == all || $step == "$1" ]]; }
ds=$work/DiffSinger
export OMP_NUM_THREADS=${OMP_NUM_THREADS:-1}

if wants setup; then
  if [[ ! -d $ds/.git ]]; then
    git init -q "$ds"; git -C "$ds" remote add origin https://github.com/openvpi/DiffSinger.git
  fi
  git -C "$ds" cat-file -e $commit 2>/dev/null || git -C "$ds" fetch -q --depth 1 origin $commit
  git -C "$ds" checkout -q -f $commit
  if [[ -z ${SKIP_INSTALL:-} ]]; then
    # torchaudio is needed but missing from DiffSinger's list. Take the one made for this torch; newer
    # torch versions have no exact match and work with the latest. Never let it replace torch itself.
    v=$("$py" -c 'import torch; print(torch.__version__.split("+")[0])')
    "$py" -m pip install -q --no-deps "torchaudio==$v" || "$py" -m pip install -q --no-deps torchaudio
    "$py" -m pip install -q -r "$ds/requirements.txt" huggingface_hub    # BigVGAN imports it
    "$py" -c 'import torch, torchaudio; assert torch.cuda.is_available(), "no graphics card found"'
  fi
  cp "$here/bigvgan_vocoder.py" "$ds/modules/vocoders/"
  echo "from modules.vocoders import bigvgan_vocoder" >> "$ds/modules/vocoders/__init__.py"
  voc=$ds/checkpoints/bigvgan; mkdir -p "$voc"
  if [[ -n ${BIGVGAN_DIR:-} ]]; then cp -r "$BIGVGAN_DIR"/. "$voc/"; fi
  if [[ ! -f $voc/bigvgan.py ]]; then
    git clone -q --depth 1 https://github.com/NVIDIA/BigVGAN.git "$work/BigVGAN"
    cp -r "$work"/BigVGAN/{bigvgan,activations,env,utils,meldataset}.py "$work/BigVGAN/alias_free_activation" "$work/BigVGAN/LICENSE" "$voc/"
    cp "$work/BigVGAN/configs/bigvgan_v2_44khz_128band_512x.json" "$voc/config.json"
  fi
  [[ -f $voc/bigvgan_generator.pt ]] || curl -fsSL --retry 5 -o "$voc/bigvgan_generator.pt" "$bigvgan_url"
  echo "$bigvgan_sha  $voc/bigvgan_generator.pt" | sha256sum -c --quiet
fi

if wants prepare; then
  mkdir -p "$ds/asaph" "$ds/data"
  "$py" "$here/make_run.py" "$data" "$ds/asaph" --min-minutes "${MIN_MINUTES:-3}"
  cp "$here/base.yaml" "$here/variance_base.yaml" "$ds/asaph/"
  for s in "$data"/*/; do ln -sfn "${s%/}" "$ds/data/$(basename "$s")"; done
  for m in variance acoustic; do
    [[ -f $ds/data/binary_$m/.done ]] && continue
    (cd "$ds" && "$py" scripts/binarize.py --config "asaph/$m.yaml" --hparams "${HPARAMS_BINARIZE:-}")
    touch "$ds/data/binary_$m/.done"
  done
fi

for m in variance acoustic; do
  if wants $m; then
    extra=HPARAMS_${m^^}
    (cd "$ds" && "$py" scripts/train.py --config "asaph/$m.yaml" --exp_name "${run}_$m" --reset --hparams "${!extra:-}")
  fi
done

if wants audition; then
  out=$work/audition_$run; mkdir -p "$out"
  for part in S A T; do
    "$py" "$here/score_to_ds.py" "$repo/corpus/examples/amazing_grace_sat.json" $part "$out/score_$part.ds"
  done
  mapfile -t singers < <("$py" -c "import json,sys;print('\n'.join(d['speaker'] for d in json.load(open(sys.argv[1]))['datasets']))" "$ds/asaph/acoustic.yaml")
  for s in ${AUDITION:-"${singers[@]}"}; do
    case $s in *sop*|*high*|*_S*) part=S;; *ten*|*_T*) part=T;; *) part=A;; esac
    (cd "$ds" && "$py" scripts/infer.py variance "$out/score_$part.ds" --exp "${run}_variance" --spk "$s" --out "$out" --title "$s" --predict dur --predict pitch &&
      "$py" scripts/infer.py acoustic "$out/$s.ds" --exp "${run}_acoustic" --spk "$s" --out "$out" --title "$s")
  done
  echo "listen: $out"
fi
