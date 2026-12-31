#!/bin/bash
# Fetches what the training needs: instruments (Debian's packages, open sample libraries), performances (Groove, POP909).
# Usage: prepare.sh drums|notes. Everything goes under $A2M.
set -euo pipefail
sudo apt-get update -qq
sudo apt-get install -y -qq fluidsynth fluid-soundfont-gm timgm6mb-soundfont csound-soundfont avldrums.lv2-soundfont hydrogen-drumkits libsndfile1 ninja-build > /dev/null
python -m pip install -q "jax[cpu]" optax soundfile pretty_midi scipy librosa huggingface_hub pyarrow requests
mkdir -p "$A2M/repos" "$A2M/data/groove"; cd "$A2M/repos"
get() { git clone -q --depth 1 "https://github.com/$1"; rm -rf "$(basename "$1")/.git"; }
git clone -q --depth 1 --recursive --shallow-submodules https://github.com/sfztools/sfizz
cmake -S sfizz -B sfizz/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSFIZZ_JACK=OFF -DSFIZZ_RENDER=ON -DPLUGIN_LV2=OFF -DPLUGIN_VST3=OFF -DPLUGIN_AU=OFF -DPLUGIN_PUREDATA=OFF -DSFIZZ_SHARED=OFF -DENABLE_LTO=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5 > /dev/null
ninja -C sfizz/build sfizz_render > /dev/null
for r in karoryfer.swirly-drums karoryfer.big-rusty-drums karoryfer.unruly-drums virtuosity_drums jlearman.jRhodes3c karoryfer.emilyguitar; do
  if [ "$1" = drums ] || [[ $r == jlearman* || $r == *emily* ]]; then get "sfzinstruments/$r"; fi
done
get music-x-lab/POP909-Dataset
cd "$A2M"
python - <<'PY'
import requests, os, concurrent.futures as cf, time
B='https://huggingface.co/'; R='datasets/MidiAndTheGang/simplified_groove'; s=requests.Session()
d=s.get(B+'api/'+R+'/tree/main?recursive=true&limit=1000',timeout=60).json()
F=[x['path'] for x in d if x['path'].endswith('.mid') and 'simplified' not in x['path'].split('/')[-1]]
def get(f):
    for k in range(6):
        r=s.get(B+R+'/resolve/main/'+f,timeout=60)
        if r.status_code==200: open('data/groove/'+f.replace('/','__'),'wb').write(r.content); return 1
        time.sleep(3*k+2)
    return 0
with cf.ThreadPoolExecutor(4) as ex: n=sum(ex.map(get,F))
print(n,'performances'); assert n>400
PY
df -h "$A2M" | tail -1
