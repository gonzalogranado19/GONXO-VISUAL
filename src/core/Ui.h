#pragma once

#include "ofMain.h"
#include "imgui.h"

namespace gv {

// Ayudas de interfaz compartidas por todos los paneles.

// (?) al lado del último control, con la explicación al pasar el ratón (como los tooltips de Blender).
void help(const char* text);
// Explicación al pasar el ratón por el último control.
void tooltip(const char* text);
bool colorEdit(const char* label, ofFloatColor& c);

// Parámetro que mueve un nodo: se ve morado, con el valor de cada momento, y no se edita a mano
// (como un driver de Blender). El control va entre beginDriven() y endDriven().
void beginDriven();
void endDriven();
// Color morado de los parámetros movidos por un nodo.
ImVec4 drivenColor();

}
