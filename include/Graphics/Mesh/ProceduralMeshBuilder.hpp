#pragma once

/**
 * @file ProceduralMeshBuilder.hpp
 * @ingroup engine_graphics
 * @brief Constructores procedurales de primitivas 3D, terrenos y geometría sobre splines.
 */

#include "Graphics/Mesh/StaticMesh.hpp"
#include "Core/Math/SplineCurve.hpp"
#include <cstdint>

namespace Neleo::Graphics::ProceduralMeshBuilder {

/**
 * @brief Construye un plano horizontal en Y=0 con normales (+Y) y coordenadas UV escalables.
 * @param outMesh Malla estática destino.
 * @param width Ancho total en el eje X.
 * @param depth Profundidad total en el eje Z.
 * @param uvScaleX Factor de escala UV en X.
 * @param uvScaleZ Factor de escala UV en Z.
 * @param subdivX Subdivisiones en X.
 * @param subdivZ Subdivisiones en Z.
 * @param r Componente rojo del color de vértice.
 * @param g Componente verde del color de vértice.
 * @param b Componente azul del color de vértice.
 * @return true si la malla se construyó correctamente.
 */
[[nodiscard]] bool CreatePlane(StaticMesh& outMesh,
                               float width,
                               float depth,
                               float uvScaleX = 1.0f,
                               float uvScaleZ = 1.0f,
                               uint32_t subdivX = 1u,
                               uint32_t subdivZ = 1u,
                               float r = 1.0f,
                               float g = 1.0f,
                               float b = 1.0f);

/**
 * @brief Construye un quad vertical centrado en el plano XY (Z=0) con normal (+Z), ideal para billboards/partículas.
 * @param outMesh Malla estática destino.
 * @param width Ancho del quad.
 * @param height Alto del quad.
 * @param uvScaleX Factor de escala UV en X.
 * @param uvScaleY Factor de escala UV en Y.
 * @param r Componente rojo del color de vértice.
 * @param g Componente verde del color de vértice.
 * @param b Componente azul del color de vértice.
 * @return true si la malla se construyó correctamente.
 */
[[nodiscard]] bool CreateQuadXY(StaticMesh& outMesh,
                                float width = 1.0f,
                                float height = 1.0f,
                                float uvScaleX = 1.0f,
                                float uvScaleY = 1.0f,
                                float r = 1.0f,
                                float g = 1.0f,
                                float b = 1.0f);

/**
 * @brief Construye un cubo centrado en el origen con normales ortogonales por cara y UV escalables.
 * @param outMesh Malla estática destino.
 * @param size Longitud de cada arista del cubo.
 * @param uvScale Factor de escala uniforme de coordenadas UV.
 * @param r Componente rojo del color de vértice.
 * @param g Componente verde del color de vértice.
 * @param b Componente azul del color de vértice.
 * @return true si la malla se construyó correctamente.
 */
[[nodiscard]] bool CreateCube(StaticMesh& outMesh,
                              float size = 1.0f,
                              float uvScale = 1.0f,
                              float r = 1.0f,
                              float g = 1.0f,
                              float b = 1.0f);

/**
 * @brief Construye una esfera UV paramétrica con normales suaves y coordenadas esféricas (reusable en G1..G8).
 * @param outMesh Malla estática destino.
 * @param radius Radio de la esfera.
 * @param slices Segmentos longitudinales.
 * @param stacks Segmentos latitudinales.
 * @param r Componente rojo del color de vértice.
 * @param g Componente verde del color de vértice.
 * @param b Componente azul del color de vértice.
 * @return true si la malla se construyó correctamente.
 */
[[nodiscard]] bool CreateUVSphere(StaticMesh& outMesh,
                                  float radius = 1.0f,
                                  uint32_t slices = 24u,
                                  uint32_t stacks = 16u,
                                  float r = 1.0f,
                                  float g = 1.0f,
                                  float b = 1.0f);

/**
 * @brief Evalúa de forma determinista la altura del terreno procedural en coordenadas mundo (x, z).
 * @param x Coordenada X en espacio mundo.
 * @param z Coordenada Z en espacio mundo.
 * @param maxHeight Altura máxima del terreno.
 * @return Altura evaluada en el punto (x, z).
 */
[[nodiscard]] float EvaluateTerrainHeight(float x, float z, float maxHeight = 5.5f) noexcept;

/**
 * @brief Construye una malla de terreno por heightmap con normales analíticas por diferencias centrales
 *        y atributos (altura normalizada en R, pendiente 1-Ny en G) en el color de vértice (CGP Cap. 12).
 * @param outMesh Malla estática destino.
 * @param width Ancho del terreno en X.
 * @param depth Profundidad del terreno en Z.
 * @param gridX Número de celdas en X.
 * @param gridZ Número de celdas en Z.
 * @param maxHeight Altura máxima del terreno.
 * @return true si la malla se construyó correctamente.
 */
[[nodiscard]] bool CreateHeightmapTerrain(StaticMesh& outMesh,
                                          float width = 56.0f,
                                          float depth = 56.0f,
                                          uint32_t gridX = 48u,
                                          uint32_t gridZ = 48u,
                                          float maxHeight = 5.5f);

/**
 * @brief Extruye un tubo cerrado por anillos alrededor de una SplineCurve
 *        usando Marcos de Transporte Paralelo (sin torsión abrupta).
 * @param outMesh Malla estática destino.
 * @param curve Curva spline guía.
 * @param pathSegments Número de segmentos a lo largo de la curva.
 * @param radialSegments Número de segmentos radiales por anillo.
 * @param radius Radio del tubo.
 * @param r Componente rojo del color de vértice.
 * @param g Componente verde del color de vértice.
 * @param b Componente azul del color de vértice.
 * @return true si la malla se construyó correctamente.
 */
[[nodiscard]] bool CreateSplineTube(StaticMesh& outMesh,
                                    const Core::Math::SplineCurve& curve,
                                    uint32_t pathSegments = 32u,
                                    uint32_t radialSegments = 12u,
                                    float radius = 0.25f,
                                    float r = 1.0f,
                                    float g = 1.0f,
                                    float b = 1.0f);

/**
 * @brief Extruye una cinta plana orientada por Marcos de Transporte Paralelo.
 * @param outMesh Malla estática destino.
 * @param curve Curva spline guía.
 * @param pathSegments Número de segmentos a lo largo de la curva.
 * @param halfWidth Semiancho de la cinta.
 * @param r Componente rojo del color de vértice.
 * @param g Componente verde del color de vértice.
 * @param b Componente azul del color de vértice.
 * @return true si la malla se construyó correctamente.
 */
[[nodiscard]] bool CreateSplineRibbon(StaticMesh& outMesh,
                                      const Core::Math::SplineCurve& curve,
                                      uint32_t pathSegments = 32u,
                                      float halfWidth = 0.35f,
                                      float r = 1.0f,
                                      float g = 1.0f,
                                      float b = 1.0f);

} // namespace Neleo::Graphics::ProceduralMeshBuilder
