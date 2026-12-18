#pragma once

/**
 * @file IScene.hpp
 * @ingroup engine_framework
 * @brief Interfaz base para todas las escenas del motor y su ciclo de vida.
 */

#include <vector>
#include <string>

namespace Neleo {

/**
 * @brief Interfaz base para todas las escenas del motor.
 */
class IScene {
public:
    virtual ~IScene() = default;

    /**
     * @brief Fase asíncrona de carga pesada de E/S y staging ejecutada en Core 2
     *        mientras Core 1 mantiene el bucle de renderizado de transición a 60 FPS.
     */
    virtual void LoadAsync() {}

    /**
     * @brief Se invoca al activar la escena tras completar su carga.
     */
    virtual void OnEnter() {}

    /**
     * @brief Se invoca al abandonar la escena para liberar sus recursos locales.
     */
    virtual void OnExit() {}

    /**
     * @brief Se invoca cuando la escena queda pausada por una superposición o cambio de foco.
     */
    virtual void OnPause() {}

    /**
     * @brief Se invoca cuando la escena reanuda su ejecución tras una pausa.
     */
    virtual void OnResume() {}

    /**
     * @brief Actualiza la lógica de la escena.
     * @param dt Delta de tiempo en segundos.
     */
    virtual void Update(float dt) = 0;

    /**
     * @brief Renderiza el contenido visual de la escena.
     */
    virtual void Render() = 0;

    /**
     * @brief Retorna la lista de assets requeridos para la escena.
     * @return Vector con las rutas de los assets requeridos (vacío por defecto).
     */
    [[nodiscard]] virtual std::vector<std::string> GetRequiredAssets() const {
        return {};
    }

    /**
     * @brief Retorna el nombre legible de la escena para mensajes informativos, logs y errores.
     * @return Nombre de la escena.
     */
    [[nodiscard]] virtual std::string GetSceneName() const {
        return "Escena";
    }

    /**
     * @brief Indica si la escena renderiza de forma nativa sobre GX2 en Wii U.
     * @return true si utiliza renderizado GX2 nativo.
     */
    [[nodiscard]] virtual bool IsPureGX2() const noexcept {
        return true;
    }

    /**
     * @brief Indica si la escena limpia por sí misma el ColorBuffer principal (evita doble Clear en eDRAM).
     * @return true si la escena realiza su propio Clear.
     */
    [[nodiscard]] virtual bool ClearsFramebuffer() const noexcept {
        return false;
    }

    /**
     * @brief Indica si la escena es un menú o interfaz del sistema (donde suena la música de fondo).
     * @return true si la escena corresponde a un menú.
     */
    [[nodiscard]] virtual bool IsMenu() const {
        return false;
    }
};

} // namespace Neleo
