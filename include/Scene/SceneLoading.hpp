#pragma once

/**
 * @file SceneLoading.hpp
 * @ingroup engine_framework
 * @brief Escena inicial de carga de recursos y transición al menú principal.
 */

#include "Scene/IScene.hpp"
#include "Core/StackString.hpp"
#include "Graphics/Color.hpp"
#include <string>

namespace Neleo {

/**
 * @brief Escena inicial de carga de recursos y transición al menú principal.
 */
class SceneLoading : public IScene {
public:
    /**
     * @brief Construye la escena de carga inicializando su estado de progreso.
     */
    SceneLoading();
    ~SceneLoading() override = default;

    /**
     * @brief Prepara la animación y el texto de estado al entrar en la escena.
     */
    void OnEnter() override;

    /**
     * @brief Actualiza el progreso de carga y gestiona la transición al finalizar.
     * @param dt Delta de tiempo en segundos.
     */
    void Update(float dt) override;

    /**
     * @brief Renderiza la barra de progreso y los indicadores visuales de carga.
     */
    void Render() override;

    /**
     * @brief Retorna los assets de audio requeridos por la pantalla de carga.
     * @return Vector con las rutas de los assets requeridos.
     */
    [[nodiscard]] std::vector<std::string> GetRequiredAssets() const override {
        return {"music.wav", "click.wav"};
    }

    /**
     * @brief Retorna el nombre legible de la pantalla de carga.
     * @return Nombre de la escena.
     */
    [[nodiscard]] std::string GetSceneName() const override {
        return "Pantalla de Carga";
    }

    /**
     * @brief Indica que la pantalla de carga se comporta como menú para efectos de audio.
     * @return true siempre.
     */
    [[nodiscard]] bool IsMenu() const override {
        return true;
    }

private:
    float m_progress{0.0f};      // 0.0f a 1.0f
    float m_targetProgress{0.0f};
    StackString<128> m_statusText{};
    float m_pulseAnim{0.0f};
    float m_finishTimer{0.0f};
};

} // namespace Neleo
