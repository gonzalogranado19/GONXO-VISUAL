#pragma once

#include "ofMain.h"
#include <any>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gv {

// Tipos de conector. Colores como en Blender: número gris, color amarillo, imagen verde, emisor turquesa.
enum class SocketKind { Float = 0, Color = 1, Image = 2, Emitter = 3 };

// Lo que viaja por un cable: un número (los tres valores iguales) o un color (r, g, b).
using NodeValue = glm::vec3;

// ¿Se puede conectar una salida de este tipo a una entrada de este otro? Número y color se convierten solos:
// un número llega a un color como gris y un color llega a un número como su luminosidad.
bool socketsCompatible(SocketKind from, SocketKind to);
NodeValue convertValue(const NodeValue& v, SocketKind from, SocketKind to);

// Una entrada o salida de un tipo de nodo.
struct SocketDef {
	std::string key;            // nombre interno: se guarda en el proyecto, no cambiarlo
	std::string label;          // texto en la interfaz
	SocketKind kind = SocketKind::Float;
	NodeValue def { 0.0f };     // valor sin cable
	float min = 0.0f, max = 1.0f;
	std::string format = "%.2f";
	bool log = false;           // deslizador logarítmico
	bool angle = false;         // grados con vueltas (450° = «1x +90°»); min/max solo para el dial
	bool free = false;          // sin límites: casilla de arrastrar en vez de deslizador
	bool field = false;         // solo casilla, sin conector (el número del nodo Valor)
	bool multi = false;         // admite varios cables (Fluido › Emisores)
	std::string section;        // sección plegable dentro del nodo
	std::string help;
};

// Lista desplegable o casilla dentro de un nodo (Forma del oscilador, operación de Matemáticas...).
struct OptionDef {
	std::string key, label;
	std::vector<std::string> items; // vacío = casilla de verificación (0 o 1)
	int def = 0;
	std::string help;
};

struct Node {
	int id = 0;
	std::string type;
	glm::vec2 pos { 0.0f };                    // esquina superior izquierda en el lienzo
	std::map<std::string, NodeValue> values;   // valores de las entradas sin cable
	std::map<std::string, int> options;
	bool muted = false;                        // M: lo que conecta deja de actuar
	bool collapsed = false;                    // H: solo la cabecera
	uint32_t bound = 0;                        // Emisor: semilla del emisor que representa
	std::vector<float> data;                   // datos propios del nodo (los puntos del Recorrido pluma)

	int option(const OptionDef& o) const;
	int option(const std::string& key, int def) const;
};

struct Link {
	int fromNode = 0;
	std::string fromSocket;
	int toNode = 0;
	std::string toSocket;
};

struct NodeGraph {
	std::vector<Node> nodes;
	std::vector<Link> links;
	int nextId = 1;

	Node* find(int id);
	const Node* find(int id) const;
	Node* findType(const std::string& type);
	const Node* findType(const std::string& type) const;
	const Node* findBound(const std::string& type, uint32_t bound) const;
	// Ojo: añadir un nodo puede mover los demás en memoria (no guardar punteros a nodos).
	Node& add(const std::string& type, glm::vec2 pos);
	void remove(int id); // con sus cables
	// Cables que llegan a una entrada, en orden de creación.
	std::vector<const Link*> linksInto(int node, const std::string& socket) const;
	bool hasLinkInto(int node, const std::string& socket) const;
	bool hasLink(int fromNode, const std::string& fromSocket, int toNode, const std::string& toSocket) const;
	// ¿Hay un camino de cables desde «from» hasta «to»? Sirve para no crear bucles.
	bool reaches(int from, int to) const;
	// Quita los cables cuyos nodos ya no existen.
	bool removeDanglingLinks();
};

ofJson graphToJson(const NodeGraph& g);
NodeGraph graphFromJson(const ofJson& j);

// Instante que se evalúa. Los nodos solo dependen de esto: el mismo instante da siempre el mismo resultado
// (preparado para la línea de tiempo y el render fotograma a fotograma).
struct EvalContext {
	float time = 0.0f;   // segundos
	uint32_t seed = 1;   // semilla del proyecto («Nueva variación» la cambia)
	// Suma en el tiempo (integral de 0 a «seconds») de f(valor) de una entrada animada con keyframes y sin cable.
	// false si no está animada (o la mueve un cable): entonces vale lo de siempre. f = nullptr: el valor tal cual.
	// Sirve para que un Oscilador con la Frecuencia animada acelere o frene suave, sin dar saltos.
	std::function<bool(const Node& n, const std::string& key, double (*f)(double), double seconds, double& out)> integrate;
};

using NodeEvalFn = std::function<void(const EvalContext& ctx, const Node& node,
	const std::vector<NodeValue>& in, std::vector<NodeValue>& out)>;

struct NodeType {
	std::string key;          // se guarda en el proyecto: no cambiarlo
	std::string label;
	std::string category;     // Entrada, Control, Animación, Conversor, Color, Generador, Efectos, Composición, Opciones de salida
	std::string help;
	std::vector<SocketDef> inputs, outputs;
	std::vector<OptionDef> options;
	float width = 150.0f;     // ancho del nodo en el lienzo
	bool unique = false;      // solo uno por proyecto (Fluido, Salida)
	bool addable = true;      // sale en el menú Añadir
	NodeEvalFn eval;          // calcula las salidas (nodos de control)
	// Entradas que solo tienen sentido con ciertas opciones (B solo en operaciones de dos valores).
	std::function<bool(const Node&, const SocketDef&)> inputVisible;

	int inputIndex(const std::string& key) const;
	int outputIndex(const std::string& key) const;
};

class NodeRegistry {
public:
	void add(const std::vector<NodeType>& list);
	const NodeType* find(const std::string& key) const;
	const std::vector<NodeType>& all() const { return types; }

private:
	std::vector<NodeType> types;
};

// Orden y nombre de las categorías del menú Añadir.
const std::vector<std::string>& nodeCategories();

// Lo que el editor de nodos necesita del resto del programa: los valores de los nodos Fluido y Emisor viven en
// el proyecto (los mismos que el panel Propiedades), no en el nodo. Cada módulo pone el suyo.
class NodeHost {
public:
	struct AddEntry {
		std::string category, label, help;
		std::function<int(NodeGraph&, glm::vec2 pos)> create; // devuelve el id del nodo nuevo
	};
	virtual ~NodeHost() = default;
	// true si el valor de esa entrada vive fuera del nodo (y lo devuelve en out).
	virtual bool getValue(const Node&, const SocketDef&, NodeValue& out) const { return false; }
	virtual bool setValue(Node&, const SocketDef&, const NodeValue&) { return false; }
	virtual std::string title(const Node&, const NodeType& t) const { return t.label; }
	virtual std::string label(const Node&, const SocketDef& s) const { return s.label; }
	// Sección (grupo plegable) en la que se ve una entrada: la de siempre, o otra según el nodo.
	virtual std::string section(const Node&, const SocketDef& s) const { return s.section; }
	virtual bool inputVisible(const Node&, const SocketDef&) const { return true; }
	// true si el valor de esa opción vive fuera del nodo (el Tipo de un Emisor vive en el emisor).
	virtual bool getOption(const Node&, const OptionDef&, int& out) const { return false; }
	virtual bool setOption(Node&, const OptionDef&, int) { return false; }
	virtual bool canDelete(const Node&) const { return true; }
	virtual void onDelete(const Node&) {}
	virtual bool canDuplicate(const Node&) const { return true; }
	virtual void onDuplicated(NodeGraph&, int sourceId, int copyId) {}
	// Copiar y pegar (Ctrl+C / Ctrl+V), también de una composición a otra. Lo que vive fuera del nodo (el emisor de
	// un nodo Emisor, los ajustes de un Fluido, sus keyframes) viaja aparte, en «extra».
	virtual std::any copyExtra(const Node&) const { return {}; }
	// Nodos recién pegados (ya en el grafo, con los cables que había entre ellos) y lo copiado de cada uno, en el
	// mismo orden. Puede quitar los que no sepa pegar.
	virtual void onPasted(NodeGraph&, const std::vector<int>& ids, const std::vector<std::any>& extras) {}
	virtual void onSelect(const Node&) {}
	virtual std::vector<AddEntry> addEntries() { return {}; }
	// Keyframes de una entrada (I / Alt+I con el ratón encima, como en Blender). animState: -1 no se puede animar,
	// 0 sin animar, 1 animada, 2 con keyframe en este fotograma. keyframe: lo pone (add) o lo quita; true si cambió.
	virtual int animState(const Node&, const SocketDef&) const { return -1; }
	virtual bool keyframe(Node&, const SocketDef&, bool add) { return false; }
};

// Evalúa el grafo en un instante. Cada nodo se calcula una vez y se guarda el resultado.
class NodeEval {
public:
	NodeEval(const NodeGraph& g, const NodeRegistry& r, const EvalContext& ctx, const NodeHost* host = nullptr);
	// Cable que actúa sobre una entrada: el último que llega, si su nodo no está silenciado. nullptr = ninguno.
	const Link* activeLink(const Node& n, const std::string& socket) const;
	// Valor de una entrada: por cable si lo tiene; si no, el suyo.
	NodeValue input(const Node& n, const SocketDef& s);
	// Valor propio de una entrada (sin mirar los cables).
	NodeValue own(const Node& n, const SocketDef& s) const;
	NodeValue output(const Node& n, int index);

private:
	const std::vector<NodeValue>& outputs(const Node& n);

	const NodeGraph& g;
	const NodeRegistry& reg;
	EvalContext ctx;
	const NodeHost* host;
	std::map<int, std::vector<NodeValue>> cache;
	std::set<int> visiting;
};

}
