#pragma once

// Versión de GonxoVisual. Cambiarla aquí y en CHANGELOG.md en cada publicación.
namespace gv {
constexpr const char* kAppName = "GonxoVisual";
constexpr const char* kVersion = "0.1.0";
// Formato del archivo de proyecto (.gonxo). Subirlo cuando cambie la estructura
// y añadir la conversión del formato anterior en Project.cpp.
// 1 = v0.1 (fuentes automáticas), 2 = v0.2 (emisores en el visor),
// 3 = v0.3 (tinta luminosa, resplandor, disparos, paredes cerradas; los valores nuevos tienen defecto),
// 4 = v0.4 (editor de nodos: "graph"; sin él se crean los nodos básicos, todo conectado; y en los emisores
//     "shotCount" y "shotStart", con defecto: sin fin y desde el principio).
constexpr int kProjectFormat = 4;
}
