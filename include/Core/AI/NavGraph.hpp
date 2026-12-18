#pragma once

/**
 * @file NavGraph.hpp
 * @ingroup engine_ai
 * @brief Grafo de navegación espacial con capacidad fija estática y cero asignaciones dinámicas.
 */

#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>
#include <cstddef>
#include <limits>

namespace Neleo {

/**
 * @brief Sub-sistema de Grafos de Navegación Espacial (NavGraph) para Consolas.
 * 
 * @author Wii U Game Engine Architecture Team
 * @date Noviembre 2026 (Hito 120 - Capítulo 19 Jason Gregory)
 * 
 * @par Fundamento Teórico y Literatura:
 * - **Jason Gregory** (*Game Engine Architecture*, 3ª Edición, Cap. 19.1.1 "Discretizing the World").
 * - **Amit Patel** (*Red Blob Games: Introduction to A* and Graph Search*).
 * 
 * @par Principios de Consola y Multiplataforma:
 * - **Cero Asignaciones en el Heap (0 Heap Allocs a 60 FPS):** Capacidad fija estática de nodos y aristas.
 * - **Desacoplamiento Absoluto:** Código C++20 puro, 100% portable a Nintendo Switch, 3DS o PC.
 */

/**
 * @brief Arista dirigida en el grafo de navegación.
 */
struct NavEdge {
    uint32_t targetNodeId{0}; ///< Identificador del nodo destino.
    float cost{0.0f};         ///< Costo de desplazamiento hacia el nodo destino.
};

/**
 * @brief Nodo espacial del grafo de navegación.
 */
struct NavNode {
    static constexpr size_t MAX_EDGES_PER_NODE = 8; ///< Máximo de aristas salientes por nodo.

    uint32_t id{0};                                  ///< Identificador único del nodo.
    Point3D position{0.0f, 0.0f, 0.0f};              ///< Posición 3D del nodo en espacio de mundo.
    float radius{1.2f};                              ///< Radio métrico de cobertura del nodo.
    uint32_t edgeCount{0};                           ///< Cantidad de aristas salientes activas.
    std::array<NavEdge, MAX_EDGES_PER_NODE> edges{}; ///< Arreglo fijo de aristas salientes.
    bool occupied{false};                            ///< Indica si el nodo está ocupado temporalmente.

    /**
     * @brief Comprueba si existe una arista saliente hacia el nodo indicado.
     * @param targetId Identificador del nodo destino.
     * @return `true` si el nodo tiene una arista directa hacia `targetId`.
     */
    [[nodiscard]] bool HasEdgeTo(uint32_t targetId) const noexcept {
        for (uint32_t i = 0; i < edgeCount; ++i) {
            if (edges[i].targetNodeId == targetId) return true;
        }
        return false;
    }
};

/**
 * @brief Grafo espacial de navegación con capacidad fija y cero asignaciones en heap.
 */
class NavGraph {
public:
    static constexpr size_t MAX_NODES = 64;               ///< Capacidad máxima de nodos del grafo.
    static constexpr uint32_t INVALID_NODE_ID = 0xFFFFFFFFU; ///< Centinela para identificador de nodo inválido.

    NavGraph() noexcept;                          ///< Construye un grafo de navegación vacío.
    ~NavGraph() noexcept = default;               ///< Destructor por defecto.

    NavGraph(const NavGraph&) = delete;            ///< Copia deshabilitada.
    NavGraph& operator=(const NavGraph&) = delete; ///< Asignación por copia deshabilitada.
    NavGraph(NavGraph&&) noexcept = default;       ///< Constructor por movimiento por defecto.
    /** @brief Asignación por movimiento por defecto. @return Referencia a este grafo. */
    NavGraph& operator=(NavGraph&&) noexcept = default;

    /**
     * @brief Limpia todos los nodos y aristas del grafo.
     */
    void Clear() noexcept;

    /**
     * @brief Añade un nuevo nodo de navegación en la posición tridimensional especificada.
     * @param position Coordenadas mundiales del nodo (X, Y, Z).
     * @param radius Radio métrico de llegada/cobertura del nodo.
     * @return Identificador entero del nodo o INVALID_NODE_ID si se superó la capacidad máxima.
     */
    uint32_t AddNode(const Point3D& position, float radius = 1.2f) noexcept;

    /**
     * @brief Añade una arista dirigida entre dos nodos existentes.
     * @param fromId Nodo de origen.
     * @param toId Nodo de destino.
     * @param customCost Costo métrico (si es < 0, se calcula la distancia euclidiana 3D).
     * @return true si la arista fue insertada con éxito.
     */
    bool AddEdge(uint32_t fromId, uint32_t toId, float customCost = -1.0f) noexcept;

    /**
     * @brief Añade una arista bidireccional transitable en ambos sentidos.
     * @param aId Identificador del primer nodo.
     * @param bId Identificador del segundo nodo.
     * @param customCost Costo métrico (si es menor que 0, se calcula la distancia euclidiana 3D).
     * @return `true` si ambas aristas se insertaron correctamente.
     */
    bool AddBiDirectionalEdge(uint32_t aId, uint32_t bId, float customCost = -1.0f) noexcept;

    /**
     * @brief Obtiene el puntero de solo lectura a un nodo por su ID.
     * @param id Identificador del nodo.
     * @return Puntero constante al nodo, o `nullptr` si el identificador no es válido.
     */
    [[nodiscard]] const NavNode* GetNode(uint32_t id) const noexcept;

    /**
     * @brief Encuentra el nodo más cercano a una posición espacial arbitraria.
     * @param pos Coordenada de consulta.
     * @return ID del nodo más cercano o `INVALID_NODE_ID` si el grafo está vacío.
     */
    [[nodiscard]] uint32_t FindNearestNode(const Point3D& pos) const noexcept;

    /**
     * @brief Obtiene la cantidad de nodos actualmente registrados en el grafo.
     * @return Número de nodos activos.
     */
    [[nodiscard]] size_t GetNodeCount() const noexcept { return m_nodeCount; }

    /**
     * @brief Obtiene el arreglo interno de nodos del grafo.
     * @return Referencia constante al arreglo fijo de nodos.
     */
    [[nodiscard]] const std::array<NavNode, MAX_NODES>& GetNodes() const noexcept { return m_nodes; }

private:
    std::array<NavNode, MAX_NODES> m_nodes{};
    uint32_t m_nodeCount{0};
};

} // namespace Neleo
