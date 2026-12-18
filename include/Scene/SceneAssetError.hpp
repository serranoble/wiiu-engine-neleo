#pragma once

/**
 * @file SceneAssetError.hpp
 * @ingroup engine_framework
 * @brief Escena modal defensiva que informa sobre recursos faltantes al cargar una escena.
 */

#include "Scene/IScene.hpp"
#include "Graphics/UIComponents.hpp"
#include <string>
#include <vector>

namespace Neleo {

/**
 * @brief Escena modal defensiva que bloquea el inicio de una escena cuando faltan recursos,
 * informando al usuario en pantalla de los archivos faltantes y permitiéndole volver al menú.
 */
class SceneAssetError : public IScene {
public:
    /**
     * @brief Construye la escena de error indicando la escena destino y los recursos faltantes.
     * @param targetSceneName Nombre de la escena que no pudo iniciarse.
     * @param missingAssets Lista de rutas de archivos faltantes.
     */
    SceneAssetError(std::string targetSceneName, std::vector<std::string> missingAssets);
    ~SceneAssetError() override = default;

    /**
     * @brief Inicializa el botón de aceptación y la animación de entrada.
     */
    void OnEnter() override;

    /**
     * @brief Actualiza la animación y procesa la interacción del usuario para volver al menú.
     * @param dt Delta de tiempo en segundos.
     */
    void Update(float dt) override;

    /**
     * @brief Renderiza el panel de error con la lista de recursos faltantes.
     */
    void Render() override;

    /**
     * @brief Retorna el nombre legible de la escena de error.
     * @return Nombre descriptivo de la escena.
     */
    [[nodiscard]] std::string GetSceneName() const override {
        return "Error: Recursos No Encontrados";
    }

private:
    std::string m_targetSceneName;
    std::vector<std::string> m_missingAssets;
    UIButton m_acceptButton;
    float m_animTime{0.0f};
};

} // namespace Neleo
