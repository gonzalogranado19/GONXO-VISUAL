#pragma once

#include "Animation.h"
#include "imgui.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

namespace gv {

// Panel «Línea de tiempo», como la de After Effects y el Dope Sheet de Blender: cabecera con los botones de
// reproducción, regla con el cabezal azul, área de trabajo y una fila por parámetro animado con sus keyframes.
class TimelineEditor {
public:
	// Lo que el panel mueve fuera del proyecto.
	struct Transport {
		int frame = 0;            // fotograma actual (cabezal)
		bool playing = false;
		bool calculating = false; // la simulación aún no ha llegado a este fotograma
	};

	// Dibuja el panel dentro de la ventana actual. true si cambió el proyecto (ajustes o keyframes).
	bool draw(Timeline& t, Animation& a, AnimHost& host, Transport& tr);
	// Ventana «Ajustes de la línea de tiempo» (Ctrl+K). Se llama cada fotograma, fuera del panel.
	bool settingsPopup(Timeline& t, Animation& a, Transport& tr);
	void openSettings() { settingsRequested = true; }

	bool busy() const { return drag != Drag::None; }
	// Tras abrir o crear un proyecto: sin selección y con toda la duración a la vista.
	void reset();
	std::string takeMessage();

	// Cambia los fps conservando los segundos de los keyframes, la duración, el área de trabajo y el cabezal.
	static void changeFps(Timeline& t, Animation& a, int fps, int& frame);

private:
	enum class Drag { None, Scrub, WorkStart, WorkEnd, WorkBar, Keys, Box, Pan };
	enum class RowKind { Summary, Group, Track };
	struct Row {
		RowKind kind = RowKind::Track;
		std::string group;              // "fluid", "emitter.3"
		std::string path;               // solo en las pistas
		std::string label;
		std::vector<std::string> paths; // las pistas que resume la fila
	};
	using KeyRef = std::pair<std::string, int>; // ruta y fotograma

	std::vector<Row> buildRows(const Animation& a, const AnimHost& host) const;
	std::vector<KeyRef> keysAt(const Animation& a, const Row& r, int frame) const;
	std::vector<int> rowFrames(const Animation& a, const Row& r) const;
	float frameToX(double f) const { return float(areaX0 + (f - viewStart) * pxPerFrame); }
	double xToFrame(float x) const { return viewStart + (x - areaX0) / pxPerFrame; }
	void fit(const Timeline& t);
	void moveSelection(Animation& a, int delta);
	bool setInterpolation(Animation& a, int mode); // 0 lineal, 1 suavizado, 2 entrada, 3 salida, 4 mantener
	bool deleteSelection(Animation& a);
	void selectAll(const Animation& a);
	void header(Timeline& t, Animation& a, Transport& tr, bool& changed);

	Drag drag = Drag::None;
	std::set<KeyRef> selection;
	std::set<KeyRef> dragSelection;
	Animation dragAnim;            // keyframes al empezar a arrastrar
	int dragDelta = 0;
	bool dragMoved = false;
	float dragX = 0.0f;
	ImVec2 boxStart { 0.0f, 0.0f };
	int workDragStart = 0, workDragEnd = 0;

	double viewStart = 0.0;        // fotograma en el borde izquierdo
	double pxPerFrame = 0.0;       // 0 = encuadrar la próxima vez
	float scrollY = 0.0f;
	float areaX0 = 0.0f, areaX1 = 1.0f;
	std::set<std::string> collapsed; // grupos plegados
	bool settingsRequested = false;
	std::string message;
};

}
