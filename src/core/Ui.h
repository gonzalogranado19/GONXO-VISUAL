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

// Ángulos con vueltas, como la Rotación de After Effects: no se quedan en 0..360°, así que de 90° a 450° hay una
// vuelta entera en el mismo sentido. 450° se escribe «1x +90°» (vueltas y grados); -90°, «0x -90°».
std::string angleText(float degrees);
// Ángulo que apunta como "degrees" y está a menos de media vuelta de "from": al girar arrastrando (la flecha del
// emisor, el dial) las vueltas se van sumando sin saltar.
float nearestAngle(float degrees, float from);
// Lo que se guarda de un ángulo: con sus vueltas (hasta 1000; más allá se descuentan, se ve igual).
float limitAngle(float degrees);
// Dos casillas, vueltas («1x») y grados («+90°»), como After Effects, con el nombre a la derecha.
bool angleTurnsInput(const char* label, float& degrees);

}
