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

// Cómo se ve la composición en el visor cuando no es plana (Salida equirectangular: vistas Equirectangular y
// Esfera). Los puntos de la composición van de 0 a 1 con y hacia arriba; los de la pantalla, en píxeles.
struct ViewMap {
	std::function<bool(const glm::vec2& flat, glm::vec2& screen)> toScreen; // false si ese punto no se ve
	std::function<bool(const glm::vec2& screen, glm::vec2& flat)> toFlat;   // false si ahí no está la composición
	float aspect = 1.0f;  // ancho / alto de la composición
	bool wrapX = false;   // da la vuelta en horizontal (Envolver 360° con «Unir bordes»): x sin límites
	float maxJump = 0.0f; // salto en píxeles entre puntos seguidos que es la costura (no se unen). 0 = sin costura
};

// Puntos de la composición en pantalla, en tramos: se corta donde no se ven o donde saltan (la costura).
std::vector<std::vector<ImVec2>> mapPolyline(const ViewMap& map, const std::vector<glm::vec2>& flat);

// Edición de emisores al estilo Blender: gizmos y atajos en el visor, lista y propiedades en el panel.
// No guarda estados para deshacer: avisa de los cambios y ofApp guarda el estado al soltar el ratón.
class EmitterEditor {
public:
	// Dibuja los gizmos encima de la imagen del visor y atiende ratón y atajos.
	// imageMin/imageSize: rectángulo de la imagen en pantalla. hovered: el ratón está sobre el panel Visor.
	// map: cómo se ve la composición si no es plana (nullptr = la imagen tal cual en el rectángulo).
	// Devuelve true si ha cambiado algún emisor.
	bool viewer(std::vector<Emitter>& list, const ImVec2& imageMin, const ImVec2& imageSize, bool hovered, bool showOverlays,
		const ViewMap* map = nullptr);
	// Lista de emisores (como el Outliner), con Añadir, Duplicar y Borrar. aspect = ancho / alto de la salida.
	bool listPanel(std::vector<Emitter>& list, float aspect);
	// Propiedades del emisor seleccionado.
	bool selectedPanel(std::vector<Emitter>& list, float aspect);
	// Cuenta las veces que Gonzalo elige un emisor en el visor o en la lista (o en vacío, para no elegir ninguno),
	// aunque sea el mismo: así el panel Propiedades sabe que tiene que enseñarlo.
	unsigned pickCount() const { return picks; }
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

	// Un emisor en la pantalla (donde se dibuja ahora).
	struct Gizmo {
		bool visible = false;                 // se ve su centro
		glm::vec2 flat { 0.0f }, c { 0.0f };  // centro en la composición y en pantalla
		glm::vec2 dir { 1.0f, 0.0f }, side { 0.0f, 1.0f }; // flecha en pantalla y su perpendicular
		float scale = 1.0f;                   // píxeles por alto de imagen junto al emisor
		float radius = 0.0f, base = 0.0f;     // radio de la gota; donde empieza la flecha
		float arrow = 1.0f;                   // píxeles de flecha para un empuje de kPushReference
		glm::vec2 tip { 0.0f };
		bool hasA = false, hasB = false;      // se ven los extremos de la Línea
		glm::vec2 a { 0.0f }, b { 0.0f };
		std::vector<std::vector<ImVec2>> line;
	};

	Hit hitTest(const std::vector<Emitter>& list, const glm::vec2& mouse) const;
	bool project(const glm::vec2& flat, glm::vec2& screen) const;
	float scaleAt(const glm::vec2& flat) const;
	glm::vec2 dirAt(const glm::vec2& flat, float degrees) const;
	Gizmo gizmo(const Emitter& e) const;
	void drawEmitter(ImDrawList* dl, const Emitter& e, bool isSelected, bool isHot, bool dimmed) const;
	void startGrab(std::vector<Emitter>& list);
	void moveBy(Emitter& e, const Emitter& start, const glm::vec2& d) const;
	bool emitterProperties(Emitter& e, float aspect);

	int selected = -1;
	unsigned picks = 0;
	glm::vec2 viewMin { 0.0f }, viewSize { 1.0f };
	ViewMap vmap;              // cómo se ve la composición en este fotograma

	Drag drag = Drag::None;
	Emitter dragStart;         // estado del emisor al empezar a arrastrar o mover con G
	glm::vec2 mouseFlat { 0.5f }; // último punto de la composición bajo el ratón
	glm::vec2 dragTotal { 0.0f }; // lo que se ha movido el ratón desde que empezó el arrastre (en la composición)
	bool grabbing = false;

	glm::vec2 addPos { 0.5f };
	int renaming = -1;
	bool renameFocus = false;
	const CompDrive* drive = nullptr;
	float defaultAngle = 270.0f;
};

}
