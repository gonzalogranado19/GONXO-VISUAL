#pragma once

#include "Animation.h"
#include "imgui.h"

#include <string>
#include <vector>

namespace gv {

// Rombos de keyframe del panel Propiedades, como el punto que Blender pone junto a cada propiedad:
//   punto        = sin animar
//   rombo hueco  = animado (tiene keyframes en otros fotogramas)
//   rombo lleno  = keyframe en este fotograma
// Clic: añade o quita el keyframe. Con el ratón encima de la fila: I añade, Alt+I quita, Mayús+Alt+I borra
// la animación. Clic derecho: menú. El control se tiñe de verde (animado) o amarillo (keyframe aquí).
struct AnimUiState {
	Animation* anim = nullptr;
	AnimHost* host = nullptr;
	int frame = 0;
	bool changed = false;     // se añadió o quitó algún keyframe desde un rombo
	std::string message;      // para el panel Información
};

// Al empezar cada fotograma de la interfaz. anim = nullptr: sin rombos (solo el hueco).
void animUiFrame(Animation* anim, AnimHost* host, int frame);
AnimUiState& animUi();

// Hueco a la izquierda de los controles donde va el rombo. Los paneles con rombos se sangran con esto.
float animGutter();

// Antes del control: dibuja el rombo en el hueco y tiñe el control. paths: lo que anima (la posición de un
// emisor son dos: X e Y). height: alto de la fila (0 = una casilla normal).
void animBegin(const std::vector<std::string>& paths, float height = 0.0f);
void animBegin(const std::string& path, float height = 0.0f);
// Después del control.
void animEnd();

// Colores de Blender para lo animado.
ImVec4 animatedColor();
ImVec4 keyedColor();

// Forma de un keyframe: cada mitad (entrada a la izquierda, salida a la derecha) es rombo (lineal), redonda
// (suavizado) o cuadrada (mantener), como en After Effects.
void drawKeyShape(ImDrawList* dl, ImVec2 c, float r, bool easeIn, bool easeOut, bool hold, ImU32 fill, ImU32 outline);

}
