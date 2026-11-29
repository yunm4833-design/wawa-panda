# Camera models

Both files are ONNX conversions of the original MediaPipe CPU models. The
float16 weights are expanded to float32. The plugin uses their face boxes and
468 landmarks, with no identity matching or network inference.

| Upstream TFLite asset | SHA-256 |
| --- | --- |
| [face_detection_short_range.tflite](https://storage.googleapis.com/mediapipe-assets/face_detection_short_range.tflite) | `3bc182eb9f33925d9e58b5c8d59308a760f4adea8f282370e428c51212c26633` |
| [face_landmark.tflite](https://storage.googleapis.com/mediapipe-assets/face_landmark.tflite) | `1055cb9d4a9ca8b8c688902a3a5194311138ba256bcc94e336d8373a5f30c814` |

Model processing follows the [MediaPipe face-detection graph](https://github.com/google-ai-edge/mediapipe/tree/master/mediapipe/modules/face_detection)
and [face landmark graph](https://github.com/google-ai-edge/mediapipe/tree/master/mediapipe/modules/face_landmark).
See [the MediaPipe license](../Licenses/MediaPipe.txt).

The exported models are already included. To regenerate them, use Python
3.10 or later with `numpy`, `onnx` and `tflite`.

```sh
python Scripts/convert_mediapipe_models.py face_detection_short_range.tflite face_landmark.tflite Assets/Models
```
