# Guía de Estilo Documental — Neleo 3D Engine

Esta guía define el estándar oficial de documentación para el código fuente C++20 (`include/`) y el portal técnico (`docs/`).

---

## 1. Estándar Doxygen para Headers Públicos (`include/`)

Todo archivo de cabecera expuesto en la API pública debe seguir esta estructura:

### Cabecera de Archivo (`@file` + `@ingroup`)

```cpp
#pragma once

/**
 * @file NombreArchivo.hpp
 * @ingroup engine_core
 * @brief Resumen claro en una línea de lo que provee este archivo.
 */
```

- Usa exactamente uno de los 8 grupos definidos en `docs/doxygen/modules.hpp`:
  `engine_core`, `engine_graphics`, `engine_physics`, `engine_audio`, `engine_input`, `engine_ai`, `engine_net`, `engine_framework`.
- **Evita prefijos internos** como `[OPT-237]`, `[Hito 119]` o `[RTR4 Ola 5]` en los `@brief` públicos.

### Clases, Structs y Métodos

```cpp
/**
 * @brief Descripción concisa de la responsabilidad de la clase.
 *
 * @note Garantías de rendimiento: Zero-Alloc a 60 FPS.
 * @note Hilo de ejecución: Main Thread (o Core 2 vía JobSystem).
 */
class EjemploSistema {
public:
    /**
     * @brief Inicializa los recursos internos del sistema.
     * @param maxItems Capacidad máxima pre-reservada.
     * @return `true` si la inicialización fue exitosa.
     */
    bool Init(uint32_t maxItems) noexcept;
};
```

---

## 2. Estándar Markdown y Marco Diátaxis (`docs/`)

1. **Idioma:** Español neutro o chileno (tuteo estándar: *tú*, *puedes*, *ejecuta*). Prohibido el voseo rioplatense.
2. **Finales de línea:** Estrictamente **LF (`\n`)**, 0 CRLF.
3. **Separación Diátaxis:**
   - **Tutoriales:** Paso a paso reproducibles para aprender desde cero.
   - **Guías de Subsistemas:** Cómo usar cada librería, tablas de clases, ejemplos C++20 reales y errores frecuentes.
   - **Arquitectura y Silicio:** Explicación del *por qué* (DAG, Link-Time PAL, MEM1/MEM2, GPRs).
   - **Referencia de API:** Generada automáticamente por Doxygen desde `include/`.
