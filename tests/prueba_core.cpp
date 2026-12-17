/**
 * @file prueba_core.cpp
 * @brief Pruebas mínimas del núcleo (sin marco de pruebas externo).
 */
#include <ibanascapdfcore/claves.h>
#include <ibanascapdfcore/dibujo.h>
#include <ibanascapdfcore/documento.h>
#include <ibanascapdfcore/error.h>
#include <ibanascapdfcore/exportar.h>
#include <ibanascapdfcore/firma.h>
#include <ibanascapdfcore/imagen.h>
#include <ibanascapdfcore/idioma.h>
#include <ibanascapdfcore/modulo.h>
#include <ibanascapdfcore/propiedades.h>
#include <ibanascapdfcore/rangos.h>
#include <ibanascapdfcore/texto.h>

#include "../core/src/numeros.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <zlib.h>
#include <filesystem>
#include <vector>

namespace {

int fallos = 0;

void comprobar(bool ok, const char* que) {
    if (!ok) {
        std::printf("FALLO: %s\n", que);
        ++fallos;
    }
}

bool lanzaRangos(const char* t, int total) {
    try {
        ibz::analizarRangos(t, total);
    } catch (const ibz::Error& e) {
        return e.clave() == "error.rangos";
    }
    return false;
}

/// PDF mínimo de 200 × 100 pt con un cuadrado negro en (0..50, 50..100) y /Rotate @p rot.
ibz::Documento::Bytes pdfCuadrado(int rot) {
    const std::string contenido = "0 0 0 rg 0 50 50 50 re f\n";
    std::vector<std::string> objetos = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Rotate " + std::to_string(rot) +
            " /Contents 4 0 R /Resources << >> >>",
        "<< /Length " + std::to_string(contenido.size()) + " >>\nstream\n" + contenido + "endstream"};
    std::string pdf = "%PDF-1.4\n";
    std::vector<std::size_t> pos;
    for (std::size_t i = 0; i < objetos.size(); ++i) {
        pos.push_back(pdf.size());
        pdf += std::to_string(i + 1) + " 0 obj\n" + objetos[i] + "\nendobj\n";
    }
    const std::size_t xref = pdf.size();
    pdf += "xref\n0 " + std::to_string(objetos.size() + 1) + "\n0000000000 65535 f \n";
    for (std::size_t p : pos) {
        char linea[24];
        std::snprintf(linea, sizeof(linea), "%010zu 00000 n \n", p);
        pdf += linea;
    }
    pdf += "trailer\n<< /Size " + std::to_string(objetos.size() + 1) + " /Root 1 0 R >>\nstartxref\n" +
           std::to_string(xref) + "\n%%EOF\n";
    return ibz::Documento::Bytes(pdf.begin(), pdf.end());
}

/// Dibuja la página y comprueba, píxel a píxel en una rejilla, que lo negro está justo
/// donde dispositivoAPagina() dice que cae el cuadrado (vale para cualquier motor).
void probarMotor(int rot) {
    const std::string que = "motor PDF, /Rotate " + std::to_string(rot) + ": ";
    ibz::Documento d;
    try {
        d.abrirMemoria(pdfCuadrado(rot), "cuadrado.pdf");
    } catch (const ibz::Error& e) {
        comprobar(false, (que + "abrir (" + e.clave() + ")").c_str());
        return;
    }
    comprobar(d.paginas() == 1, (que + "páginas").c_str());
    const bool girada = rot % 180 != 0;
    const ibz::TamanoPagina t = d.tamano(0);
    comprobar(std::fabs(t.ancho - (girada ? 100.f : 200.f)) < 0.5f && std::fabs(t.alto - (girada ? 200.f : 100.f)) < 0.5f,
              (que + "tamaño con rotación").c_str());

    // Página completa a 2 px/pt, dibujada desplazada para probar también los recortes.
    const int ancho = static_cast<int>(t.ancho * 2), alto = static_cast<int>(t.alto * 2);
    const int bx = ancho - 40, by = alto - 30, dx = -30, dy = -20; // búfer más pequeño que la página
    std::vector<unsigned char> buf(static_cast<std::size_t>(bx) * by * 4, 0);
    comprobar(d.renderizar(0, dx, dy, ancho, alto, bx, by, buf.data(), bx * 4), (que + "renderizar").c_str());

    int malos = 0, negros = 0;
    for (int y = 2; y < by; y += 7)
        for (int x = 2; x < bx; x += 7) {
            double px = 0, py = 0;
            if (!d.dispositivoAPagina(0, ancho, alto, x - dx, y - dy, px, py)) {
                ++malos;
                continue;
            }
            const bool dentro = px > 2 && px < 48 && py > 52 && py < 98;
            const bool fuera = px < -2 || px > 52 || py < 48 || py > 102;
            const unsigned char* c = &buf[(static_cast<std::size_t>(y) * bx + x) * 4];
            const bool oscuro = c[0] < 60 && c[1] < 60 && c[2] < 60;
            const bool blanco = c[0] > 200 && c[1] > 200 && c[2] > 200;
            if (dentro) {
                ++negros;
                if (!oscuro) ++malos;
            } else if (fuera && !blanco) {
                ++malos;
            }
        }
    comprobar(negros > 20 && malos == 0, (que + "dibujo coherente con las coordenadas").c_str());

    // Esquina superior izquierda de la pantalla = esquina que corresponde según la rotación.
    double px = -1, py = -1;
    d.dispositivoAPagina(0, ancho, alto, 0, 0, px, py);
    const double ex = (rot == 180 || rot == 270) ? 200 : 0;
    const double ey = (rot == 0 || rot == 270) ? 100 : 0;
    comprobar(std::fabs(px - ex) < 1 && std::fabs(py - ey) < 1, (que + "esquina superior izquierda").c_str());

    // Contraseña: un PDF sin cifrar se abre aunque se dé una; los bytes no válidos dan error.formato.
    bool formato = false;
    try {
        ibz::Documento malo;
        malo.abrirMemoria(ibz::Documento::Bytes{'n', 'o', ' ', 'p', 'd', 'f'}, "x.pdf");
    } catch (const ibz::Error& e) {
        formato = e.clave() == "error.formato" || e.clave() == "error.leer";
    }
    comprobar(formato, (que + "error con datos no PDF").c_str());
}

/// Clave del ibz::Error que lanza @p f, o vacío si no lanza.
template <class F>
std::string claveError(F&& f) {
    try {
        f();
    } catch (const ibz::Error& e) {
        return e.clave();
    }
    return {};
}

/// Propiedades, contraseñas y exportar a PNG (QPDF, zlib y el motor PDF).
void probarPropiedadesYSeguridad() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("ibz_prueba_" + std::to_string(std::time(nullptr)));
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    ibz::Documento d;
    d.abrirMemoria(pdfCuadrado(0), "cuadrado.pdf");
    comprobar(!ibz::permisos(d).cifrado && ibz::permisos(d).propietario, "permisos: PDF sin cifrar");

    // Propiedades (UTF-8) y deshacer.
    ibz::escribirPropiedades(d, "T\xC3\xADtulo (prueba)", "Autora \xC3\xB1", "", "pdf, prueba");
    ibz::Propiedades p = ibz::leerPropiedades(d);
    comprobar(p.titulo == "T\xC3\xADtulo (prueba)" && p.autor == "Autora \xC3\xB1" && p.asunto.empty() &&
                  p.palabrasClave == "pdf, prueba",
              "propiedades: escribir y leer");
    comprobar(p.modificacion.size() == 16 && !p.firmado && !p.versionPdf.empty(), "propiedades: fecha y versión");
    comprobar(d.paginas() == 1 && d.puedeDeshacer(), "propiedades: se puede deshacer");
    d.deshacer();
    comprobar(ibz::leerPropiedades(d).titulo.empty(), "propiedades: deshacer");

    // Copia con contraseña, sin imprimir.
    const fs::path protegido = dir / "protegido.pdf";
    comprobar(claveError([&] { ibz::guardarConContrasena(d, protegido, "", true, true); }) == "error.contrasena_vacia",
              "contraseña vacía");
    ibz::guardarConContrasena(d, protegido, "s3cr3to", false, true);
    ibz::Documento c;
    comprobar(claveError([&] { c.abrir(protegido); }) == "error.contrasena", "copia protegida pide contraseña");
    c.abrir(protegido, "s3cr3to");
    ibz::Permisos pc = ibz::permisos(c);
    comprobar(pc.cifrado && !pc.propietario && !pc.imprimir && pc.copiar && !pc.puedeCambiarProteccion(),
              "permisos de la copia protegida");
    comprobar(claveError([&] { ibz::guardarSinContrasena(c, dir / "libre.pdf"); }) == "error.permisos_autor",
              "no se quitan restricciones ajenas");
    comprobar(!fs::exists(dir / "libre.pdf"), "nada escrito si se rechaza");

    // Sin restricciones: con la contraseña de apertura se puede quitar.
    const fs::path abierto = dir / "abierto.pdf";
    ibz::guardarConContrasena(d, abierto, "clave", true, true);
    ibz::Documento a;
    a.abrir(abierto, "clave");
    ibz::guardarSinContrasena(a, dir / "libre.pdf");
    ibz::Documento l;
    l.abrir(dir / "libre.pdf");
    comprobar(!ibz::permisos(l).cifrado && l.paginas() == 1, "copia sin contraseña");
    comprobar(claveError([&] { ibz::guardarSinContrasena(l, dir / "otra.pdf"); }) == "error.sin_contrasena",
              "quitar contraseña a un PDF sin contraseña");
    comprobar(claveError([&] { ibz::guardarSinContrasena(a, abierto); }) == "error.sobrescribir_original",
              "no se sobrescribe el original");

    // Exportar a PNG: tamaño a 144 ppp y cuadrado negro arriba a la izquierda.
    const auto creados = ibz::exportarPaginasPng(d, {0}, 144, dir, "pag");
    comprobar(creados.size() == 1 && creados[0].filename() == "pag-p1.png", "exportar: nombre del archivo");
    try {
        const ibz::ImagenRaster img = ibz::leerPng(creados.at(0));
        const auto px = [&](int x, int y) { return img.color[(static_cast<std::size_t>(y) * img.ancho + x) * 3]; };
        comprobar(img.ancho == 400 && img.alto == 200 && img.canales == 3, "exportar: tamaño a 144 ppp");
        comprobar(px(40, 40) < 60 && px(300, 150) > 200, "exportar: contenido de la página");
    } catch (const ibz::Error& e) {
        comprobar(false, ("exportar: leer PNG (" + e.clave() + ")").c_str());
    }
    comprobar(claveError([&] { ibz::exportarPaginasPng(d, {0}, 144, dir, "pag"); }) == "error.existe",
              "exportar: no se sobrescribe");
    ibz::Documento sinCopia;
    ibz::guardarConContrasena(d, dir / "sincopia.pdf", "x", true, false);
    sinCopia.abrir(dir / "sincopia.pdf", "x");
    comprobar(claveError([&] { ibz::exportarPaginasPng(sinCopia, {0}, 96, dir, "nc"); }) == "error.permisos_copiar",
              "exportar respeta el permiso de copiar");

    fs::remove_all(dir, ec);
}

} // namespace

int main() {
    ibz::iniciarPdf();
    for (int rot : {0, 90, 180, 270}) probarMotor(rot);
    try {
        probarPropiedadesYSeguridad();
    } catch (const ibz::Error& e) {
        comprobar(false, ("propiedades y seguridad: " + e.clave() + " " + e.detalle()).c_str());
    }

    using V = std::vector<int>;
    comprobar(ibz::analizarRangos("1-3,5", 10) == V{0, 1, 2, 4}, "rangos simples");
    comprobar(ibz::analizarRangos(" 8- ", 10) == V{7, 8, 9}, "rango abierto al final");
    comprobar(ibz::analizarRangos("-2", 10) == V{0, 1}, "rango abierto al principio");
    comprobar(ibz::analizarRangos("3-1", 10) == V{2, 1, 0}, "rango inverso");
    comprobar(ibz::analizarGrupos("1-2,3-4", 4).size() == 2, "grupos");
    comprobar(lanzaRangos("0", 5), "página 0");
    comprobar(lanzaRangos("6", 5), "página fuera de rango");
    comprobar(lanzaRangos("1,,2", 5), "elemento vacío");
    comprobar(lanzaRangos("a-b", 5), "texto no numérico");
    comprobar(lanzaRangos("-", 5), "solo guion");

    comprobar(ibz::formato("Página {1} de {2}", {"3", "9"}) == "Página 3 de 9", "formato");
    comprobar(ibz::formato("{3}", {"a"}) == "{3}", "formato sin argumento");

    const auto ruta = std::filesystem::temp_directory_path() / "ibz_prueba_claves.conf";
    ibz::Claves a;
    a.poner("uno", "línea 1\nlínea 2");
    a.poner("dos", "7");
    comprobar(a.guardar(ruta), "guardar claves");
    ibz::Claves b;
    comprobar(b.cargar(ruta), "cargar claves");
    comprobar(b.obtener("uno") == "línea 1\nlínea 2", "escapes");
    comprobar(b.obtenerEntero("dos", 0) == 7, "entero");
    comprobar(b.obtenerEntero("uno", -1) == -1, "entero no válido");
    std::error_code ec;
    std::filesystem::remove(ruta, ec);

    // Texto: UTF-8 → WinAnsi (cp1252) y números con punto decimal.
    comprobar(ibz::aWinAnsi("Año €5 – “ok”") == std::string("A\xF1o \x80" "5 \x96 \x93ok\x94"), "WinAnsi");
    comprobar(ibz::aWinAnsi("日本") == "??", "fuera de WinAnsi");
    comprobar(ibz::aWinAnsi(std::string("\xC3", 1)) == "?", "UTF-8 cortado");
    comprobar(ibz::numeroPdf(12.0) == "12", "numero entero");
    comprobar(ibz::numeroPdf(-0.5) == "-0.5", "numero negativo");
    comprobar(ibz::numeroPdf(1.23456) == "1.235", "numero redondeado");
    comprobar(ibz::numeroPdf(-0.0001) == "0", "menos cero");
    {
        double r = 0;
        comprobar(ibz::interno::leerReal("2.5", r) && r == 2.5, "leer real");
        comprobar(ibz::interno::leerReal("-0.125", r) && r == -0.125, "leer negativo");
        comprobar(ibz::interno::leerReal("1e3", r) && r == 1000.0, "leer exponente");
        comprobar(ibz::interno::leerReal(".5", r) && r == 0.5, "leer sin entero");
        comprobar(ibz::interno::leerReal("595.276", r) && std::fabs(r - 595.276) < 1e-12, "leer decimales");
        comprobar(!ibz::interno::leerReal("", r) && !ibz::interno::leerReal("2,5", r) &&
                  !ibz::interno::leerReal(" 2", r) && !ibz::interno::leerReal("abc", r) &&
                  !ibz::interno::leerReal("1e", r) && !ibz::interno::leerReal("1e999", r),
                  "rechazar no numeros");
        comprobar(ibz::interno::escribirReal(2.25, 1) == "2.3" || ibz::interno::escribirReal(2.25, 1) == "2.2",
                  "escribir redondeo");
        comprobar(ibz::interno::escribirReal(-3.0, 1) == "-3", "escribir entero");
        comprobar(ibz::interno::escribirReal(0.05, 3) == "0.05", "escribir ceros");
    }
    ibz::Valores v{{"x", "12.5"}, {"mal", "1,5"}};
    comprobar(ibz::valorReal(v, "x", 0) == 12.5, "valorReal");
    comprobar(ibz::valorReal(v, "mal", -1) == -1, "valorReal con coma");
    double rojo = 0, verde = 0, azul = 0;
    ibz::colorRgb("#ff8000", rojo, verde, azul);
    comprobar(rojo == 1.0 && verde > 0.5 && verde < 0.51 && azul == 0.0, "colorRgb");

    // PNG mínimo: 2×1 RGBA (rojo opaco, azul medio transparente) con filtro Sub.
    {
        const auto be = [](std::uint32_t v) {
            return std::string{char(v >> 24), char(v >> 16), char(v >> 8), char(v)};
        };
        const auto trozo = [&](const std::string& tipo, const std::string& d) {
            const std::string td = tipo + d;
            return be(static_cast<std::uint32_t>(d.size())) + td +
                   be(static_cast<std::uint32_t>(crc32(0, reinterpret_cast<const Bytef*>(td.data()), static_cast<uInt>(td.size()))));
        };
        // Fila con filtro 1 (Sub): el segundo píxel se guarda como diferencia con el primero.
        const unsigned char fila[] = {1, 255, 0, 0, 255, static_cast<unsigned char>(0 - 255), 0, 255, static_cast<unsigned char>(128 - 255)};
        unsigned char comp[64];
        uLongf largo = sizeof(comp);
        compress(comp, &largo, fila, sizeof(fila));
        const std::string ihdr = be(2) + be(1) + std::string{8, 6, 0, 0, 0};
        const std::string png = std::string("\x89PNG\r\n\x1a\n", 8) + trozo("IHDR", ihdr) +
                                trozo("IDAT", std::string(reinterpret_cast<char*>(comp), largo)) + trozo("IEND", "");
        const ibz::ImagenRaster img = ibz::leerPng(std::string_view(png));
        comprobar(img.ancho == 2 && img.alto == 1 && img.canales == 3, "PNG cabecera");
        comprobar(img.color == std::vector<std::uint8_t>{255, 0, 0, 0, 0, 255}, "PNG color (filtro Sub)");
        comprobar(img.alfa == std::vector<std::uint8_t>{255, 128}, "PNG alfa");
        bool error = false;
        try { ibz::leerPng(std::string_view("no es png")); } catch (const ibz::Error&) { error = true; }
        comprobar(error, "PNG no válido");
    }

    // Firma CMS sobre un PDF mínimo con el relleno de /ByteRange y /Contents.
    {
        const std::string p12 = (std::filesystem::path(IBZ_DATOS_PRUEBA) / "firma_prueba.p12").string();
        const std::unique_ptr<ibz::Firmante> firmante = ibz::crearFirmante(p12, "prueba");
        const ibz::Firmante& f = *firmante;
        const ibz::InfoCertificado info = ibz::leerCertificado(f.certificados().front());
        comprobar(info.nombre == "Firmante de Prueba Ñandú", "nombre del firmante (UTF-8)");
        comprobar(info.algoritmo == ibz::AlgoritmoClave::Rsa, "clave RSA");
        comprobar(info.desde < std::time(nullptr) && info.hasta > std::time(nullptr), "vigencia del certificado");
        const std::string cab = "%PDF-1.7\n1 0 obj << /ByteRange [ 9999999999 9999999999 9999999999 9999999999 ] /Contents <";
        const std::string pie = "> /Type /Sig >> endobj\ntrailer << >>\n%%EOF\n";
        std::string texto = cab + std::string(2 * ibz::kBytesFirma, '0') + pie;
        std::vector<unsigned char> pdf(texto.begin(), texto.end());
        ibz::completarFirma(pdf, f);
        const std::string r(pdf.begin(), pdf.end());
        const std::size_t a = cab.size() - 1;
        const std::size_t b = a + 2 + 2 * ibz::kBytesFirma;
        const std::string rango = "[ 0 " + std::to_string(a) + " " + std::to_string(b) + " " + std::to_string(r.size() - b);
        comprobar(r.find(rango) != std::string::npos, "ByteRange calculado");
        comprobar(r.compare(a + 1, 4, "3082") == 0, "Contents con CMS (SEQUENCE DER)");
        comprobar(r.size() == texto.size(), "tamaño del PDF sin cambios");
        bool error = false;
        try { ibz::crearFirmante(p12, "otra"); }
        catch (const ibz::Error& e) { error = e.clave() == "error.contrasena_certificado"; }
        comprobar(error, "contraseña incorrecta");
    }

    // Firma dibujada: formato de texto y trazado vectorial.
    {
        const ibz::Dibujo d = ibz::leerDibujo("ibzd1;400,160,3;10,20,30,40,50,20;100.5,80");
        comprobar(d.ancho == 400 && d.alto == 160 && d.grosor == 3 && d.trazos.size() == 2, "dibujo leído");
        comprobar(d.trazos[0].size() == 3 && d.trazos[1].size() == 1, "puntos de cada trazo");
        comprobar(ibz::leerDibujo(ibz::escribirDibujo(d)).trazos == d.trazos, "dibujo escrito y releído");
        comprobar(ibz::leerDibujo("").vacio(), "dibujo vacío");
        // Contorno: x 10..100.5, y 20..80, más medio grosor (1.5) de margen.
        const double prop = ibz::proporcionDibujo(d);
        comprobar(std::abs(prop - 63.0 / 93.5) < 1e-6, "proporción del dibujo");
        const std::string cs = ibz::contenidoDibujo(d, 93.5, 0, 0, 1);
        comprobar(cs.find(" c\n") != std::string::npos && cs.find("1 J 1 j") != std::string::npos, "curvas y extremos redondos");
        comprobar(cs.find("3 w") != std::string::npos, "grosor a escala 1:1");
        bool error = false;
        try { ibz::leerDibujo("ibzd1;400,160,3;10,20,30"); } catch (const ibz::Error& e) { error = e.clave() == "error.dibujo"; }
        comprobar(error, "dibujo mal formado");
    }

    // Visibilidad condicionada de los parámetros.
    {
        ibz::Parametro p;
        p.visibleSi = "aspecto=texto|dibujo";
        auto con = [](std::string v) { return [v](const std::string&) { return v; }; };
        comprobar(ibz::parametroVisible(p, con("dibujo")) && !ibz::parametroVisible(p, con("invisible")), "visibleSi");
    }

    ibz::cerrarPdf();
    if (fallos == 0) std::printf("Todas las pruebas correctas\n");
    return fallos == 0 ? 0 : 1;
}
