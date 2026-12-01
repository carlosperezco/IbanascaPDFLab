/**
 * @file motor_pdfium.cpp
 * @brief Motor PDF basado en PDFium (Windows, Android y Linux con PDFium).
 */
#include "motor_pdf.h"

#include "ibanascapdfcore/error.h"

#include <fpdfview.h>

#include <mutex>

namespace ibz::interno {

namespace {

inline FPDF_DOCUMENT D(void* p) noexcept { return static_cast<FPDF_DOCUMENT>(p); }

bool iniciado = false;

/// Traduce el último error de PDFium a una clave.
[[noreturn]] void lanzarErrorPdfium(const std::string& detalle) {
    switch (FPDF_GetLastError()) {
    case FPDF_ERR_PASSWORD: throw Error("error.contrasena", detalle);
    case FPDF_ERR_SECURITY: throw Error("error.seguridad", detalle);
    case FPDF_ERR_FILE: throw Error("error.leer", detalle);
    default: throw Error("error.formato", detalle);
    }
}

} // namespace

void motorIniciar() {
    static std::once_flag una;
    std::call_once(una, [] {
        FPDF_LIBRARY_CONFIG cfg{};
        cfg.version = 2;
        FPDF_InitLibraryWithConfig(&cfg);
        iniciado = true;
    });
}

void motorFinalizar() noexcept {
    if (iniciado) {
        FPDF_DestroyLibrary();
        iniciado = false;
    }
}

void* motorAbrir(const Documento::Bytes& datos, const std::string& contrasena, const std::string& detalle,
                 std::vector<TamanoPagina>& tamanos) {
    FPDF_DOCUMENT doc = FPDF_LoadMemDocument64(datos.data(), datos.size(),
                                               contrasena.empty() ? nullptr : contrasena.c_str());
    if (!doc) lanzarErrorPdfium(detalle);

    const int n = FPDF_GetPageCount(doc);
    tamanos.assign(static_cast<std::size_t>(n > 0 ? n : 0), TamanoPagina{});
    for (int i = 0; i < n; ++i) {
        FS_SIZEF t{};
        if (FPDF_GetPageSizeByIndexF(doc, i, &t)) tamanos[static_cast<std::size_t>(i)] = {t.width, t.height};
    }
    return doc;
}

void motorCerrar(void* doc) noexcept {
    if (doc) FPDF_CloseDocument(D(doc));
}

bool motorRenderizar(void* doc, int pagina, int inicioX, int inicioY, int anchoPagina, int altoPagina,
                     int anchoBufer, int altoBufer, unsigned char* destino, int paso) noexcept {
    FPDF_PAGE p = FPDF_LoadPage(D(doc), pagina);
    if (!p) return false;
    FPDF_BITMAP b = FPDFBitmap_CreateEx(anchoBufer, altoBufer, FPDFBitmap_BGRx, destino, paso);
    if (!b) {
        FPDF_ClosePage(p);
        return false;
    }
    FPDFBitmap_FillRect(b, 0, 0, anchoBufer, altoBufer, 0xFFFFFFFF);
    FPDF_RenderPageBitmap(b, p, inicioX, inicioY, anchoPagina, altoPagina, 0, FPDF_ANNOT);
    FPDFBitmap_Destroy(b);
    FPDF_ClosePage(p);
    return true;
}

bool motorDispositivoAPagina(void* doc, int pagina, int anchoPx, int altoPx, int x, int y, double& px,
                             double& py) noexcept {
    FPDF_PAGE p = FPDF_LoadPage(D(doc), pagina);
    if (!p) return false;
    const bool ok = FPDF_DeviceToPage(p, 0, 0, anchoPx, altoPx, 0, x, y, &px, &py);
    FPDF_ClosePage(p);
    return ok;
}

} // namespace ibz::interno
