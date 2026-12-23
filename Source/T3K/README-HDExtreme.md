# Cliente de TONE3000 (copiado)

Estos archivos vienen del ejemplo oficial de TONE3000 para JUCE
(https://github.com/tone-3000/t3k-api, carpeta `juce/Source/T3K`, commit
06fcf5ded7101723e1d1fc3dd97bc510b2ab7d8b), con licencia MIT (ver LICENSE-TONE3000.txt).

Cambios para HD Extreme:
- `#include <JuceHeader.h>` -> `T3KJuce.h` (módulos JUCE explícitos).
- `T3KConfig.h` propio: la clave pública se pasa al compilar o se carga en la app.
- `Client`: nombre del almacén de tokens y carpeta de caché; `setPublishableKey()`.
- `SecureStore`: alternativa sin cifrar para Linux (solo pruebas).
- Sin WebView embebida (se usa el navegador del sistema).
- WebViewAuthFlow.cpp: carpeta de datos de WebView2 en "HD Extreme".
