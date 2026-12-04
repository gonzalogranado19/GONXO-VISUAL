#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gv {

// Modos de fusión, como en After Effects y el nodo Mix de Blender. Los números se guardan en el proyecto.
enum BlendMode { BlendNormal = 0, BlendAdd = 1, BlendScreen = 2, BlendMultiply = 3, BlendLighten = 4 };
const std::vector<std::string>& blendModeNames();   // «Normal», «Añadir», «Pantalla», «Multiplicar», «Aclarar»
const char* blendModeHelp();                        // explicación para el (?)

// Una capa de la composición general: una composición de nodos colocada en el tiempo, como una precomposición en
// After Effects. Los fotogramas son los de la composición general.
struct Layer {
	uint32_t id = 1;
	uint32_t comp = 1;        // composición que enseña
	std::string name;         // vacío = el nombre de la composición
	int start = 0;            // fotograma donde cae el fotograma 0 de su composición
	int in = 0, out = 0;      // primer y último fotograma que se ven (recorte), incluidos
	float opacity = 1.0f;     // 0..1 (se anima: "layer.<id>.opacity")
	int blend = BlendNormal;
	bool visible = true;      // ojo
	bool solo = false;

	bool covers(int frame) const { return frame >= in && frame <= out; }
};

}
