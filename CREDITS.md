# Éléments extérieurs

| Élément | Où | Licence |
|---|---|---|
| Modèle « Alexa » de micro-wake-word-models (Kevin Ahrendt / ESPHome) | `source/micro/wake_model.h` | Apache 2.0 |
| microfrontend (TensorFlow, via pymicro-features) | `source/micro/` | Apache 2.0 |
| KISS FFT (Mark Borgerding) | `source/micro/kiss_fft*` | BSD 3 clauses |
| `tests/alexa_test.wav` (openWakeWord, David Scripka) | tests seulement | Apache 2.0 |
| QR Code generator (Project Nayuki) | `source/qrcodegen.*` | MIT |
| Protocole repris d'alexa-cookie2 et alexa-remote2 (Apollon77) | `source/amazon.cpp`, `romfs/capabilities.json` | MIT |
| fdk-aac 2.0.3, décodeur AAC (Fraunhofer) | bibliothèque liée | licence FDK AAC (attention : ne couvre pas les brevets) |
| minimp3 (lieff) | `source/minimp3.h` | CC0 |
| stb_image (Sean Barrett) | `source/stb_image.h` | domaine public ou MIT |
| Police Nunito | `assets/fonts/` | SIL OFL 1.1 |
| Icônes Material Icons (Google) | `assets/fonts/` | Apache 2.0 |
| curl, nghttp2, mbedTLS, jansson, mpg123, citro2d, libctru | bibliothèques liées | licences propres à chacune |

Les textes complets sont dans `licenses/`. Ceux de stb_image, minimp3 et QR Code generator sont aussi dans leurs fichiers source.

Projet non officiel, sans lien avec Amazon. Alexa est une marque d'Amazon.
