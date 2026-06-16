# wasm-dvd-gl — cinematischer DVD-Look auf langsamer Hardware

Rotierender Donut (Torus), gerendert mit **SDL3 → OpenGL ES2 → WebGL**, kompiliert
nach **WebAssembly** mit Emscripten. Der Clou ist die Bildpipeline, die den
**DVD-Look** aus echtem H.264 erzeugt.

## Die Idee

Der Donut wird **intern in halber Auflösung** gerendert und encodiert — 512×288
(16:9), 50 fps: weniger Render-, Encode-, Decode- und Readback-Last. Der Decoder
gibt 512×288 aus; der **Present-Pass skaliert per `GL_LINEAR` auf 1024×576 /
Vollbild hoch** — das Upscaling ist die billige, feste Funktion (GPU-Textursampler
bzw. Display-Scaler). Mehr „echte" Pixel bringt ein höher-aufgelöster Decode
nicht; Hochskalieren erfindet keine Schärfe.

Die DVD-Artefakte (Blocking, Mosquito Noise, Chroma-Ausbluten) kommen **allein aus
dem Codec** — es gibt keine Shader-Effekte mehr, der Present ist reiner
Passthrough. `VideoEncoder` / `VideoDecoder` (WebCodecs) sind die **fest
verdrahtete Video-Hardware** des Browsers. Das FBO wird zu **H.264 bei niedriger
Bitrate** (~1,5 Mbit/s) enkodiert und sofort wieder dekodiert — echte,
hardwaregenerierte Kompressionsartefakte. Der dekodierte `VideoFrame` wird direkt
als WebGL-Textur hochgeladen (via emscriptens `GLctx` / `GL.textures`). Das ist
der Grundgedanke „GPU rechnet wenig, der Codec macht das fertige Bild" in echt.

Im **Vollbild** (Taste F) wird seitenverhältnis-korrekt zentriert hochskaliert
(bilinear → weich), mit schwarzen Rändern.

> H.264 ≠ DVD: echte DVDs sind **MPEG-2**. WebCodecs kennt aber kein MPEG-2 (nur
> H.264/HEVC/VP8/VP9/AV1), also läuft hier H.264. H.264s Deblocking-Filter glättet
> das klassische DVD-Blocking etwas weg; für 100 % authentisches MPEG-2-Blocking
> bräuchte man einen Software-Encoder (z. B. libavcodec/ffmpeg.wasm).

Ohne WebCodecs (z. B. Firefox) entfällt der Codec-Schritt — es bleibt der weiche
Low-Res-Upscale ohne Kompressionsartefakte.

## Bedienung

| Taste | Wirkung |
|-------|---------|
| **F** | Vollbild an/aus |

Der Codec läuft immer (sofern WebCodecs verfügbar). Die Browser-Konsole meldet,
ob die Hardware bereit ist.

## Build & Run

```bash
./build.sh      # konfiguriert + baut nach build/
./serve.sh      # serviert build/ auf 0.0.0.0:8000
```

Dann im Browser öffnen: <http://localhost:8000> (unter WSL2 vom Windows-Host als
`localhost` erreichbar). Für den Codec-Pfad **Chrome oder Edge** verwenden
(WebCodecs). Auf die Canvas klicken, damit Tastatureingaben ankommen.

## Voraussetzungen

- Emscripten via emsdk unter `~/Git/emsdk` (Pfad ggf. in `build.sh` anpassen)
- `cmake`, `ninja-build`, `python3`
- SDL3 muss **nicht** installiert werden (Emscripten-Port, `-sUSE_SDL=3`).

## Projektstruktur

```
src/main.c        Renderer + DVD-Pipeline + WebCodecs-Glue (EM_JS)
shell/shell.html  HTML-Template
CMakeLists.txt    Build-Konfiguration
build.sh / serve.sh
```

## Stellschrauben

- **Mehr/weniger Crunch:** `bitrate` in `dvd_codec_init` (main.c). Niedriger =
  gröbere Artefakte.
- **Interne Auflösung:** `RENDER_W` / `RENDER_H` (Standard 360×288 = Half-D1).
  Hochsetzen auf 720×576 = volle DVD-PAL (schärfer, teurer); kleiner = weicher +
  billiger. Die Anzeige bleibt davon unabhängig (`CANVAS_*` / Vollbild).
- **Antialiasing:** `MSAA_SAMPLES` (Standard 4, auf `GL_MAX_SAMPLES` begrenzt).
  MSAA glättet nur Geometriekanten, nicht das Specular — günstiger als SSAA, da
  der Shader 1× pro Pixel läuft. Braucht WebGL2 (siehe `CMakeLists.txt`).
- **Framerate:** `framerate` im Encoder + zweiter Parameter von
  `emscripten_set_main_loop` (Standard 50 = PAL 50 Hz).
- **Keyframe-Abstand:** `frameCount % 25` in `dvd_codec_push` (1 s GOP).
- **Feinschliff:** Korn-Stärke, Scanline, Vignette und Letterbox-Breite im
  Fragment-Shader `DVD_FS`.

## Bekannte Kanten

- Der Codec-Pfad **laggt ein paar Frames** (Encode→Decode ist asynchron) — bei
  einer reinen Rotation unsichtbar, bei schnellem Input spürbar.
- `glReadPixels` pro Frame ist ein GPU→CPU-Stall. Bei 360×288 (~0,4 MB)
  unkritisch; bei voller 720×576-Auflösung (~1,6 MB) auf schwacher GPU spürbar —
  dann ginge PBO-Async-Readback (WebGL2).
- Sollte das Codec-Bild vertikal gespiegelt erscheinen: in `dvd_codec_upload`
  `GLctx.pixelStorei(GLctx.UNPACK_FLIP_Y_WEBGL, true)` vor `texImage2D` setzen.
