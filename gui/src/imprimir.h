/**
 * @file imprimir.h
 * @brief Imprimir el documento con el diálogo de impresión del sistema (GtkPrintOperation).
 */
#pragma once

#include <gtk/gtk.h>

namespace ibz {
class Documento;
} // namespace ibz

namespace ibz::gui {

/**
 * @brief Abre el diálogo de impresión e imprime las páginas elegidas.
 *
 * Cada página se dibuja con el motor PDF a la resolución de la impresora (máximo
 * 300 ppp), ajustada al área imprimible sin ampliarla, centrada y girada según
 * su forma. Respeta el permiso «imprimir» del autor del PDF. Muestra los errores.
 * @param paginaActual Página visible (base 0), para la opción «Página actual».
 */
void imprimir(GtkWindow* padre, const Documento& doc, int paginaActual);

} // namespace ibz::gui
