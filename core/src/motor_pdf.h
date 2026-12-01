/**
 * @file motor_pdf.h
 * @brief Motor que abre y dibuja las páginas (interno del núcleo).
 *
 * Hay dos implementaciones intercambiables, que se eligen al compilar con la
 * opción de CMake IBZ_MOTOR_PDF:
 *  - motor_pdfium.cpp  (por defecto: Windows, Android y Linux con PDFium)
 *  - motor_poppler.cpp (Linux con la biblioteca Poppler del sistema, p. ej. Debian)
 *
 * Las dos producen lo mismo: tamaños de página tal como se ven (rotación
 * aplicada), dibujo en un búfer BGRx de 32 bits y conversión de un punto de la
 * pantalla a coordenadas de la página. La edición del PDF no depende del motor
 * (la hace QPDF).
 */
#pragma once

#include "ibanascapdfcore/documento.h"

#include <string>
#include <vector>

namespace ibz::interno {

/// Inicializa la biblioteca del motor (una vez).
void motorIniciar();

/// Libera la biblioteca del motor (al salir).
void motorFinalizar() noexcept;

/**
 * @brief Abre un PDF desde memoria.
 *
 * El motor puede leer de @p datos mientras el documento esté abierto: quien
 * llama mantiene vivo el búfer (Documento lo mueve, no lo copia).
 * @param tamanos Recibe el tamaño de cada página en puntos, con la rotación aplicada.
 * @return Documento del motor (opaco).
 * @throws ibz::Error ("error.contrasena", "error.seguridad", "error.leer", "error.formato").
 */
void* motorAbrir(const Documento::Bytes& datos, const std::string& contrasena, const std::string& detalle,
                 std::vector<TamanoPagina>& tamanos);

/// Cierra un documento devuelto por motorAbrir().
void motorCerrar(void* doc) noexcept;

/// Ver Documento::renderizar().
bool motorRenderizar(void* doc, int pagina, int inicioX, int inicioY, int anchoPagina, int altoPagina,
                     int anchoBufer, int altoBufer, unsigned char* destino, int paso) noexcept;

/// Ver Documento::dispositivoAPagina().
bool motorDispositivoAPagina(void* doc, int pagina, int anchoPx, int altoPx, int x, int y, double& px,
                             double& py) noexcept;

} // namespace ibz::interno
