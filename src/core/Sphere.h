#pragma once

#include "ofMain.h"

#include <string>
#include <vector>

namespace gv {

// Cómo se pone la composición (una imagen plana) en una esfera para la Salida equirectangular (formato 9).
// La imagen equirectangular es la esfera desenrollada: el ancho es la vuelta entera (360°) y el alto, de polo a
// polo (180°). Es lo que piden las pantallas esféricas, los vídeos 360° y los servidores de vídeo de esferas.
struct SphereSettings {
	// Los números se guardan en el proyecto: no cambiarlos.
	enum Shape { Wrap = 0, Plane = 1, Dome = 2 };
	int shape = Wrap;          // Envolver 360°, Plano en la esfera o Domo
	float turn = 0.0f;         // Giro: hacia dónde mira el centro de la imagen, en grados alrededor de la esfera
	float latitude = 0.0f;     // Envolver y Plano: altura del centro (-90 polo sur, 0 ecuador, 90 polo norte)
	float height = 180.0f;     // Envolver: grados de alto que cubre (180 = de polo a polo)
	float width = 90.0f;       // Plano: ancho en grados (el alto sale de la proporción de la composición)
	float roll = 0.0f;         // Plano: rotación sobre sí mismo, en grados
	float tilt = 0.0f;         // Domo: inclinación (0 = el centro arriba, en el polo norte; 90 = mirando al frente)
	float aperture = 180.0f;   // Domo: apertura (180 = media esfera, 360 = la esfera entera)
	int resolution = 2;        // tamaño de la imagen equirectangular (sphereResolutions)
};

const std::vector<std::string>& sphereShapeNames();     // «Envolver 360°», «Plano en la esfera», «Domo»
const char* sphereShapeHelp();
const std::vector<glm::ivec2>& sphereResolutions();     // 2048 x 1024 ... 8192 x 4096
std::vector<std::string> sphereResolutionNames();
glm::ivec2 sphereSize(int resolution);
void clampSphere(SphereSettings& s);

// Direcciones en la esfera: x a la derecha, y arriba, z al frente (el centro de la imagen equirectangular). Vista
// desde fuera, como un globo terráqueo: la longitud crece hacia la derecha.
// uv de la imagen equirectangular: u de 0 a 1 de izquierda a derecha, v de 0 a 1 de abajo arriba.
glm::vec3 equirectToDir(const glm::vec2& uv);
glm::vec2 dirToEquirect(const glm::vec3& d);

// Marco de la imagen en la esfera (columnas: derecha, arriba y centro de la imagen) para Plano y Domo.
glm::mat3 sphereFrame(const SphereSettings& s);
// Radio del círculo del Domo dentro de la composición, en altos de imagen (0,5 = toca arriba y abajo).
float domeRadius(float aspect);

// Punto de la composición plana (0..1, y hacia arriba) que se ve en la dirección d. false si ahí no llega la imagen.
bool sphereToFlat(const SphereSettings& s, float aspect, const glm::vec3& d, glm::vec2& flat);
// Dirección de un punto de la composición. false si ese punto no sale en la esfera (fuera del Domo, más allá de
// un polo); d es igualmente la más cercana.
bool flatToSphere(const SphereSettings& s, float aspect, const glm::vec2& flat, glm::vec3& d);

}
