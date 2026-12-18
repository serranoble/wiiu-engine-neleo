#pragma once

/**
 * @file PlatformClock.hpp
 * @ingroup engine_framework
 * @brief Funciones de reloj monotónico de alta precisión y pausa pasiva multiplataforma.
 */

#include <cstdint>

namespace Neleo::PlatformClock {

/**
 * @brief Retorna la frecuencia del contador de alto rendimiento de la plataforma (ticks por segundo).
 * @return Frecuencia del contador en ticks por segundo.
 */
[[nodiscard]] uint64_t GetPerformanceFrequency() noexcept;

/**
 * @brief Retorna el valor actual del contador monotónico de alta precisión de la plataforma.
 * @return Valor actual del contador en ticks.
 */
[[nodiscard]] uint64_t GetPerformanceCounter() noexcept;

/**
 * @brief Cede la ejecución del hilo actual de forma pasiva durante el número de milisegundos indicado.
 * @param milliseconds Duración de la pausa en milisegundos.
 */
void SleepMs(uint32_t milliseconds) noexcept;

} // namespace Neleo::PlatformClock
