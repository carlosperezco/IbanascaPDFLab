/**
 * @file exportar.h
 * @brief Exportar páginas como imágenes PNG (dibujadas con el motor PDF, escritas con zlib).
 */
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ibz {

class Documento;

/**
 * @brief Guarda cada página elegida como PNG en @p carpeta: `<base>-p001.png`, …
 *
 * Antes de escribir nada comprueba que ningún archivo exista (nunca se sobrescribe).
 * Respeta el permiso «copiar» que el autor del PDF haya fijado.
 * @param paginas Índices base 0.
 * @param ppp     Resolución (72 a 600).
 * @return Rutas creadas, en orden.
 * @throws ibz::Error("error.rangos"), ("error.existe"), ("error.escribir"),
 *         ("error.permisos_copiar"), ("error.imagen_grande"), ("error.dibujar").
 */
std::vector<std::filesystem::path> exportarPaginasPng(const Documento& doc, const std::vector<int>& paginas, int ppp,
                                                      const std::filesystem::path& carpeta, const std::string& base);

} // namespace ibz
