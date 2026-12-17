/**
 * @file propiedades.cpp
 * @brief Propiedades del documento, permisos y contraseñas con QPDF.
 */
#include "ibanascapdfcore/propiedades.h"

#include "ibanascapdfcore/documento.h"
#include "ibanascapdfcore/error.h"
#include "ibanascapdfcore/rutas.h"

#include <qpdf/Buffer.hh>
#include <qpdf/Constants.h>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFFormFieldObjectHelper.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFWriter.hh>

#include <cctype>
#include <ctime>
#include <exception>
#include <fstream>
#include <memory>
#include <random>
#include <system_error>

namespace fs = std::filesystem;

namespace ibz {

namespace {

std::unique_ptr<QPDF> abrir(const Documento& doc) {
    if (!doc.abierto()) throw Error("error.sin_documento");
    auto pdf = std::make_unique<QPDF>();
    pdf->setSuppressWarnings(true);
    const auto& b = doc.bytes();
    pdf->processMemoryFile("documento", reinterpret_cast<const char*>(b.data()), b.size(),
                           doc.contrasena().empty() ? nullptr : doc.contrasena().c_str());
    return pdf;
}

Documento::Bytes aMemoria(QPDFWriter& w) {
    w.setOutputMemory();
    w.write();
    const std::shared_ptr<Buffer> buf = w.getBufferSharedPointer();
    const unsigned char* p = buf->getBuffer();
    return Documento::Bytes(p, p + buf->getSize());
}

Permisos permisosDe(QPDF& pdf) {
    Permisos p;
    if (!pdf.isEncrypted()) return p;
    p.cifrado = true;
    p.propietario = pdf.ownerPasswordMatched();
    p.imprimir = pdf.allowPrintLowRes();
    p.copiar = pdf.allowExtractAll();
    p.modificar = pdf.allowModifyAll();
    return p;
}

/// Escribe una copia del documento (temporal + renombrar). Nunca sobre el archivo original.
void escribirCopia(const Documento& doc, const fs::path& ruta, const Documento::Bytes& datos) {
    const std::string nombre = utf8(ruta);
    std::error_code ec;
    if (!doc.esNuevo() && fs::exists(ruta, ec) && fs::equivalent(ruta, doc.ruta(), ec))
        throw Error("error.sobrescribir_original", nombre);
    fs::path temporal = ruta;
    temporal += ".tmp";
    {
        std::ofstream f(temporal, std::ios::binary | std::ios::trunc);
        if (!f) throw Error("error.escribir", nombre);
        f.write(reinterpret_cast<const char*>(datos.data()), static_cast<std::streamsize>(datos.size()));
        if (!f) {
            f.close();
            fs::remove(temporal, ec);
            throw Error("error.escribir", nombre);
        }
    }
    fs::rename(temporal, ruta, ec);
    if (ec) {
        fs::remove(temporal, ec);
        throw Error("error.escribir", nombre);
    }
}

/// Texto de una entrada del diccionario /Info (vacío si no existe o no es texto).
std::string textoInfo(QPDFObjectHandle info, const char* clave) {
    if (!info.isDictionary() || !info.hasKey(clave)) return {};
    QPDFObjectHandle v = info.getKey(clave);
    return v.isString() ? v.getUTF8Value() : std::string();
}

/// Fecha PDF ("D:20261201123000+01'00'") → "2026-12-01 12:30" (vacío si no se entiende).
std::string fechaLegible(const std::string& pdf) {
    std::string d;
    std::size_t i = pdf.rfind("D:", 0) == 0 ? 2 : 0;
    for (; i < pdf.size() && d.size() < 12 && std::isdigit(static_cast<unsigned char>(pdf[i])); ++i) d += pdf[i];
    if (d.size() < 8) return {};
    std::string r = d.substr(0, 4) + "-" + d.substr(4, 2) + "-" + d.substr(6, 2);
    if (d.size() >= 12) r += " " + d.substr(8, 2) + ":" + d.substr(10, 2);
    return r;
}

/// Fecha actual en formato PDF (UTC).
std::string fechaPdfAhora() {
    const std::time_t t = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    char b[32];
    std::strftime(b, sizeof(b), "D:%Y%m%d%H%M%SZ", &utc);
    return b;
}

bool tieneFirma(QPDF& pdf) {
    QPDFAcroFormDocumentHelper formulario(pdf);
    if (!formulario.hasAcroForm()) return false;
    for (QPDFFormFieldObjectHelper campo : formulario.getFormFields())
        if (campo.getFieldType() == "/Sig" && !campo.getValue().isNull()) return true;
    return false;
}

/// Contraseña de propietario aleatoria: nadie puede cambiar los permisos elegidos sin ella.
std::string contrasenaAleatoria() {
    static const char* const kHex = "0123456789abcdef";
    std::random_device rd;
    std::string r;
    for (int i = 0; i < 32; ++i) r += kHex[rd() % 16];
    return r;
}

template <class F>
auto conQpdf(F&& f) -> decltype(f()) {
    try {
        return f();
    } catch (const Error&) {
        throw;
    } catch (const std::exception& e) {
        throw Error("error.qpdf", e.what());
    }
}

} // namespace

Permisos permisos(const Documento& doc) {
    return conQpdf([&] {
        std::unique_ptr<QPDF> pdf = abrir(doc);
        return permisosDe(*pdf);
    });
}

Propiedades leerPropiedades(const Documento& doc) {
    return conQpdf([&] {
        std::unique_ptr<QPDF> pdf = abrir(doc);
        Propiedades p;
        QPDFObjectHandle info = pdf->getTrailer().getKey("/Info");
        p.titulo = textoInfo(info, "/Title");
        p.autor = textoInfo(info, "/Author");
        p.asunto = textoInfo(info, "/Subject");
        p.palabrasClave = textoInfo(info, "/Keywords");
        p.creador = textoInfo(info, "/Creator");
        p.productor = textoInfo(info, "/Producer");
        p.creacion = fechaLegible(textoInfo(info, "/CreationDate"));
        p.modificacion = fechaLegible(textoInfo(info, "/ModDate"));
        p.versionPdf = pdf->getPDFVersion();
        p.firmado = tieneFirma(*pdf);
        return p;
    });
}

void escribirPropiedades(Documento& doc, const std::string& titulo, const std::string& autor,
                         const std::string& asunto, const std::string& palabrasClave) {
    Documento::Bytes nuevo = conQpdf([&] {
        std::unique_ptr<QPDF> pdf = abrir(doc);
        QPDFObjectHandle trailer = pdf->getTrailer();
        QPDFObjectHandle info = trailer.getKey("/Info");
        if (!info.isDictionary()) {
            info = pdf->makeIndirectObject(QPDFObjectHandle::newDictionary());
            trailer.replaceKey("/Info", info);
        }
        const auto poner = [&](const char* clave, const std::string& texto) {
            if (texto.empty()) {
                info.removeKey(clave);
            } else {
                info.replaceKey(clave, QPDFObjectHandle::newUnicodeString(texto));
            }
        };
        poner("/Title", titulo);
        poner("/Author", autor);
        poner("/Subject", asunto);
        poner("/Keywords", palabrasClave);
        info.replaceKey("/ModDate", QPDFObjectHandle::newString(fechaPdfAhora()));
        // Los metadatos XMP repetirían los datos anteriores; algunos lectores los prefieren.
        QPDFObjectHandle raiz = pdf->getRoot();
        if (raiz.hasKey("/Metadata")) raiz.removeKey("/Metadata");
        QPDFWriter w(*pdf);
        return aMemoria(w); // conserva el cifrado del original, si lo tenía
    });
    doc.reemplazar(std::move(nuevo));
}

void guardarConContrasena(const Documento& doc, const fs::path& ruta, const std::string& contrasena,
                          bool permitirImprimir, bool permitirCopiar) {
    if (contrasena.empty()) throw Error("error.contrasena_vacia");
    const Documento::Bytes datos = conQpdf([&] {
        std::unique_ptr<QPDF> pdf = abrir(doc);
        if (!permisosDe(*pdf).puedeCambiarProteccion()) throw Error("error.permisos_autor");
        const std::string propietario = contrasenaAleatoria();
        QPDFWriter w(*pdf);
        w.setR6EncryptionParameters(contrasena.c_str(), propietario.c_str(),
                                    true,           // accesibilidad (lectores de pantalla)
                                    permitirCopiar, // copiar texto e imágenes
                                    true,           // organizar páginas
                                    true,           // anotar y rellenar formularios
                                    true,           // rellenar formularios
                                    true,           // otras modificaciones
                                    permitirImprimir ? qpdf_r3p_full : qpdf_r3p_none,
                                    true);          // cifrar también los metadatos
        return aMemoria(w);
    });
    escribirCopia(doc, ruta, datos);
}

void guardarSinContrasena(const Documento& doc, const fs::path& ruta) {
    const Documento::Bytes datos = conQpdf([&] {
        std::unique_ptr<QPDF> pdf = abrir(doc);
        const Permisos p = permisosDe(*pdf);
        if (!p.cifrado) throw Error("error.sin_contrasena");
        if (!p.puedeCambiarProteccion()) throw Error("error.permisos_autor");
        QPDFWriter w(*pdf);
        w.setPreserveEncryption(false);
        return aMemoria(w);
    });
    escribirCopia(doc, ruta, datos);
}

} // namespace ibz
