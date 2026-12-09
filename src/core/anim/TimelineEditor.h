#pragma once

#include "Animation.h"
#include "core/Layer.h"
#include "imgui.h"

#include <functional>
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

	// Capas de la composición general, como las de After Effects: una barra por capa (arrastrar = mover; los
	// extremos = recortar), con ojo y solo a la izquierda. Lo que el panel pide a ofApp sale en los campos «sale».
	struct Layers {
		std::vector<Layer>* list = nullptr;
		std::function<int(uint32_t comp)> duration;   // fotogramas de cada composición
		uint32_t selected = 0;      // capa seleccionada (entra y sale)
		uint32_t openComp = 0;      // sale: abrir esta composición (doble clic en una capa)
		uint32_t dropComp = 0;      // sale: composición soltada en el panel (desde Proyecto)...
		int dropFrame = 0;          // ...y el fotograma donde empieza
		uint32_t deleteLayer = 0;   // sale: borrar esta capa (Supr o el menú)
	};

	// Dibuja el panel dentro de la ventana actual. true si cambió el proyecto (ajustes, keyframes o capas).
	// layers: solo en la composición general.
	bool draw(Timeline& t, Animation& a, AnimHost& host, Transport& tr, Layers* layers = nullptr);
	// Ventana «Ajustes de la línea de tiempo» (Ctrl+K). Se llama cada fotograma, fuera del panel.
	// setFps: si se da, cambia los fps de todo el proyecto (en vez de solo los de esta línea de tiempo).
	bool settingsPopup(Timeline& t, Animation& a, Transport& tr, const std::function<void(int)>& setFps = nullptr);
	void openSettings() { settingsRequested = true; }

	bool busy() const { return drag != Drag::None; }
	// Editor de gráficas (como el de After Effects y el de Blender): en vez de filas de keyframes, la curva de cada
	// parámetro, con el valor en vertical y las asas de cada keyframe para darle forma. Mayús+F3, el botón
	// «Gráficas» o el menú del clic derecho sobre los keyframes.
	bool graphMode() const { return graph; }
	// Tras abrir o crear un proyecto: sin selección y con toda la duración a la vista.
	void reset();
	std::string takeMessage();

	// Cambia los fps conservando los segundos de los keyframes, la duración, el área de trabajo y el cabezal.
	static void changeFps(Timeline& t, Animation& a, int fps, int& frame);

private:
	enum class Drag { None, Scrub, WorkStart, WorkEnd, WorkBar, Keys, Box, Pan, LayerMove, LayerIn, LayerOut, GraphKeys, GraphHandle };
	enum class RowKind { Layer, Summary, Group, Track };
	struct Row {
		RowKind kind = RowKind::Track;
		uint32_t layer = 0;             // solo en las filas de capa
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
	void toggleGraph(const Animation& a);          // entra (con las curvas de lo seleccionado) o sale
	// Mueve en el valor los keyframes seleccionados (tras moveSelection): channel en los colores, todo en los números.
	void shiftValues(Animation& a, float delta, int channel, const AnimHost& host);
	// Asa arrastrada en el Editor de gráficas hasta (frame, value).
	void dragHandle(Animation& a, double frame, double value, bool keepAligned);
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
	Layer dragLayer;               // la capa al empezar a moverla o recortarla

	double viewStart = 0.0;        // fotograma en el borde izquierdo
	double pxPerFrame = 0.0;       // 0 = encuadrar la próxima vez
	float scrollY = 0.0f;
	float areaX0 = 0.0f, areaX1 = 1.0f;
	std::set<std::string> collapsed; // grupos plegados
	bool settingsRequested = false;

	// Editor de gráficas.
	bool graph = false;
	std::set<std::string> graphPaths;    // curvas que se ven (vacío = todas)
	double graphLo = 0.0, graphHi = 1.0; // valor abajo y arriba (quieto mientras se arrastra)
	KeyRef graphKey;                     // asa que se arrastra: de qué keyframe...
	bool graphOut = false;               // ...qué lado (salida o entrada)...
	int graphChannel = 0;                // ...y qué canal (r, g o b en los colores)
	bool graphAligned = false;           // las dos asas de ese keyframe siguen en línea
	float dragY = 0.0f;
	std::string message;
};

}
