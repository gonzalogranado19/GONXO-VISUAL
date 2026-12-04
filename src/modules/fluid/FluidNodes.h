#pragma once

#include "FluidSim.h"
#include "core/anim/Animation.h"
#include "core/nodes/NodeGraph.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace gv {

class EmitterEditor;

// Nodos del módulo de fluidos:
//   Fluido  (uno): la simulación. Entrada «Emisores» y una entrada por parámetro. Salida «Imagen».
//   Emisor  (uno por emisor del visor): sus parámetros. Salida «Emisor», que se conecta a Fluido › Emisores.
//   Salida  (una): lo que se ve en el visor y lo que se exporta.
// Los valores sin cable son los del proyecto (los mismos que el panel Propiedades), no del nodo.
std::vector<NodeType> fluidNodeTypes();

// Parámetros que se pueden mover con nodos.
struct FluidParamDef {
	SocketDef socket;
	float* (*number)(FluidParams&) = nullptr;
	ofFloatColor* (*color)(FluidParams&) = nullptr;
};
struct EmitterParamDef {
	SocketDef socket;
	float* (*number)(Emitter&) = nullptr;     // nullptr en Posición X / Y (mueven el centro del emisor)
	ofFloatColor* (*color)(Emitter&) = nullptr;
};
const std::vector<FluidParamDef>& fluidParamDefs();
const std::vector<EmitterParamDef>& emitterParamDefs();

// Cada tipo de emisor usa unos parámetros y los llama a su manera (Empuje o Fuerza, Gotas por segundo o
// Caudal...). label: "" = el nombre de siempre. shortForm: versión corta, para los nodos.
std::string emitterParamLabel(const Emitter& e, const std::string& key, bool shortForm);
bool emitterParamUsed(const Emitter& e, const std::string& key);

// Resultado de evaluar los nodos en un instante.
struct FluidDrive {
	FluidParams live;                // lo que usa la simulación ahora (los emisores sin conectar, apagados)
	bool imageConnected = true;      // Fluido › Imagen llega a la Salida
	std::set<std::string> driven;    // parámetros del fluido que mueve un cable
	std::map<uint32_t, std::set<std::string>> emitterDriven; // por semilla de emisor
	std::set<uint32_t> active;       // emisores conectados a Fluido › Emisores

	bool isDriven(const std::string& key) const;
	bool isDriven(uint32_t seed, const std::string& key) const;
	bool isActive(uint32_t seed) const;
	// El emisor como está en este instante (posición, dirección... movidas por los nodos). nullptr si no existe.
	const Emitter* emitter(uint32_t seed) const;
};

FluidDrive evaluateFluid(const NodeGraph& g, const NodeRegistry& reg, const FluidParams& base, const EvalContext& ctx);

// Mantiene los nodos al día con el proyecto: un Fluido, una Salida y un Emisor por emisor (los emisores nuevos
// se conectan solos al Fluido). También construye los nodos de un proyecto antiguo. true si cambió algo.
bool syncFluidGraph(NodeGraph& g, const FluidParams& f);

// Control del panel Propiedades para un parámetro del fluido: morado y bloqueado si lo mueve un nodo.
bool fluidParamWidget(const char* key, FluidParams& f, const FluidDrive& d);

// Animación (línea de tiempo). Cada parámetro animable tiene una ruta:
//   "fluid.<clave>"            parámetros del fluido (los mismos que mueven los nodos)
//   "emitter.<semilla>.<clave>" parámetros de un emisor
std::string fluidPath(const std::string& key);
std::string emitterPath(uint32_t seed, const std::string& key);
// Semilla del emisor de una ruta "emitter.N...". false si no es de un emisor.
bool emitterPathSeed(const std::string& path, uint32_t& seed);

// Lee y escribe en el proyecto los parámetros animados, y les pone nombre para la línea de tiempo.
class FluidAnimHost : public AnimHost {
public:
	explicit FluidAnimHost(FluidParams& f) : f(f) {}
	bool read(const std::string& path, NodeValue& out) const override;
	bool write(const std::string& path, const NodeValue& v) override;
	std::string group(const std::string& path) const override;
	std::string label(const std::string& path) const override;
	int order(const std::string& path) const override;
	bool isColor(const std::string& path) const override;
	std::string format(const std::string& path) const override;

private:
	Emitter* emitter(const std::string& path, std::string& key) const;
	FluidParams& f;
};

// Une el editor de nodos con el proyecto: lee y escribe los valores de Fluido y Emisor, crea, duplica y borra
// emisores desde los nodos.
class FluidNodeHost : public NodeHost {
public:
	FluidNodeHost(FluidParams& f, EmitterEditor& editor, float aspect);

	bool getValue(const Node& n, const SocketDef& s, NodeValue& out) const override;
	bool setValue(Node& n, const SocketDef& s, const NodeValue& v) override;
	std::string title(const Node& n, const NodeType& t) const override;
	std::string label(const Node& n, const SocketDef& s) const override;
	bool inputVisible(const Node& n, const SocketDef& s) const override;
	bool getOption(const Node& n, const OptionDef& o, int& out) const override;
	bool setOption(Node& n, const OptionDef& o, int v) override;
	bool canDelete(const Node& n) const override;
	void onDelete(const Node& n) override;
	bool canDuplicate(const Node& n) const override;
	void onDuplicated(NodeGraph& g, int sourceId, int copyId) override;
	void onSelect(const Node& n) override;
	std::vector<AddEntry> addEntries() override;

private:
	Emitter* emitterOf(const Node& n) const;
	int addEmitter(NodeGraph& g, glm::vec2 pos, int mode, int shape);

	FluidParams& f;
	EmitterEditor& editor;
	float aspect;
};

}
