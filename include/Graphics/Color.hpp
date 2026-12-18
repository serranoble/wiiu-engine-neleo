#pragma once

/**
 * @file Color.hpp
 * @ingroup engine_graphics
 * @brief Estructura ColorRGBA de 8 bits por canal y utilidades de color predefinidas.
 */

#include <cstdint>
#include <cstdlib>

namespace Neleo {

class PRNG;

/**
 * @brief Color RGBA de 8 bits por canal (0-255).
 */
struct ColorRGBA {
    uint8_t r{255}; ///< Canal rojo (0-255).
    uint8_t g{255}; ///< Canal verde (0-255).
    uint8_t b{255}; ///< Canal azul (0-255).
    uint8_t a{255}; ///< Canal alfa / opacidad (0-255).

    /** @brief Color rojo predefinido. @return ColorRGBA rojo opaco. */
    static constexpr ColorRGBA Red()     { return ColorRGBA{235, 55, 55, 255}; }
    /** @brief Color cian predefinido. @return ColorRGBA cian opaco. */
    static constexpr ColorRGBA Cyan()    { return ColorRGBA{0, 200, 240, 255}; }
    /** @brief Color naranja predefinido. @return ColorRGBA naranja opaco. */
    static constexpr ColorRGBA Orange()  { return ColorRGBA{255, 140, 0, 255}; }
    /** @brief Color magenta predefinido. @return ColorRGBA magenta opaco. */
    static constexpr ColorRGBA Magenta() { return ColorRGBA{235, 50, 180, 255}; }
    /** @brief Color verde predefinido. @return ColorRGBA verde opaco. */
    static constexpr ColorRGBA Green()   { return ColorRGBA{40, 220, 90, 255}; }
    /** @brief Color amarillo predefinido. @return ColorRGBA amarillo opaco. */
    static constexpr ColorRGBA Yellow()  { return ColorRGBA{255, 220, 0, 255}; }
    /** @brief Color blanco puro predefinido. @return ColorRGBA blanco opaco. */
    static constexpr ColorRGBA White()   { return ColorRGBA{255, 255, 255, 255}; }
    /** @brief Color negro puro predefinido. @return ColorRGBA negro opaco. */
    static constexpr ColorRGBA Black()   { return ColorRGBA{0, 0, 0, 255}; }

    /**
     * @brief Genera un color aleatorio no determinista usando `std::rand()`.
     * @return ColorRGBA aleatorio opaco.
     */
    [[deprecated("Use ColorRGBA::Random(PRNG&) for deterministic PRNG per Jason Gregory 4.6")]]
    static ColorRGBA Random() {
        return ColorRGBA{
            static_cast<uint8_t>(60 + std::rand() % 196),
            static_cast<uint8_t>(60 + std::rand() % 196),
            static_cast<uint8_t>(60 + std::rand() % 196),
            255
        };
    }

    /**
     * @brief Genera un color aleatorio determinista mediante un PRNG explícito.
     * @param prng Generador pseudoaleatorio determinista.
     * @return ColorRGBA aleatorio opaco.
     */
    static ColorRGBA Random(PRNG& prng);
};

} // namespace Neleo
