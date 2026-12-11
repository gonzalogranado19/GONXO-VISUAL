#pragma once

#include "FluidSim.h"
#include "core/Project.h"
#include "core/anim/Animation.h"
#include "core/nodes/NodeGraph.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace gv {

class EmitterEditor;

// Nodos del módulo de fluidos:
//   Fluido  (uno por Fluido de la composición): su simulación. Entrada «Emisores» y una por parámetro. Salida «Imagen».
//   Emisor  (uno por emisor del visor): sus parámetros. Salida «Emisor», que se conecta a Fluido › Emisores.
//   Mezclar imágenes: junta dos imágenes (Fondo y Encima) con un modo de fusión, como el nodo Mix de Blender.
//   Explosión (sección «Efectos»): conectada a la Apertura de un Emisor, cada disparo sale en muchos rayos a la vez.
//   Colisión  (sección «Efectos»): el líquido de los Emisores o Fluidos conectados choca en vez de atravesarse.
//   Salida  o  Salida equirectangular (una de las dos, sección «Opciones de salida»): lo que se ve en el visor y lo
//   que se exporta, con el Fondo de la composición. La equirectangular pone la imagen en una esfera (core/Sphere.h).
// Los valores sin cable son los de la composición (los mismos que el panel Propiedades), no del nodo.
std::vector<NodeType> fluidNodeTypes();
// Todos los tipos de nodo de una composición (los de core/nodes y los de este módulo), para quien no tiene a mano
// el registro de ofApp (la animación de los nodos).
const NodeRegistry& compNodeRegistry();

// La Salida de una composición: el nodo "output" o el "outputEquirect" (solo hay uno). nullptr si no hay.
bool isOutputType(const std::string& type);
const Node* findOutput(const NodeGraph& g);
Node* findOutput(NodeGraph& g);
bool compEquirect(const Composition& c);   // su Salida es la equirectangular
// Cambia la Salida por la normal o por la equirectangular, en pos, con sus cables. Devuelve el id del nodo (si ya
// era de ese tipo, el de siempre).
int setOutputKind(Composition& c, bool equirect, glm::vec2 pos);
// Lo mismo desde el menú Añadir o Propiedades: además, al pasar a la equirectangular con Envolver 360° une los
// bordes de los Fluidos. message: aviso para la barra de estado (vacío si no cambió nada).
int switchOutput(Composition& c, bool equirect, glm::vec2 pos, std::string& message);

// Parámetros que se pueden mover con nodos.
struct FluidParamDef {
	SocketDef socket;
	float* (*number)(FluidParams&) = nullptr;
};
struct EmitterParamDef {
	SocketDef socket;
	float* (*number)(Emitter&) = nullptr;     // nullptr en Posición X / Y (mueven el centro del emisor)
	ofFloatColor* (*color)(Emitter&) = nullptr;
};
struct SphereParamDef {
	SocketDef socket;
	float* (*number)(SphereSettings&) = nullptr;
};
const std::vector<FluidParamDef>& fluidParamDefs();
const std::vector<EmitterParamDef>& emitterParamDefs();
const std::vector<SphereParamDef>& sphereParamDefs();
bool sphereParamUsed(const SphereSettings& s, const std::string& key); // según la Forma

// Cada tipo de emisor usa unos parámetros y los llama a su manera (Empuje o Fuerza, Gotas por segundo o
// Caudal...). label: "" = el nombre de siempre. shortForm: versión corta, para los nodos.
std::string emitterParamLabel(const Emitter& e, const std::string& key, bool shortForm);
bool emitterParamUsed(const Emitter& e, const std::string& key);
// Sección del nodo en la que va un parámetro para ese tipo (section: la de siempre).
std::string emitterParamSection(const Emitter& e, const std::string& key, const std::string& section);

// Lo que llega a la Salida: un árbol de imágenes (Fluidos juntados con Mezclar imágenes).
struct ImageOp {
	enum Kind { Fluid, Mix };
	Kind kind = Fluid;
	uint32_t fluid = 0;      // Fluid: qué Fluido
	int a = -1, b = -1;      // Mix: Fondo y Encima (índices en CompDrive::ops; -1 = nada)
	int blend = 0;           // BlendMode
	float opacity = 1.0f;
};

// Un Fluido en un instante.
struct FluidLive {
	FluidParams params;               // con la animación y lo que mueven los nodos
	std::vector<Emitter> emitters;    // los que sueltan líquido en él ahora (visibles, conectados, con Solo)
	std::set<std::string> driven;     // parámetros que mueve un cable
	FluidCollision collision;         // lo que choca de este Fluido (nodos Colisión)
};

// Resultado de evaluar una composición (animación + nodos) en un instante.
struct CompDrive {
	std::map<uint32_t, FluidLive> fluids;   // por id de Fluido
	std::vector<Emitter> emitters;          // todos los emisores, como están ahora (para los gizmos)
	std::map<uint32_t, std::set<std::string>> emitterDriven; // por semilla de emisor
	std::map<uint32_t, std::vector<uint32_t>> emitterFluids; // a qué Fluidos va cada emisor (por semilla)
	ofFloatColor background;
	bool backgroundDriven = false;
	bool equirect = false;                  // la Salida es la equirectangular
	SphereSettings sphere;                  // cómo va en la esfera ahora (animación y cables)
	std::set<std::string> sphereDriven;     // ajustes de la esfera que mueve un cable
	std::vector<ImageOp> ops;
	int root = -1;                          // lo que llega a la Salida (-1 = nada: se ve el fondo)

	const FluidLive* fluid(uint32_t id) const;
	bool fluidDriven(uint32_t fluid, const std::string& key) const;
	bool emitterIsDriven(uint32_t seed, const std::string& key) const;
	bool isActive(uint32_t seed) const;     // conectado a algún Fluido
	// El emisor como está en este instante (posición, dirección... movidas por los nodos). nullptr si no existe.
	const Emitter* emitter(uint32_t seed) const;
};

// c ya con la animación de ese instante puesta.
CompDrive evaluateComp(const Composition& c, const NodeRegistry& reg, const EvalContext& ctx);
// La composición en un fotograma (puede tener decimales: los subpasos de la simulación): animación + nodos.
CompDrive compDriveAt(const Composition& c, const NodeRegistry& reg, double frame);
// Pone en ctx lo que necesitan los nodos con entradas animadas que se suman en el tiempo (la Frecuencia del
// Oscilador). c tiene que seguir existiendo mientras se use ctx.
void setupIntegrals(EvalContext& ctx, const Composition& c);

// Mantiene los nodos al día con la composición: una Salida, un Fluido por Fluido y un Emisor por emisor (los
// emisores nuevos se conectan solos al Fluido defaultFluid). También construye los nodos de un proyecto antiguo.
// true si cambió algo.
bool syncCompGraph(Composition& c, uint32_t defaultFluid);
// Fluido nuevo (copia de «from» si no es nullptr) con su nodo en pos. Si ya llegaba algo a la Salida, se pone un
// Mezclar imágenes entre eso y el Fluido nuevo, para que se vea enseguida. Devuelve el id del nodo.
int addFluid(Composition& c, glm::vec2 pos, const FluidParams* from = nullptr);
// Un emisor suelta líquido solo en este Fluido: quita sus cables a otros Fluidos y lo conecta a este.
bool connectEmitterTo(Composition& c, uint32_t seed, uint32_t fluid);
// Fluidos a los que está conectado un emisor (según los cables, aunque estén silenciados).
std::vector<uint32_t> emitterTargets(const Composition& c, uint32_t seed);

// Controles del panel Propiedades: morados y bloqueados si los mueve un nodo, con su rombo de keyframe.
bool fluidParamWidget(const char* key, FluidParams& f, const CompDrive& d);
bool backgroundWidget(Composition& c, const CompDrive& d);
// Ajustes de la Salida equirectangular (Forma, los de esa forma y la Resolución).
bool sphereWidgets(Composition& c, const CompDrive& d);

// Animación (línea de tiempo). Cada parámetro animable tiene una ruta, dentro de su composición:
//   "fluid.<id>.<clave>"        parámetros de un Fluido
//   "emitter.<semilla>.<clave>" parámetros de un emisor
//   "output.background"         el Fondo (nodo Salida)
//   "sphere.<clave>"            los ajustes de la esfera (Salida equirectangular)
//   "node.<id>.<clave>"         una entrada de cualquier otro nodo (Oscilador, Valor, Explosión...)
std::string fluidPath(uint32_t fluid, const std::string& key);
std::string spherePath(const std::string& key);
std::string emitterPath(uint32_t seed, const std::string& key);
std::string outputPath(const std::string& key);
std::string nodePath(int node, const std::string& key);
// Ruta de animación de una entrada de un nodo (la de su Fluido, su emisor, la Salida o la del nodo). "" si no se
// puede animar (las de imagen y emisores, que solo van con cable).
std::string inputAnimPath(const Node& n, const SocketDef& s);
// Semilla del emisor de una ruta "emitter.N...". false si no es de un emisor.
bool emitterPathSeed(const std::string& path, uint32_t& seed);

// Lee y escribe en la composición los parámetros animados, y les pone nombre para la línea de tiempo.
class CompAnimHost : public AnimHost {
public:
	explicit CompAnimHost(Composition& c) : c(c) {}
	bool read(const std::string& path, NodeValue& out) const override;
	bool write(const std::string& path, const NodeValue& v) override;
	std::string group(const std::string& path) const override;
	std::string label(const std::string& path) const override;
	int order(const std::string& path) const override;
	bool isColor(const std::string& path) const override;
	std::string format(const std::string& path) const override;
	bool isAngle(const std::string& path) const override;

private:
	Emitter* emitter(const std::string& path, std::string& key) const;
	FluidParams* fluid(const std::string& path, std::string& key) const;
	// Entrada de un nodo de una ruta "node.<id>.<clave>" (sin cable propio fuera del nodo). false si no lo es.
	bool nodeInput(const std::string& path, Node*& n, const NodeType*& t, const SocketDef*& s) const;
	Composition& c;
};

// Une el editor de nodos con la composición: lee y escribe los valores de Fluido, Emisor y Salida; crea, duplica
// y borra Fluidos y emisores desde los nodos. activeFluid: el Fluido que se edita en Propiedades (los emisores
// nuevos van a él).
class CompNodeHost : public NodeHost {
public:
	CompNodeHost(Composition& c, EmitterEditor& editor, float aspect, uint32_t& activeFluid);

	bool getValue(const Node& n, const SocketDef& s, NodeValue& out) const override;
	bool setValue(Node& n, const SocketDef& s, const NodeValue& v) override;
	std::string title(const Node& n, const NodeType& t) const override;
	std::string label(const Node& n, const SocketDef& s) const override;
	std::string section(const Node& n, const SocketDef& s) const override;
	bool inputVisible(const Node& n, const SocketDef& s) const override;
	bool getOption(const Node& n, const OptionDef& o, int& out) const override;
	bool setOption(Node& n, const OptionDef& o, int v) override;
	bool canDelete(const Node& n) const override;
	void onDelete(const Node& n) override;
	bool canDuplicate(const Node& n) const override;
	void onDuplicated(NodeGraph& g, int sourceId, int copyId) override;
	// Un nodo Emisor o Fluido se copia con su emisor o sus ajustes y sus keyframes; al pegarlo (aquí o en otra
	// composición) se crean de nuevo. Un emisor pegado sin Fluido va al que se edita; lo que da imagen y no va a
	// ningún sitio llega a la Salida, encima de lo que ya se veía.
	std::any copyExtra(const Node& n) const override;
	void onPasted(NodeGraph& g, const std::vector<int>& ids, const std::vector<std::any>& extras) override;
	void onSelect(const Node& n) override;
	std::vector<AddEntry> addEntries() override;
	int animState(const Node& n, const SocketDef& s) const override;
	bool keyframe(Node& n, const SocketDef& s, bool add) override;

	std::string message; // para el panel Información
	int frame = 0;       // fotograma actual (keyframes con I en los nodos)

private:
	Emitter* emitterOf(const Node& n) const;
	FluidParams* fluidOf(const Node& n) const;
	int addEmitter(NodeGraph& g, glm::vec2 pos, int mode, int shape);

	Composition& c;
	EmitterEditor& editor;
	float aspect;
	uint32_t& activeFluid;
};

}
