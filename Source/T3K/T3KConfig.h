#pragma once
// Configuración del cliente de TONE3000 para HD Extreme.
// La clave pública (t3k_pub_...) se pasa al compilar: -DT3K_PUBLISHABLE_KEY=...
// (en GitHub: variable del repositorio T3K_PUBLISHABLE_KEY). También se puede
// cargar desde la app la primera vez que se usa "Buscar en TONE3000".
#ifndef HDX_T3K_KEY
 #define HDX_T3K_KEY ""
#endif

namespace t3k::config
{
    inline constexpr const char* publishableKey = HDX_T3K_KEY;
    inline constexpr const char* apiOrigin = "https://www.tone3000.com";
    /// Arquitectura NAM pedida al catálogo (A2, la que trae NeuralAmpModelerCore actual).
    inline constexpr int demoArchitecture = 2;
}
