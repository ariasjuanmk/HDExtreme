#pragma once

#include <array>
#include <atomic>

// Todos los parámetros del sonido. Los "On" son interruptores (0 = apagado, 1 = prendido).
namespace P
{
    enum Id
    {
        inputDb,
        gateOn, gateDb,
        pedalOn,
        boostOn, boostDb, boostTone,
        ampOn,
        eqOn, bassDb, midDb, trebleDb,
        irOn,
        compOn, compThresh, compRatio, compMakeup,
        delayOn, delayMs, delayFb, delayMix, delayTone,
        revOn, revSize, revDamp, revMix,
        volPedal,
        outputDb, outMono, limiterOn,
        count
    };

    struct Info
    {
        const char* id;      // nombre en los presets (no cambiar)
        const char* label;   // nombre en pantalla
        float min, max, def;
        const char* suffix;
        bool isSwitch;
    };

    inline const std::array<Info, count>& table()
    {
        static const std::array<Info, count> t {{
            { "inputDb",    "Entrada",   -24,  24,    0,   " dB", false },
            { "gateOn",     "Puerta",      0,   1,    1,   "",    true  },
            { "gateDb",     "Umbral",    -96, -20,  -60,   " dB", false },
            { "pedalOn",    "Pedal NAM",   0,   1,    1,   "",    true  },
            { "boostOn",    "Booster",     0,   1,    0,   "",    true  },
            { "boostDb",    "Nivel",       0,  20,    8,   " dB", false },
            { "boostTone",  "Ajuste",      0, 100,   60,   " %",  false },
            { "ampOn",      "Ampli",       0,   1,    1,   "",    true  },
            { "eqOn",       "EQ",          0,   1,    1,   "",    true  },
            { "bassDb",     "Graves",    -12,  12,    0,   " dB", false },
            { "midDb",      "Medios",    -12,  12,    0,   " dB", false },
            { "trebleDb",   "Agudos",    -12,  12,    0,   " dB", false },
            { "irOn",       "IR de caja",  0,   1,    1,   "",    true  },
            { "compOn",     "Compresor",   0,   1,    0,   "",    true  },
            { "compThresh", "Umbral",    -50,   0,  -20,   " dB", false },
            { "compRatio",  "Relaci\303\263n",    1,  20,    4,   ":1",  false },
            { "compMakeup", "Volumen",     0,  24,    4,   " dB", false },
            { "delayOn",    "Delay",       0,   1,    0,   "",    true  },
            { "delayMs",    "Tiempo",     40, 1500, 380,   " ms", false },
            { "delayFb",    "Repetic.",    0,  95,   30,   " %",  false },
            { "delayMix",   "Mezcla",      0, 100,   25,   " %",  false },
            { "delayTone",  "Tono",        0, 100,   60,   " %",  false },
            { "revOn",      "Reverb",      0,   1,    0,   "",    true  },
            { "revSize",    "Tama\303\261o",      0, 100,   50,   " %",  false },
            { "revDamp",    "Opacidad",    0, 100,   50,   " %",  false },
            { "revMix",     "Mezcla",      0, 100,   20,   " %",  false },
            { "volPedal",   "Pedal de volumen", 0, 100, 100, " %", false },
            { "outputDb",   "Salida",    -40,  12,    0,   " dB", false },
            { "outMono",    "Salida mono", 0,   1,    0,   "",    true  },
            { "limiterOn",  "Limitador",   0,   1,    1,   "",    true  },
        }};
        return t;
    }

    inline const Info& info (int i) { return table()[(size_t) i]; }

    // Ajustes del equipo (no del sonido): no cambian al cargar un preset.
    inline bool isGlobal (int i) { return i == outMono || i == limiterOn || i == volPedal; }
}

// Valores actuales. La interfaz escribe, el audio lee.
// En el plugin cada valor apunta al parámetro del host (automatizable);
// sin enlazar, usa su propio almacenamiento (pruebas).
struct ParamSet
{
    ParamSet()
    {
        for (int i = 0; i < P::count; ++i)
        {
            own[(size_t) i].store (P::info (i).def);
            ptr[(size_t) i] = &own[(size_t) i];
        }
    }

    void bind (int i, std::atomic<float>* external) noexcept { ptr[(size_t) i] = external; }

    float get (int i) const noexcept { return ptr[(size_t) i]->load (std::memory_order_relaxed); }
    bool  on  (int i) const noexcept { return get (i) >= 0.5f; }

    // Solo para pruebas / uso sin host: en el plugin se cambia a través del parámetro.
    void set (int i, float x) noexcept
    {
        const auto& in = P::info (i);
        x = x < in.min ? in.min : (x > in.max ? in.max : x);
        if (in.isSwitch) x = x >= 0.5f ? 1.0f : 0.0f;
        ptr[(size_t) i]->store (x, std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<float>, P::count> own;
    std::array<std::atomic<float>*, P::count> ptr;
};
