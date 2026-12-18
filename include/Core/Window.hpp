#pragma once

/**
 * @file Window.hpp
 * @ingroup engine_core
 * @brief Capa de abstracción de ventana y swapchain multiplataforma (PAL).
 */

#include "Graphics/Color.hpp"
#include <string>

namespace Neleo {

/**
 * @brief Capa de Abstracción de Ventana y Swapchain Multiplataforma (PAL).
 *        Wii U: Cafe OS ProcUI + GX2 Nativo.
 *        Windows: Win32 HWND + WGL OpenGL 3.3 Core.
 *        Sin tipos ni dependencias de SDL2 o APIs gráficas propietarias en la cabecera pública.
 */
class Window {
public:
    /**
     * @brief Construye la descripción de una ventana sin inicializar el backend nativo.
     * @param title Título de la ventana.
     * @param width Ancho inicial en píxeles.
     * @param height Alto inicial en píxeles.
     */
    Window(const std::string& title, int width, int height);

    /// @brief Destruye la ventana y libera los recursos nativos si siguen activos.
    ~Window();

    // Prevent accidental copying (Rule of 5 for raw platform resources)
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    /**
     * @brief Inicializa la ventana nativa y el contexto gráfico de la plataforma.
     * @return true si la inicialización fue exitosa.
     */
    bool Init();

    /**
     * @brief Limpia el framebuffer activo con el color especificado.
     * @param color Color de limpieza RGBA.
     */
    void Clear(const ColorRGBA& color = ColorRGBA::Black());

    /// @brief Presenta el fotograma actual en pantalla (swap de búferes).
    void Present();

    /// @brief Cierra la ventana y libera el contexto gráfico nativo.
    void Shutdown();

    /**
     * @brief Configura el intervalo de sincronización vertical (VSync).
     * @param interval 1 para VSync activo, 0 para desactivado.
     */
    void SetSwapInterval(int interval) noexcept;

    /// @brief Alterna entre modo ventana y pantalla completa en plataformas de escritorio.
    void ToggleFullscreen() noexcept;

    /// @brief Devuelve el ancho actual de la ventana en píxeles.
    /// @return Ancho en píxeles.
    [[nodiscard]] int GetWidth() const noexcept { return m_width; }

    /// @brief Devuelve el alto actual de la ventana en píxeles.
    /// @return Alto en píxeles.
    [[nodiscard]] int GetHeight() const noexcept { return m_height; }

    /// @brief Devuelve el puntero opaco al ColorBuffer nativo activo (GX2ColorBuffer* en Wii U).
    /// @return Puntero opaco o nullptr si no aplica.
    [[nodiscard]] static void* GetActiveNativeColorBuffer() noexcept;

    /// @brief Devuelve el puntero opaco al DepthBuffer nativo activo (GX2DepthBuffer* en Wii U).
    /// @return Puntero opaco o nullptr si no aplica.
    [[nodiscard]] static void* GetActiveNativeDepthBuffer() noexcept;

    /// @brief Devuelve el puntero opaco al ContextState nativo activo (GX2ContextState* en Wii U).
    /// @return Puntero opaco o nullptr si no aplica.
    [[nodiscard]] static void* GetActiveNativeContextState() noexcept;

    /// @brief Devuelve el handle opaco de la ventana nativa (HWND en Windows).
    /// @return Puntero opaco al handle nativo o nullptr.
    [[nodiscard]] static void* GetActiveNativeWindowHandle() noexcept;

    /// @brief Indica si la aplicación posee actualmente el primer plano gráfico.
    /// @return true si está en primer plano.
    [[nodiscard]] static bool HasForeground() noexcept;

    /// @brief Indica si ProcUI ha solicitado el cierre de la aplicación.
    /// @return true si se solicitó salida.
    [[nodiscard]] static bool IsExitingProcUI() noexcept;

    /// @brief Notifica al subsistema de ventana que ProcUI solicitó salida.
    static void NotifyExitingProcUI() noexcept;

    /// @brief Adquiere los recursos gráficos de primer plano tras recuperar el foco.
    static void AcquireForeground() noexcept;

    /// @brief Libera los recursos gráficos de primer plano al pasar a segundo plano.
    static void ReleaseForeground() noexcept;

    /// @brief Procesa los eventos pendientes del sistema operativo o ProcUI.
    static void PumpPlatformEvents() noexcept;

    /**
     * @brief Limpia la ventana activa sin requerir una referencia directa a Window.
     * @param color Color de limpieza RGBA.
     */
    static void ClearActive(const ColorRGBA& color = ColorRGBA::Black()) noexcept;

    /// @brief Presenta el fotograma de la ventana activa.
    static void PresentActive() noexcept;

private:
    std::string m_title;
    int m_width{1280};
    int m_height{720};
    bool m_ownsWindow{false};
};

} // namespace Neleo
