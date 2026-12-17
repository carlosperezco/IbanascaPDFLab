/**
 * @file exportar_imagen.cpp
 * @brief Módulo: guardar páginas como imágenes PNG (<nombre>-p001.png …).
 *
 * El documento abierto no cambia y nunca se sobrescriben archivos existentes.
 */
#include "ibanascapdfcore/documento.h"
#include "ibanascapdfcore/exportar.h"
#include "ibanascapdfcore/idioma.h"
#include "ibanascapdfcore/modulo.h"
#include "ibanascapdfcore/rangos.h"
#include "ibanascapdfcore/rutas.h"

#include <cstdlib>
#include <string>

namespace {

class ExportarImagen final : public ibz::Modulo {
public:
    const char* id() const override { return "exportar_imagen"; }
    const char* menu() const override { return "documento"; }
    int orden() const override { return 30; }
    bool modificaDocumento() const override { return false; }
    std::vector<ibz::Parametro> parametros() const override {
        ibz::Parametro paginas;
        paginas.id = "paginas";
        paginas.clave = "param.paginas";
        paginas.tipo = ibz::TipoParametro::Paginas;
        paginas.defecto = "@actual";

        ibz::Parametro ppp;
        ppp.id = "ppp";
        ppp.clave = "param.ppp";
        ppp.tipo = ibz::TipoParametro::Opcion;
        ppp.opciones = {"96", "150", "300"};
        ppp.defecto = "150";

        ibz::Parametro carpeta;
        carpeta.id = "carpeta";
        carpeta.clave = "param.carpeta";
        carpeta.tipo = ibz::TipoParametro::Carpeta;
        carpeta.defecto = "@carpeta";

        ibz::Parametro nombre;
        nombre.id = "nombre";
        nombre.clave = "param.nombre";
        nombre.tipo = ibz::TipoParametro::Texto;
        nombre.defecto = "@nombre";
        return {paginas, ppp, carpeta, nombre};
    }
    std::string ejecutar(ibz::Documento& doc, const ibz::Valores& v) const override {
        const std::vector<int> paginas = ibz::paginasElegidas(v, "paginas", doc.paginas());
        const int ppp = std::atoi(ibz::valor(v, "ppp", "150").c_str());
        const std::filesystem::path carpeta = v.count("carpeta") && !v.at("carpeta").empty()
                                                  ? ibz::desdeUtf8(v.at("carpeta"))
                                                  : doc.ruta().parent_path();
        const std::string base = ibz::valor(v, "nombre", ibz::utf8(doc.ruta().stem()));
        const auto creados = ibz::exportarPaginasPng(doc, paginas, ppp, carpeta, base);
        if (creados.size() == 1) return ibz::formato(ibz::tr("mensaje.extraido"), {ibz::utf8(creados.front())});
        return ibz::formato(ibz::tr("mensaje.separado"), {std::to_string(creados.size()), ibz::utf8(carpeta)});
    }
};

} // namespace

IBZ_REGISTRAR_MODULO(ExportarImagen);
