/**
 * @file motor_poppler.cpp
 * @brief Motor PDF basado en Poppler (API C++ «poppler-cpp»), para Linux.
 *
 * Se usa cuando se compila con -DIBZ_MOTOR_PDF=poppler (por ejemplo, en los
 * paquetes de Debian y Ubuntu, que no incluyen PDFium). Poppler se distribuye
 * con licencia GPL: el binario que lo enlaza queda bajo GPL; el código de
 * Ibanasca sigue siendo MIT (ver THIRD_PARTY_NOTICES.md).
 *
 * Produce lo mismo que motor_pdfium.cpp: tamaños con la rotación aplicada
 * (CropBox, como PDFium), búfer BGRx de 32 bits con fondo blanco y la misma
 * conversión de puntos de pantalla a coordenadas de la página.
 */
#include "motor_pdf.h"

#include "ibanascapdfcore/error.h"

#include <poppler-document.h>
#include <poppler-global.h>
#include <poppler-image.h>
#include <poppler-page.h>
#include <poppler-page-renderer.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>
#include <memory>

namespace ibz::interno {

namespace {

inline poppler::document* D(void* p) noexcept { return static_cast<poppler::document*>(p); }

/// Poppler escribe sus avisos en stderr; aquí se descartan (los errores llegan como códigos).
void sinMensajes(const std::string&, void*) {}

/// Rotación de la página en grados (0, 90, 180 o 270), en el sentido de las agujas del reloj.
int rotacion(const poppler::page& p) noexcept {
    switch (p.orientation()) {
    case poppler::page::landscape: return 90;
    case poppler::page::upside_down: return 180;
    case poppler::page::seascape: return 270;
    default: return 0;
    }
}

} // namespace

void motorIniciar() {
    poppler::set_debug_error_function(sinMensajes, nullptr);
}

void motorFinalizar() noexcept {}

void* motorAbrir(const Documento::Bytes& datos, const std::string& contrasena, const std::string& detalle,
                 std::vector<TamanoPagina>& tamanos) {
    if (datos.empty() || datos.size() > static_cast<std::size_t>(INT_MAX)) throw Error("error.formato", detalle);
    // Poppler lee directamente de «datos» (no lo copia) mientras el documento esté abierto.
    // La contraseña se prueba como de propietario y de usuario, igual que PDFium.
    std::unique_ptr<poppler::document> doc(poppler::document::load_from_raw_data(
        reinterpret_cast<const char*>(datos.data()), static_cast<int>(datos.size()), contrasena, contrasena));
    if (!doc) throw Error("error.formato", detalle);
    if (doc->is_locked()) throw Error("error.contrasena", detalle);

    const int n = doc->pages();
    tamanos.assign(static_cast<std::size_t>(n > 0 ? n : 0), TamanoPagina{});
    for (int i = 0; i < n; ++i) {
        std::unique_ptr<poppler::page> p(doc->create_page(i));
        if (!p) continue;
        const poppler::rectf r = p->page_rect(poppler::crop_box);
        float ancho = static_cast<float>(r.width());
        float alto = static_cast<float>(r.height());
        if (rotacion(*p) % 180 != 0) std::swap(ancho, alto);
        tamanos[static_cast<std::size_t>(i)] = {ancho, alto};
    }
    return doc.release();
}

void motorCerrar(void* doc) noexcept {
    delete D(doc);
}

bool motorRenderizar(void* doc, int pagina, int inicioX, int inicioY, int anchoPagina, int altoPagina,
                     int anchoBufer, int altoBufer, unsigned char* destino, int paso) noexcept {
    try {
        std::unique_ptr<poppler::page> p(D(doc)->create_page(pagina));
        if (!p || anchoPagina <= 0 || altoPagina <= 0) return false;

        // Fondo blanco en todo el búfer (lo que queda fuera de la página).
        for (int y = 0; y < altoBufer; ++y)
            std::memset(destino + static_cast<std::ptrdiff_t>(y) * paso, 0xFF,
                        static_cast<std::size_t>(anchoBufer) * 4);

        // Parte de la página que cae dentro del búfer, en píxeles de la página.
        const int x0 = std::max(0, -inicioX);
        const int y0 = std::max(0, -inicioY);
        const int x1 = std::min(anchoPagina, anchoBufer - inicioX);
        const int y1 = std::min(altoPagina, altoBufer - inicioY);
        if (x1 <= x0 || y1 <= y0) return true;

        // Resolución que da a la página completa el tamaño pedido. Poppler aplica
        // la rotación de la página por sí mismo.
        int rot = rotacion(*p);
        poppler::rectf caja = p->page_rect(poppler::crop_box);
        const double anchoPt = rot % 180 ? caja.height() : caja.width();
        const double altoPt = rot % 180 ? caja.width() : caja.height();
        if (anchoPt <= 0 || altoPt <= 0) return false;
        const double resX = 72.0 * anchoPagina / anchoPt;
        const double resY = 72.0 * altoPagina / altoPt;

        poppler::page_renderer r;
        r.set_render_hint(poppler::page_renderer::antialiasing, true);
        r.set_render_hint(poppler::page_renderer::text_antialiasing, true);
        // format_argb32 = 4 bytes por píxel: B, G, R, X en memoria (como BGRx de PDFium).
        // (format_rgb24 son solo 3 bytes por píxel.)
        r.set_image_format(poppler::image::format_argb32);
        const poppler::image img = r.render_page(p.get(), resX, resY, x0, y0, x1 - x0, y1 - y0);
        if (!img.is_valid() || img.format() != poppler::image::format_argb32) return false;

        const int filas = std::min(img.height(), y1 - y0);
        const int columnas = std::min(img.width(), x1 - x0);
        const char* origen = img.const_data();
        for (int y = 0; y < filas; ++y) {
            unsigned char* fila = destino + static_cast<std::ptrdiff_t>(inicioY + y0 + y) * paso +
                                  static_cast<std::ptrdiff_t>(inicioX + x0) * 4;
            std::memcpy(fila, origen + static_cast<std::ptrdiff_t>(y) * img.bytes_per_row(),
                        static_cast<std::size_t>(columnas) * 4);
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool motorDispositivoAPagina(void* doc, int pagina, int anchoPx, int altoPx, int x, int y, double& px,
                             double& py) noexcept {
    try {
        std::unique_ptr<poppler::page> p(D(doc)->create_page(pagina));
        if (!p || anchoPx <= 0 || altoPx <= 0) return false;
        const poppler::rectf c = p->page_rect(poppler::crop_box); // espacio de usuario, sin rotar
        const double u = static_cast<double>(x) / anchoPx;          // 0..1 hacia la derecha en pantalla
        const double v = static_cast<double>(y) / altoPx;           // 0..1 hacia abajo en pantalla
        const double x0 = c.x(), y0 = c.y(), w = c.width(), h = c.height();
        switch (rotacion(*p)) {
        case 90: // girada 90° a la derecha: arriba-izquierda en pantalla = esquina (x0, y0)
            px = x0 + v * w;
            py = y0 + u * h;
            break;
        case 180:
            px = x0 + w - u * w;
            py = y0 + v * h;
            break;
        case 270:
            px = x0 + w - v * w;
            py = y0 + h - u * h;
            break;
        default:
            px = x0 + u * w;
            py = y0 + h - v * h;
            break;
        }
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace ibz::interno
