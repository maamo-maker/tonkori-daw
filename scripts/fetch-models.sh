#!/bin/bash
# The models the engine self-test and the MIDI robot use, fetched when the CI cache does not hold them already.
#   scripts/fetch-models.sh stem     the 4-stem Demucs weights into ~/tonkori-models (SHA-256 checked)
#   scripts/fetch-models.sh llm      the smallest model of resources/llm/models.json into ~/tonkori-llm (SHA-256 checked): it proves
#                                    Tonkori LLM's plumbing on the build Mac, not its answers
#   scripts/fetch-models.sh speech   Whisper tiny.en and its Core ML encoder into ~/tonkori-whisper (SHA-1 as whisper.cpp
#                                    publishes it); the Core ML encoders' SHA-256 are measured once into coreml-hashes.txt
# Used by both Mac jobs of .github/workflows/build-macos.yml (the self-tests job and the robots job).
set -e

case "$1" in
  stem)
    mkdir -p ~/tonkori-models
    F=~/tonkori-models/ggml-model-htdemucs-4s-f16.bin
    if [ ! -f "$F" ]; then
      curl -fsSL --retry 3 -o "$F.part" https://github.com/maamo-maker/tonkori-daw/releases/download/models-v1/ggml-model-htdemucs-4s-f16.bin \
        || curl -fsSL --retry 3 -o "$F.part" https://huggingface.co/Retrobear/demucs.cpp/resolve/main/ggml-model-htdemucs-4s-f16.bin
      echo "72b17c42d308982ddb5069bc3bf48b81a5aac4cb6516e4366c0fa7cef6df0064  $F.part" | shasum -a 256 -c - && mv "$F.part" "$F"
    fi
    ls -la ~/tonkori-models
    ;;

  speech)
    mkdir -p ~/tonkori-whisper && cd ~/tonkori-whisper
    if [ ! -f ggml-tiny.en.bin ]; then
      curl -fsSL --retry 3 -o ggml-tiny.en.bin.part https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-tiny.en.bin
      echo "c78c86eb1a8faa21b369bcd33207cc90d64ae9df  ggml-tiny.en.bin.part" | shasum -a 1 -c - && mv ggml-tiny.en.bin.part ggml-tiny.en.bin
    fi
    # the Core ML encoders: whisper.cpp's model repository first, its older Core ML dataset second. Their SHA-256
    # are measured here once (kept in coreml-hashes.txt with the cache) for src/speech/Recognizer.cpp to pin.
    fetch_encoder () {
      rm -f enc.zip
      for u in https://huggingface.co/ggerganov/whisper.cpp/resolve/main https://huggingface.co/datasets/ggerganov/whisper.cpp-coreml/resolve/main; do
        curl -fsSL --retry 3 -o enc.zip "$u/ggml-$1-encoder.mlmodelc.zip" && { echo "$1 $(shasum -a 256 enc.zip | cut -d' ' -f1) $(stat -f%z enc.zip) $u" >> coreml-hashes.txt; return 0; }
      done
      echo "$1 not found" >> coreml-hashes.txt; return 1
    }
    if [ ! -f coreml-hashes.txt ]; then
      for m in base small large-v3-turbo; do fetch_encoder $m || true; rm -f enc.zip; done
    fi
    if [ ! -d ggml-tiny.en-encoder.mlmodelc ] && fetch_encoder tiny.en; then unzip -q enc.zip && rm -f enc.zip; fi
    echo "== Core ML encoders (name, SHA-256, bytes, source):"; cat coreml-hashes.txt
    ls -la
    ;;

  llm)
    mkdir -p ~/tonkori-llm && cd ~/tonkori-llm
    F=Qwen3.5-0.8B-Q4_K_M.gguf
    if [ ! -f "$F" ]; then
      # half a gigabyte: a line cut in the middle goes on from the last byte (curl's own --retry does not take a cut
      # HTTP/2 stream for one, and would start again). A file that is whole and wrong is thrown away.
      U="${TONKORI_LLM_TEST_LINK:-https://huggingface.co/unsloth/Qwen3.5-0.8B-GGUF/resolve/main/$F}"
      SUM="${TONKORI_LLM_TEST_SUM:-bd258782e35f7f458f8aced1adc053e6e92e89bc735ba3be89d38a06121dc517}"
      for try in 1 2 3 4 5 6 7 8; do
        if curl -fsSL --http1.1 --connect-timeout 30 --speed-limit 1000 --speed-time 60 -C - -o "$F.part" "$U"; then
          if echo "$SUM  $F.part" | shasum -a 256 -c -; then mv "$F.part" "$F"; break; fi
          rm -f "$F.part"
        fi
        echo "try $try: $( [ -f "$F.part" ] && wc -c < "$F.part" || echo 0 ) bytes so far"
        sleep $(( try * ${TONKORI_LLM_TEST_WAIT:-5} ))
      done
      [ -f "$F" ] || { echo "The test model could not be fetched from $U"; exit 1; }
    fi
    ls -la ~/tonkori-llm
    ;;

  *)
    echo "usage: $0 stem|speech|llm" >&2; exit 2 ;;
esac
