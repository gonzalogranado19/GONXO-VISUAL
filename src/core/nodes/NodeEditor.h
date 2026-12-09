#pragma once

#include "NodeGraph.h"
#include "imgui.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace gv {

// Editor de nodos al estilo Blender: lienzo con cuadrícula, nodos, cables y los mismos atajos.
// No guarda estados para deshacer: avisa de los cambios y ofApp guarda el estado al soltar el ratón.
class NodeEditor {
public:
	// Dibuja el lienzo en el panel actual y atiende ratón y atajos. Devuelve true si ha cambiado el proyecto.
	bool draw(NodeGraph& g, const NodeRegistry& reg, NodeHost& host, const EvalContext& ctx);
	// Menús de la cabecera del panel (Añadir, Nodo, Vista). Llamar dentro de BeginMenuBar, antes de draw().
	void menuBar(NodeGraph& g, const NodeRegistry& reg, NodeHost& host);
	// true mientras se arrastra algo o se mueve con G: el deshacer espera a que termine.
	bool busy() const { return mode != Mode::None; }
	// Tras abrir, deshacer o crear un proyecto. frame = encuadrar todos los nodos.
	void reset(bool frame);
	// Mensaje para el panel Información (se vacía al leerlo).
	std::string takeMessage();
	// Nodo activo, como en Blender: el último en el que se hizo clic (si sigue seleccionado) o el único seleccionado.
	// 0 = ninguno. Es el que enseña el panel Propiedades.
	int activeNode() const;
	// Selección desde fuera (un emisor elegido en el visor): solo ese nodo, sin avisar al anfitrión.
	void selectOnly(int id);
	void clearSelection();

private:
	enum class Mode { None, Move, Box, Link, Knife, Pan, RightClick, Grab };
	struct Row {
		enum Kind { Output, Option, Section, Input } kind = Output;
		int index = 0;
		std::string section;
		bool linked = false;
	};
	struct Layout {
		std::vector<Row> rows;
		float widthU = 150.0f, heightU = 40.0f; // tamaño a zoom 1
		ImVec2 min { 0, 0 }, max { 0, 0 };      // en pantalla
	};
	struct SocketRef {
		int node = 0;
		std::string key;
		bool output = false;
		SocketKind kind = SocketKind::Float;
		bool multi = false;
		ImVec2 pos { 0, 0 };
	};

	ImVec2 toScreen(const glm::vec2& p) const;
	glm::vec2 toGraph(const ImVec2& s) const;
	void syncOrder(const NodeGraph& g);
	void bringToFront(int id);
	bool sectionOpen(int id, const std::string& section) const;
	void buildLayouts(const NodeGraph& g, const NodeRegistry& reg, NodeHost& host);
	void placeLayouts(const NodeGraph& g, const NodeRegistry& reg);
	void frameAll(const NodeGraph& g, float minZoom);
	const SocketRef* findSocket(int node, const std::string& key, bool output) const;
	const SocketRef* hitSocket(const ImVec2& m) const;
	int hitNode(const ImVec2& m) const;
	bool canConnect(const NodeGraph& g, const SocketRef& a, const SocketRef& b) const;

	void drawGrid(ImDrawList* dl) const;
	void drawLink(ImDrawList* dl, const ImVec2& a, const ImVec2& b, ImU32 col, float thickness) const;
	void drawSocket(ImDrawList* dl, const SocketRef& s) const;
	bool drawNode(Node& n, const NodeType* t, NodeHost& host, NodeEval& ev, ImDrawList* dl, ImDrawListSplitter& sp, int z, bool blocked);

	bool pressLeft(NodeGraph& g, NodeHost& host, const ImVec2& m);
	bool finishLink(NodeGraph& g, const ImVec2& m);
	bool cutLinks(NodeGraph& g);
	int addMenu(NodeGraph& g, const NodeRegistry& reg, NodeHost& host, glm::vec2 pos, const std::string& filter, bool enter);
	void startGrab(NodeGraph& g);
	void select(int id, NodeGraph& g, NodeHost& host);
	bool deleteSelected(NodeGraph& g, NodeHost& host);
	bool duplicateSelected(NodeGraph& g, const NodeRegistry& reg, NodeHost& host);
	bool copySelected(const NodeGraph& g, const NodeRegistry& reg, const NodeHost& host);
	bool paste(NodeGraph& g, NodeHost& host, glm::vec2 at); // at: centro de lo pegado en el lienzo
	bool toggleMute(NodeGraph& g, const NodeRegistry& reg);
	bool toggleCollapse(NodeGraph& g);

	// Vista
	glm::vec2 pan { 0.0f };
	float zoom = 1.0f;
	bool needFrame = true;
	float frameMinZoom = 0.7f; // zoom mínimo al encuadrar (más pequeño con Inicio que al abrir)
	ImVec2 origin { 0, 0 }, canvasSize { 1, 1 };
	float rowU = 22.0f, headerU = 22.0f, padU = 5.0f; // medidas a zoom 1

	// Selección, orden de dibujo (el último encima) y secciones abiertas ("id/sección")
	std::set<int> selected;
	int active = 0;
	std::vector<int> order;
	std::set<std::string> openSections;
	std::vector<std::string> autoOpened; // secciones abiertas solas al pasar un cable por encima

	// Disposición calculada en cada fotograma
	std::map<int, Layout> layouts;
	std::vector<SocketRef> sockets;

	// Interacción
	Mode mode = Mode::None;
	ImVec2 pressPos { 0, 0 }, grabMouse { 0, 0 };
	std::map<int, glm::vec2> moveStart;
	bool moved = false, boxAdd = false;
	int clickNode = 0;
	int hoverTop = 0; // nodo de arriba bajo el ratón en este fotograma
	int hoverNode = 0;        // entrada con valor bajo el ratón (para I / Alt+I)
	std::string hoverInput;
	SocketRef linkFrom;
	std::vector<ImVec2> knife;
	bool openAdd = false, searchFocus = false;
	std::string search;
	std::string message, tip;
	bool pendingChange = false;

	// Nodos copiados (Ctrl+C). Se conservan al cambiar de composición o de proyecto, para pegarlos en otra.
	struct Clipboard {
		std::vector<Node> nodes;
		std::vector<Link> links;      // solo los que unen nodos copiados
		std::vector<std::any> extras; // lo que el anfitrión guarda de cada nodo (NodeHost::copyExtra)
		glm::vec2 center { 0.0f };
	};
	Clipboard clip;
};

}
