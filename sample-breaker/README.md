# Sample-Breaker

Plugin VST3 (y app independiente) para FL Studio, Ableton y cualquier DAW en Windows.
Le metes una canción y te devuelve **voz e instrumental** por separado (o **batería, bajo, otros y voz**),
detecta el **BPM** y el **tono** (con notación Camelot) y puedes **arrastrar cada pista al playlist**.

Todo funciona en tu PC, sin internet. Usa la **GPU** (DirectML, cualquier tarjeta) y, si no hay, la CPU.

## Instalar

1. Descarga `Sample-Breaker-…-Windows-Setup.exe` (pestaña **Actions** → última compilación → *Artifacts*,
   o pestaña **Releases**).
2. Ejecútalo. Instala:
   - el plugin en `C:\Program Files\Common Files\VST3\Sample-Breaker.vst3`
   - la app independiente, los modelos y el motor en `C:\Program Files\Sample-Breaker`
3. En FL Studio: *Options → Manage plugins → Find installed plugins*. Aparece como generador
   **Sample-Breaker** (Sekko's Lab). En Ableton: aparece en *Plug-ins → VST3*.

## Usar

- **Suelta una canción** encima del plugin o pulsa **ABRIR** (WAV, MP3, FLAC, AIFF).
- **RÁPIDO / ALTA CALIDAD**: el modo rápido usa un modelo; alta calidad combina varios (tarda unas 3 veces más).
- **2 / 4 PISTAS**: voz + instrumental, o batería + bajo + otros + voz.
- **Play, S (solo) y M (mute)** para escuchar dentro del plugin. Haz clic en la onda para saltar a ese punto.
- **Arrastra** la flecha *DRAG* (o la propia onda) al playlist o a una pista.
- **½ / ×2** corrige el BPM si sale a mitad o al doble (renombra también los archivos).
- **Historial**: las últimas canciones; al pulsarlas se cargan al instante sin volver a separar.

Los archivos se guardan en `Documentos\Sample-Breaker` como
`Canción - Vocals - 130BPM - Gm.wav` (WAV 24-bit, 44.1 kHz).

## Compilar (lo hace GitHub automáticamente)

Cada vez que se sube código a `main`, el workflow `.github/workflows/build-windows.yml`:
descarga los modelos y ONNX Runtime, compila el VST3 y la app, prueba el motor y genera el instalador.

Compilar a mano (Windows, Visual Studio 2022 + CMake):

```powershell
./scripts/fetch_payload.ps1 -Out payload
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target SampleBreaker_VST3 SampleBreaker_Standalone sbcli
$env:SAMPLE_BREAKER_HOME = "$PWD\payload"   # para probar sin instalar
build\sbcli_artefacts\Release\sbcli.exe cancion.mp3 --hq --4
```

## Estructura

| Carpeta | Qué hay |
|---|---|
| `Source/Engine` | Motor: carga de audio, STFT, inferencia ONNX (MDX-Net), BPM y tono, historial |
| `Source/Plugin` | Procesador (reproducción) y editor (interfaz y animaciones) |
| `Source/UI` | Tema, componentes, filas de pista, ondas estilo Edison |
| `Resources` | Fondo y fuentes (Cormorant Garamond, Jost) |
| `tools/sbcli.cpp` | Herramienta de línea de comandos para probar el motor |
| `installer` | Script de Inno Setup |

## Créditos y licencias

- [JUCE](https://juce.com) (AGPLv3 / comercial) — uso personal.
- [ONNX Runtime](https://onnxruntime.ai) y DirectML (MIT, Microsoft).
- [pocketfft](https://github.com/mreineck/pocketfft) (BSD).
- Modelos MDX-Net del repositorio público de [Ultimate Vocal Remover](https://github.com/Anjok07/ultimatevocalremovergui)
  (Kim_Vocal_2, UVR-MDX-NET-Voc_FT, UVR-MDX-NET-Inst_HQ_3, KUIELab MDX-Net drums/bass) — uso personal.
- Fuentes Cormorant Garamond y Jost (SIL Open Font License).

Uso personal. Sekko's Lab.
