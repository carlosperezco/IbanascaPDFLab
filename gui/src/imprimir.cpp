/**
 * @file imprimir.cpp
 * @brief Impresión con GtkPrintOperation: diálogo nativo en Windows, GTK/CUPS en Linux.
 *
 * El motor PDF (PDFium o Poppler) dibuja cada página como imagen en una superficie
 * de cairo; GTK la envía a la impresora. Solo se dibuja una página a la vez, así que
 * la memoria no depende del número de páginas.
 */
#include "imprimir.h"

#include "dialogos.h"
#include "util.h"

#include <ibanascapdfcore/documento.h>
#include <ibanascapdfcore/error.h>
#include <ibanascapdfcore/idioma.h>
#include <ibanascapdfcore/propiedades.h>
#include <ibanascapdfcore/rutas.h>

#include <algorithm>
#include <cmath>
#include <exception>

namespace ibz::gui {

namespace {

/// Resolución con que se dibujan las páginas: la de la impresora, entre estos límites.
constexpr double kPppMinimo = 150.0;
constexpr double kPppMaximo = 300.0;

/// Ajustes de impresora y papel de la última impresión (durante la sesión).
GtkPrintSettings* gAjustes = nullptr;
GtkPageSetup* gPapel = nullptr;

/// Orientación del papel según la forma de cada página (horizontal si es más ancha).
void alPedirPapel(GtkPrintOperation*, GtkPrintContext*, gint pagina, GtkPageSetup* papel, gpointer datos) {
    const auto* doc = static_cast<const Documento*>(datos);
    if (pagina < 0 || pagina >= doc->paginas()) return;
    const TamanoPagina& t = doc->tamano(pagina);
    gtk_page_setup_set_orientation(papel, t.ancho > t.alto ? GTK_PAGE_ORIENTATION_LANDSCAPE
                                                           : GTK_PAGE_ORIENTATION_PORTRAIT);
}

void alDibujarPagina(GtkPrintOperation*, GtkPrintContext* ctx, gint pagina, gpointer datos) {
    const auto* doc = static_cast<const Documento*>(datos);
    if (pagina < 0 || pagina >= doc->paginas()) return;
    const TamanoPagina& t = doc->tamano(pagina);
    if (t.ancho <= 0.f || t.alto <= 0.f) return;

    // Área imprimible en puntos (la unidad elegida en la operación).
    const double ancho = gtk_print_context_get_width(ctx);
    const double alto = gtk_print_context_get_height(ctx);
    // Se reduce para que quepa; nunca se amplía (una página A5 sale a tamaño real).
    const double escala = std::min({1.0, ancho / t.ancho, alto / t.alto});
    const double anchoPt = t.ancho * escala;
    const double altoPt = t.alto * escala;

    const double ppp = std::clamp(gtk_print_context_get_dpi_x(ctx), kPppMinimo, kPppMaximo);
    const int anchoPx = std::max(1, static_cast<int>(std::lround(anchoPt * ppp / 72.0)));
    const int altoPx = std::max(1, static_cast<int>(std::lround(altoPt * ppp / 72.0)));

    cairo_surface_t* imagen = cairo_image_surface_create(CAIRO_FORMAT_RGB24, anchoPx, altoPx);
    if (cairo_surface_status(imagen) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(imagen);
        return;
    }
    cairo_surface_flush(imagen);
    // BGRx de Documento::renderizar = CAIRO_FORMAT_RGB24 en little-endian.
    const bool ok = doc->renderizar(pagina, 0, 0, anchoPx, altoPx, anchoPx, altoPx,
                                    cairo_image_surface_get_data(imagen), cairo_image_surface_get_stride(imagen));
    cairo_surface_mark_dirty(imagen);
    if (ok) {
        cairo_t* cr = gtk_print_context_get_cairo_context(ctx);
        cairo_save(cr);
        cairo_translate(cr, (ancho - anchoPt) / 2.0, (alto - altoPt) / 2.0);
        cairo_scale(cr, anchoPt / anchoPx, altoPt / altoPx);
        cairo_set_source_surface(cr, imagen, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
        cairo_paint(cr);
        cairo_restore(cr);
    }
    cairo_surface_destroy(imagen);
}

} // namespace

void imprimir(GtkWindow* padre, const Documento& doc, int paginaActual) {
    if (!doc.abierto()) return;
    try {
        const Permisos p = permisos(doc);
        if (!p.imprimir && !p.propietario) throw Error("error.permisos_imprimir");
    } catch (const Error& e) {
        mostrarError(padre, e);
        return;
    } catch (const std::exception& e) {
        mostrarErrorTexto(padre, tr("error.desconocido"), e.what());
        return;
    }

    GtkPrintOperation* op = gtk_print_operation_new();
    if (gAjustes) gtk_print_operation_set_print_settings(op, gAjustes);
    if (gPapel) gtk_print_operation_set_default_page_setup(op, gPapel);
    gtk_print_operation_set_n_pages(op, doc.paginas());
    gtk_print_operation_set_current_page(op, std::clamp(paginaActual, 0, doc.paginas() - 1));
    gtk_print_operation_set_unit(op, GTK_UNIT_POINTS);
    gtk_print_operation_set_use_full_page(op, FALSE);
    gtk_print_operation_set_embed_page_setup(op, TRUE);
    gtk_print_operation_set_show_progress(op, TRUE);
    gtk_print_operation_set_job_name(op, utf8(doc.ruta().filename()).c_str());
    g_signal_connect(op, "request-page-setup", G_CALLBACK(alPedirPapel), const_cast<Documento*>(&doc));
    g_signal_connect(op, "draw-page", G_CALLBACK(alDibujarPagina), const_cast<Documento*>(&doc));

    GError* error = nullptr;
    const GtkPrintOperationResult r = gtk_print_operation_run(op, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, padre, &error);
    if (r == GTK_PRINT_OPERATION_RESULT_ERROR) {
        mostrarErrorTexto(padre, tr("error.imprimir"), error ? error->message : "");
    } else if (r == GTK_PRINT_OPERATION_RESULT_APPLY) {
        // Se recuerdan impresora, copias y papel para la próxima vez.
        if (GtkPrintSettings* s = gtk_print_operation_get_print_settings(op)) {
            if (gAjustes) g_object_unref(gAjustes);
            gAjustes = GTK_PRINT_SETTINGS(g_object_ref(s));
        }
        if (GtkPageSetup* ps = gtk_print_operation_get_default_page_setup(op)) {
            if (gPapel) g_object_unref(gPapel);
            gPapel = GTK_PAGE_SETUP(g_object_ref(ps));
        }
    }
    g_clear_error(&error);
    g_object_unref(op);
}

} // namespace ibz::gui
