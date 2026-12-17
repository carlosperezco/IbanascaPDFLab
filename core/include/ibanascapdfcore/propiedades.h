/**
 * @file propiedades.h
 * @brief Propiedades del documento (título, autor…), permisos y contraseñas, con QPDF.
 *
 * Los permisos que el autor de un PDF fija con su contraseña de propietario
 * (no imprimir, no copiar) se respetan: el programa no los quita ni los ignora
 * si no se abrió el documento con esa contraseña.
 */
#pragma once

#include <filesystem>
#include <string>

namespace ibz {

class Documento;

/// Seguridad del documento abierto.
struct Permisos {
    bool cifrado = false;     ///< el PDF tiene contraseña o restricciones
    bool propietario = true;  ///< sin cifrar, o abierto con la contraseña del propietario
    bool imprimir = true;     ///< el autor permite imprimir
    bool copiar = true;       ///< el autor permite copiar texto e imágenes (también exportar páginas)
    bool modificar = true;    ///< el autor permite modificar

    /// true si el autor restringe algo de lo anterior.
    bool hayRestricciones() const noexcept { return !imprimir || !copiar || !modificar; }
    /// true si el usuario puede cambiar o quitar la protección (sin saltarse restricciones ajenas).
    bool puedeCambiarProteccion() const noexcept { return propietario || !hayRestricciones(); }
};

/**
 * @brief Permisos del documento abierto.
 * @throws ibz::Error("error.sin_documento"), ("error.qpdf").
 */
Permisos permisos(const Documento& doc);

/// Datos de información del documento (todo en UTF-8; vacío si no consta).
struct Propiedades {
    std::string titulo;
    std::string autor;
    std::string asunto;
    std::string palabrasClave;
    std::string creador;      ///< programa con el que se creó el original
    std::string productor;    ///< programa que generó el PDF
    std::string creacion;     ///< fecha de creación, "AAAA-MM-DD HH:MM"
    std::string modificacion; ///< fecha de modificación, "AAAA-MM-DD HH:MM"
    std::string versionPdf;   ///< "1.7"
    bool firmado = false;     ///< tiene al menos una firma digital
};

/**
 * @brief Lee las propiedades del documento abierto.
 * @throws ibz::Error("error.sin_documento"), ("error.qpdf").
 */
Propiedades leerPropiedades(const Documento& doc);

/**
 * @brief Cambia título, autor, asunto y palabras clave (se puede deshacer).
 *
 * Actualiza también la fecha de modificación. Si el PDF tenía metadatos XMP,
 * se quitan para que todos los lectores muestren los datos nuevos.
 * @throws ibz::Error("error.sin_documento"), ("error.qpdf").
 */
void escribirPropiedades(Documento& doc, const std::string& titulo, const std::string& autor,
                         const std::string& asunto, const std::string& palabrasClave);

/**
 * @brief Guarda una copia protegida con contraseña (AES de 256 bits). El documento abierto no cambia.
 *
 * @param contrasena Contraseña para abrir la copia (no vacía).
 * @param permitirImprimir, permitirCopiar Permisos de quien abra la copia con esa contraseña.
 * @throws ibz::Error("error.contrasena_vacia"), ("error.permisos_autor") si el documento
 *         tiene restricciones de otro autor; ("error.sobrescribir_original"), ("error.escribir"),
 *         ("error.qpdf").
 */
void guardarConContrasena(const Documento& doc, const std::filesystem::path& ruta, const std::string& contrasena,
                          bool permitirImprimir, bool permitirCopiar);

/**
 * @brief Guarda una copia sin contraseña ni restricciones. El documento abierto no cambia.
 * @throws ibz::Error("error.sin_contrasena") si el documento no estaba protegido;
 *         ("error.permisos_autor"), ("error.sobrescribir_original"), ("error.escribir"), ("error.qpdf").
 */
void guardarSinContrasena(const Documento& doc, const std::filesystem::path& ruta);

} // namespace ibz
