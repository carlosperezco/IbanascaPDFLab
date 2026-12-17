/**
 * @file exportar.cpp
 * @brief Exportar páginas como PNG: el motor PDF dibuja la página y zlib comprime las filas.
 */
#include "ibanascapdfcore/exportar.h"

#include "ibanascapdfcore/documento.h"
#include "ibanascapdfcore/error.h"
#include "ibanascapdfcore/propiedades.h"
#include "ibanascapdfcore/rutas.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <new>
#include <string>
#include <vector>
#include <set>
#include <system_error>

namespace fs = std::filesystem;

namespace ibz {

namespace {

/// Máximo de píxeles de una página exportada (≈ A2 a 300 ppp); más memoria no compensa.
constexpr double kMaxPixeles = 80.0e6;

void escribir32(std::ofstream& f, std::uint32_t v) {
    const unsigned char b[4] = {static_cast<unsigned char>(v >> 24), static_cast<unsigned char>(v >> 16),
                                static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v)};
    f.write(reinterpret_cast<const char*>(b), 4);
}

void escribirBloque(std::ofstream& f, const char tipo[4], const unsigned char* datos, std::size_t n) {
    escribir32(f, static_cast<std::uint32_t>(n));
    f.write(tipo, 4);
    if (n) f.write(reinterpret_cast<const char*>(datos), static_cast<std::streamsize>(n));
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, reinterpret_cast<const Bytef*>(tipo), 4);
    if (n) crc = crc32(crc, datos, static_cast<uInt>(n));
    escribir32(f, static_cast<std::uint32_t>(crc));
}

/// Escribe un PNG RGB de 8 bits a partir de un búfer BGRx (el formato de Documento::renderizar).
void escribirPng(const fs::path& ruta, const unsigned char* bgrx, int ancho, int alto, int paso, int ppp) {
    const std::string nombre = utf8(ruta);
    fs::path temporal = ruta;
    temporal += ".tmp";
    std::error_code ec;
    {
        std::ofstream f(temporal, std::ios::binary | std::ios::trunc);
        if (!f) throw Error("error.escribir", nombre);
        static const unsigned char kFirma[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
        f.write(reinterpret_cast<const char*>(kFirma), 8);

        unsigned char ihdr[13];
        const std::uint32_t w = static_cast<std::uint32_t>(ancho);
        const std::uint32_t h = static_cast<std::uint32_t>(alto);
        for (int i = 0; i < 4; ++i) {
            ihdr[i] = static_cast<unsigned char>(w >> (24 - 8 * i));
            ihdr[4 + i] = static_cast<unsigned char>(h >> (24 - 8 * i));
        }
        ihdr[8] = 8;  // bits por canal
        ihdr[9] = 2;  // RGB
        ihdr[10] = 0; // deflate
        ihdr[11] = 0; // filtros estándar
        ihdr[12] = 0; // sin entrelazado
        escribirBloque(f, "IHDR", ihdr, sizeof(ihdr));

        // Resolución (píxeles por metro), para que otros programas impriman a tamaño real.
        const std::uint32_t ppm = static_cast<std::uint32_t>(std::lround(ppp / 0.0254));
        unsigned char phys[9];
        for (int i = 0; i < 4; ++i) phys[i] = phys[4 + i] = static_cast<unsigned char>(ppm >> (24 - 8 * i));
        phys[8] = 1; // metros
        escribirBloque(f, "pHYs", phys, sizeof(phys));

        z_stream z{};
        if (deflateInit(&z, Z_DEFAULT_COMPRESSION) != Z_OK) throw Error("error.escribir", nombre);
        std::vector<unsigned char> fila(1 + static_cast<std::size_t>(ancho) * 3);
        std::vector<unsigned char> salida(1 << 16);
        bool ok = true;
        for (int y = 0; y <= alto && ok; ++y) {
            const bool ultima = y == alto;
            if (!ultima) {
                const unsigned char* o = bgrx + static_cast<std::ptrdiff_t>(y) * paso;
                fila[0] = 0; // filtro «ninguno»
                for (int x = 0; x < ancho; ++x) {
                    fila[1 + 3 * x] = o[4 * x + 2];
                    fila[2 + 3 * x] = o[4 * x + 1];
                    fila[3 + 3 * x] = o[4 * x];
                }
                z.next_in = fila.data();
                z.avail_in = static_cast<uInt>(fila.size());
            }
            int r = Z_OK;
            do {
                z.next_out = salida.data();
                z.avail_out = static_cast<uInt>(salida.size());
                r = deflate(&z, ultima ? Z_FINISH : Z_NO_FLUSH);
                if (r == Z_STREAM_ERROR) {
                    ok = false;
                    break;
                }
                const std::size_t n = salida.size() - z.avail_out;
                if (n) escribirBloque(f, "IDAT", salida.data(), n);
            } while (z.avail_out == 0 || (ultima && r != Z_STREAM_END));
        }
        deflateEnd(&z);
        escribirBloque(f, "IEND", nullptr, 0);
        if (!ok || !f) {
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

std::string conCeros(int n, int total) {
    const std::size_t ancho = std::to_string(total).size();
    std::string s = std::to_string(n);
    return std::string(ancho > s.size() ? ancho - s.size() : 0, '0') + s;
}

} // namespace

std::vector<fs::path> exportarPaginasPng(const Documento& doc, const std::vector<int>& paginas, int ppp,
                                         const fs::path& carpeta, const std::string& base) {
    if (!doc.abierto()) throw Error("error.sin_documento");
    const int total = doc.paginas();
    if (paginas.empty()) throw Error("error.rangos");
    for (const int p : paginas)
        if (p < 0 || p >= total) throw Error("error.rangos");
    const Permisos per = permisos(doc);
    if (!per.copiar && !per.propietario) throw Error("error.permisos_copiar");
    ppp = std::clamp(ppp, 72, 600);

    // Una imagen por página (sin repetir), y ningún archivo existente.
    std::vector<int> unicas;
    std::set<int> vistas;
    for (const int p : paginas)
        if (vistas.insert(p).second) unicas.push_back(p);
    std::vector<fs::path> destinos;
    destinos.reserve(unicas.size());
    for (const int p : unicas) {
        destinos.push_back(carpeta / desdeUtf8(base + "-p" + conCeros(p + 1, total) + ".png"));
        std::error_code ec;
        if (fs::exists(destinos.back(), ec)) throw Error("error.existe", utf8(destinos.back()));
    }

    const double escala = ppp / 72.0;
    for (std::size_t i = 0; i < unicas.size(); ++i) {
        const TamanoPagina& t = doc.tamano(unicas[i]);
        const int ancho = std::max(1, static_cast<int>(std::lround(t.ancho * escala)));
        const int alto = std::max(1, static_cast<int>(std::lround(t.alto * escala)));
        if (static_cast<double>(ancho) * alto > kMaxPixeles)
            throw Error("error.imagen_grande", std::to_string(unicas[i] + 1));
        const int paso = ancho * 4;
        std::vector<unsigned char> bufer;
        try {
            bufer.resize(static_cast<std::size_t>(paso) * static_cast<std::size_t>(alto));
        } catch (const std::bad_alloc&) {
            throw Error("error.imagen_grande", std::to_string(unicas[i] + 1));
        }
        if (!doc.renderizar(unicas[i], 0, 0, ancho, alto, ancho, alto, bufer.data(), paso))
            throw Error("error.dibujar", std::to_string(unicas[i] + 1));
        escribirPng(destinos[i], bufer.data(), ancho, alto, paso, ppp);
    }
    return destinos;
}

} // namespace ibz
