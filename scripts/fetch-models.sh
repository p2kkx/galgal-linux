#!/usr/bin/env bash
# Downloads the ML models for the analysis (faces, labels) into ~/.local/share/galgal-linux/models.
# NOT run automatically. Run it yourself: bash scripts/fetch-models.sh
#
# Licences (check them before you use the models):
#   YuNet, SFace (OpenCV Zoo): MIT / Apache-2.0 — https://github.com/opencv/opencv_zoo
#   EfficientNet-Lite (ONNX Model Zoo): Apache-2.0 — https://github.com/onnx/models
# EfficientNet-Lite is NOT downloaded: the ONNX zoo only has Lite4 (280 px). Put an ONNX export of Lite0/Lite2 as
# efficientnet-lite0.onnx / efficientnet-lite2.onnx into the folder yourself. The files must take NCHW float input of 224 (Lite0) / 260 (Lite2) pixels and give 1000 class
# scores; the label file has one ImageNet class name per line (1000 lines).
set -euo pipefail

DEST="${GALGAL_MODELS:-${XDG_DATA_HOME:-$HOME/.local/share}/galgal-linux/models}"
mkdir -p "$DEST"

# name | url | sha256 ("-" = not pinned yet: the script prints the hash so you can pin it)
MODELS=(
  "face_detection_yunet_2023mar.onnx|https://github.com/opencv/opencv_zoo/raw/main/models/face_detection_yunet/face_detection_yunet_2023mar.onnx|-"
  "face_recognition_sface_2021dec.onnx|https://github.com/opencv/opencv_zoo/raw/main/models/face_recognition_sface/face_recognition_sface_2021dec.onnx|-"
  "imagenet_labels.txt|https://raw.githubusercontent.com/onnx/models/main/validated/vision/classification/synset.txt|-"
)

for entry in "${MODELS[@]}"; do
  IFS='|' read -r name url sha <<<"$entry"
  target="$DEST/$name"
  if [[ -s "$target" ]]; then echo "have $name"; continue; fi
  echo "fetching $name"
  curl -fL --retry 3 -o "$target.part" "$url"
  actual="$(sha256sum "$target.part" | cut -d' ' -f1)"
  if [[ "$sha" != "-" && "$sha" != "$actual" ]]; then
    echo "checksum mismatch for $name (got $actual)" >&2; rm -f "$target.part"; exit 1
  fi
  [[ "$sha" == "-" ]] && echo "  sha256 $actual (not pinned)"
  mv "$target.part" "$target"
done
echo "done: $DEST"
