# HD Extreme

Pedalera completa para guitarra en la computadora, pensada para usar un **Line 6 POD HD300** (o cualquier placa de audio) con amplis modernos:

**puerta de ruido → pedal (captura NAM) → booster → ampli (modelo NAM) → EQ → caja (IR) → compresor → delay → reverb**

- **Programa independiente** (`HD Extreme.exe`) y **plugin VST3** para Reaper, Cubase, etc.
- **Buscar en TONE3000** desde la app: elegís un ampli, pedal o caja en el catálogo y se baja a tu biblioteca con tu cuenta (Powered by TONE3000).
- **Biblioteca** de Amps, Pedales (`.nam`) y Cajas (`.wav`): también podés arrastrar tus archivos.
- **Presets** con todo y **paquetes `.hdextreme`** para compartir. Lo bajado de TONE3000 no se redistribuye: viaja como referencia y cada uno lo baja con su cuenta.
- **Lógica del POD HD300**: fila de switches TAP · MODE · A/AMP · B/FX1 · C/FX2 · D/FX3, bancos 1A–32D, modo Preset y modo Pedal sincronizados con el POD (sus luces y las de la app coinciden), tap tempo y pedal de expresión.
- **Asistente de primera vez**: audio, preparación del POD, switches y salida; queda guardado.
- **Salida para consola**: mono, limitador a -1 dBFS; desde la salida XLR balanceada del POD directo a la consola.
- **Explorar TONE3000** dentro de la app: tendencias, últimos, favoritos y descargas; en Windows el catálogo se abre en una ventana integrada (WebView2).
- **Configuración automática** del ASIO de Line 6 a 48 kHz / 128 muestras.

> HD Extreme es un proyecto independiente y no está afiliado a Line 6. "POD" y "Line 6" son marcas de sus dueños.

## Descargar

En la pestaña **Releases** (o **Actions → última ejecución → Artifacts**) está:
- `HDExtreme-Windows-Instalador.exe`: instala el programa y el VST3.
- `HDExtreme-Windows-portable.zip`: sin instalar.

## Compilar

Requisitos: CMake 3.22+, un compilador C++20 (Visual Studio 2022 en Windows) y Git.

```bash
./scripts/get-deps.sh --asio      # JUCE 8.0.4, NeuralAmpModelerCore v0.6.2 y SDK de ASIO
cmake -S . -B build -DASIO_SDK_DIR="$PWD/libs/asiosdk"
cmake --build build --config Release
```

En Linux/macOS no hace falta `--asio`. GitHub Actions compila Windows automáticamente (`.github/workflows/build.yml`).

### TONE3000

La app usa la API de TONE3000 con OAuth (PKCE) y el navegador del sistema. Necesita la **clave pública** de la app (`t3k_pub_...`), que se crea en tone3000.com. Se puede pasar al compilar (`-DT3K_PUBLISHABLE_KEY=t3k_pub_...` o la variable de GitHub `T3K_PUBLISHABLE_KEY`) o cargar en la app. La clave secreta (`t3k_cs_...`) **nunca** va en el programa.

### Pruebas

```bash
./build/EngineTest_artefacts/Release/EngineTest libs/NeuralAmpModelerCore/example_models/wavenet_a1_standard.nam
./build/PluginHostTest_artefacts/Release/PluginHostTest "build/HDExtreme_artefacts/Release/VST3/HD Extreme.vst3"
```

`EngineTest` prueba el motor sin placa de audio: carga de modelos e IRs, la puerta, cada pedal, presets y paquetes (incluido uno malicioso). `PluginHostTest` abre el VST3 como lo haría un DAW y prueba audio, MIDI, automatización y estado del proyecto.

## Estructura

| Archivo | Qué hace |
|---|---|
| `Source/Engine.*` | Motor de audio en tiempo real (toda la cadena de pedales) |
| `Source/Params.h` | Lista de parámetros (nombre, rango, valor por defecto) |
| `Source/Library.*` | Biblioteca, presets y paquetes `.hdextreme` |
| `Source/Switches.*` | Asignación de switches MIDI / teclado |
| `Source/PluginProcessor.*` | Procesador (igual para programa y VST3) |
| `Source/PluginEditor.*` | Interfaz |
| `Source/StandaloneApp.cpp` | Arranque del programa (ASIO automático, MIDI abierto) |
| `Source/AudioSetup.*` | Detección del ASIO de Line 6 |
| `Source/Tone3000.*` | Buscar y bajar tonos de TONE3000 |
| `Source/T3K/` | Cliente oficial de ejemplo de TONE3000 (MIT), con pequeños cambios |

## Formato de preset (`.hdxpreset`, JSON)

```json
{ "format": "hdextreme-preset", "version": 2, "name": "Rítmica", "author": "Juan",
  "amp": "JCM800 Crunch.nam", "ir": "Mesa 4x12 V30.wav",
  "params": { "gateDb": -55, "bassDb": 2, "delayOn": 1, "delayMs": 380 } }
```

Un `.hdextreme` es un zip con `preset.hdxpreset` y los archivos propios en `amps/`, `pedales/` y `cajas/`. Los de TONE3000 van solo como `"tone3000": {"amp": {"toneId": 123, "modelId": 456}}`.

## Licencia

AGPL-3.0-or-later. Usa [JUCE](https://juce.com) (AGPLv3), [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) (MIT) y el SDK de ASIO de Steinberg (GPLv3). ASIO es una marca de Steinberg Media Technologies GmbH.
