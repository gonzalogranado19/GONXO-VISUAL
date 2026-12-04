#pragma once

#include <filesystem>
#include <string>

namespace gv {

// Carpetas y archivos de Windows con rutas en UTF-8 (las de la interfaz), para que funcionen las tildes y la «ñ».

// Ventana de Windows para elegir una carpeta. start: carpeta en la que se abre. Devuelve "" si se cancela.
std::string chooseFolder(const std::string& title, const std::string& start);
// Abre la carpeta en el Explorador de Windows.
bool openFolder(const std::string& folder);
// Ruta de C++ a partir de texto UTF-8.
std::filesystem::path utf8Path(const std::string& s);
// Texto UTF-8 a partir de una ruta.
std::string pathUtf8(const std::filesystem::path& p);
// Crea la carpeta (y las de encima) si no existe. false si no se puede.
bool ensureFolder(const std::string& folder);

}
