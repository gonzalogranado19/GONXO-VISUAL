#pragma once

#include "FluidSim.h"
#include "imgui.h"

#include <functional>
#include <string>
#include <vector>

namespace gv {

struct CompDrive;

// Dial para elegir un ángulo en grados (0 = derecha, 90 = arriba), con su casilla numérica al lado.
// Arrastrar el dial gira el ángulo; Ctrl lo ajusta en pasos de 15°. helpText: texto de la ayuda (?).
bool angleDial(const char* label, float& degrees, const char* helpText = nullptr);

// Edición de emisores al estilo Blender: gizmos y atajos en el visor, lista y propiedades en el panel.
// No guarda estados para deshacer: avisa de los cambios y ofApp guarda el estado al soltar el ratón.
class EmitterEditor {
public:
	// Dibuja los gizmos encima de la imagen del visor y atiende ratón y atajos.
	// imageMin/imageSize: rectángulo de la imagen en pantalla. hovered: el ratón está sobre el panel Visor.
	// Devuelve true si ha cambiado algún emisor.
	bool viewer(std::vector<Emitter>& list, const ImVec2& imageMin, const ImVec2& imageSize, bool hovered, bool showOverlays);
	// Lista de emisores (como el Outliner) y propiedades del seleccionado. aspect = ancho / alto de la salida.
	bool panel(std::vector<Emitter>& list, float aspect);
	// Opciones del menú «Añadir». pos: dónde se crea, en coordenadas del visor (0..1).
	bool addMenuItems(std::vector<Emitter>& list, glm::vec2 pos, float aspect);

	// mode: tipo (Emitter::Mode); shape: forma (Emitter::Type). Con los valores pensados para ese tipo.
	// angle: dirección de salida de Gotas y Chorro continuo (la gravedad del Fluido al que van).
	bool add(std::vector<Emitter>& list, int mode, int shape, glm::vec2 pos, float aspect, float angle);
	// Dirección de los emisores que se añaden desde los menús (la gravedad del Fluido que se edita).
	void setDefaultAngle(float angle) { defaultAngle = angle; }
	// Control que se enseña en las propiedades del emisor, después de «Tipo»: a qué Fluido va. true si cambió algo.
	std::function<bool(Emitter&)> fluidPicker;
	// Texto que se añade al nombre en la lista (el Fluido al que va, si hay varios).
	std::function<std::string(const Emitter&)> listNote;
	bool duplicateSelected(std::vector<Emitter>& list);
	bool deleteSelected(std::vector<Emitter>& list);
	bool hideSelected(std::vector<Emitter>& list);
	bool revealAll(std::vector<Emitter>& list);
	bool hasSelection(const std::vector<Emitter>& list) const { return selected >= 0 && selected < int(list.size()); }
	uint32_t selectedSeed(const std::vector<Emitter>& list) const { return hasSelection(list) ? list[selected].seed : 0; }

	// Por semilla (desde el editor de nodos).
	void select(const std::vector<Emitter>& list, uint32_t seed);
	bool remove(std::vector<Emitter>& list, uint32_t seed);
	uint32_t duplicate(std::vector<Emitter>& list, uint32_t seed); // devuelve la semilla de la copia (0 si no existe)
	// Un emisor copiado (de esta composición o de otra). Conserva su semilla y su nombre si están libres, para que
	// salga igual que donde se copió. Devuelve su semilla.
	uint32_t paste(std::vector<Emitter>& list, Emitter e);

	// Resultado de los nodos en este fotograma: los gizmos se dibujan donde está cada emisor ahora y los
	// parámetros movidos por un cable se ven en morado. nullptr = sin nodos.
	void setDrive(const CompDrive* d) { drive = d; }

	// true mientras se arrastra algo o se mueve con G: el deshacer espera a que termine.
	bool busy() const { return grabbing || drag != Drag::None; }
	// Tras abrir, deshacer o crear un proyecto: la selección y las ediciones en curso dejan de valer.
	void reset(const std::vector<Emitter>& list);

private:
	const Emitter& shown(const Emitter& e) const;   // el emisor como está ahora (movido por los nodos)
	bool connected(const Emitter& e) const;         // conectado a algún nodo Fluido
	bool driven(const Emitter& e, const char* key) const;

	enum class Drag { None, Body, HandleA, HandleB, Arrow };
	struct Hit {
		int index = -1;
		Drag part = Drag::None;
	};

	Hit hitTest(const std::vector<Emitter>& list, const glm::vec2& mouse) const;
	glm::vec2 toScreen(const glm::vec2& n) const;
	glm::vec2 toNorm(const glm::vec2& s) const;
	glm::vec2 center(const Emitter& e) const;
	float dropRadius(const Emitter& e) const;
	float arrowBase(const Emitter& e) const;
	float arrowScale() const;
	glm::vec2 arrowTip(const Emitter& e) const;
	void drawEmitter(ImDrawList* dl, const Emitter& e, bool isSelected, bool isHot, bool dimmed) const;
	void startGrab(std::vector<Emitter>& list, const glm::vec2& mouseNorm);
	bool emitterProperties(Emitter& e, float aspect);

	int selected = -1;
	glm::vec2 viewMin { 0.0f }, viewSize { 1.0f };

	Drag drag = Drag::None;
	Emitter dragStart;         // estado del emisor al empezar a arrastrar o mover con G
	glm::vec2 dragMouse { 0.0f };
	bool grabbing = false;

	glm::vec2 addPos { 0.5f };
	int renaming = -1;
	bool renameFocus = false;
	const CompDrive* drive = nullptr;
	float defaultAngle = 270.0f;
};

}
