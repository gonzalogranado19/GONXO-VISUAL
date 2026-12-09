#pragma once

#include "core/nodes/NodeGraph.h"
#include "imgui.h"

#include <string>
#include <vector>

namespace gv {

struct ViewMap;

// Un punto del trazo, como los vértices de la Pluma de After Effects: su sitio y sus dos asas (relativas al punto,
// en coordenadas de la composición: de 0 a 1, con y hacia arriba). Suave: las asas siguen en línea al moverlas;
// esquina: cada una va por su lado.
struct PenPoint {
	glm::vec2 p { 0.5f };
	glm::vec2 in { 0.0f }, out { 0.0f };
	bool corner = false;
};

// El trazo de un nodo Recorrido pluma. Se guarda en Node::data; «Cerrado» es una opción del nodo.
struct PenPath {
	float aspect = 16.0f / 9.0f; // ancho / alto de la imagen al dibujarlo: para medir las distancias de verdad
	std::vector<PenPoint> points;
	bool closed = false;

	int segments() const;
	glm::vec2 point(int segment, float t) const;       // en la curva (Bézier entre un punto y el siguiente)
	glm::vec2 derivative(int segment, float t) const;
	// Partes el tramo por t y queda un punto nuevo ahí, sin cambiar la forma (como añadir un vértice con la Pluma).
	void split(int segment, float t);
	// Asas suaves para un punto según sus vecinos (al pasar de esquina a suave).
	void autoHandles(int index);
};

PenPath readPenPath(const Node& n);
void writePenPath(Node& n, const PenPath& path); // los puntos y el aspecto; «Cerrado» va en las opciones

// Dónde está quien recorre el trazo. progress: de 0 a 1 (cerrado: da la vuelta). uniform: misma velocidad en todo
// el trazo; si no, el mismo tiempo en cada tramo. angle: hacia dónde va, en grados (0 derecha, 90 arriba).
struct PenSample {
	glm::vec2 pos { 0.5f };
	float angle = 0.0f;
	bool valid = false; // false: el trazo no tiene puntos
};
PenSample samplePenPath(const PenPath& path, float progress, bool uniform);

// Puntos de la curva para dibujarla (perSegment por tramo).
std::vector<glm::vec2> penPathPolyline(const PenPath& path, int perSegment = 24);

// Nodos de la categoría «Animación»: Recorrido pluma ("penPath").
std::vector<NodeType> animationNodeTypes();

// El trazo del Recorrido pluma seleccionado, en el visor: se dibuja y se edita como con la Pluma de After Effects.
// Clic en vacío añade un punto al final (arrastrando, con asas: curva); clic cerca de la curva mete un punto ahí;
// arrastrar mueve puntos y asas (Alt: las asas por separado, esquina); Alt+clic en un punto: esquina / suave;
// clic en el primer punto lo cierra; X o Supr borra el punto seleccionado; Esc termina.
class PenPathEditor {
public:
	// Ratón y teclas. Se llama antes que los emisores: el trazo se queda con los clics sobre la imagen.
	// hovered: el ratón está sobre la imagen y se puede editar. Devuelve true si ha cambiado el trazo.
	bool update(Node& n, const ViewMap& map, float aspect, const ImVec2& imageMin, const ImVec2& imageSize, bool hovered);
	// Dibujo (después de los emisores, para que quede encima). marker: dónde está ahora quien lo recorre.
	void draw(const Node& n, const ViewMap& map, const ImVec2& clipMin, const ImVec2& clipMax, const PenSample& marker) const;
	bool busy() const { return drag != Drag::None; }
	bool takeExit() { const bool e = exitRequested; exitRequested = false; return e; }
	std::string takeMessage() { std::string m; m.swap(message); return m; }
	void reset() { node = 0; selected = -1; drag = Drag::None; }

private:
	enum class Drag { None, Point, In, Out, NewPoint };
	int node = 0;
	int selected = -1;
	Drag drag = Drag::None;
	PenPath start;                 // el trazo al empezar a arrastrar
	glm::vec2 startMouse { 0.0f }; // en la composición
	ImVec2 startScreen { 0.0f, 0.0f };
	bool exitRequested = false;
	std::string message;
};

}
