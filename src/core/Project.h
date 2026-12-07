#pragma once

#include "ofMain.h"
#include "core/Layer.h"
#include "core/Sphere.h"
#include "core/anim/Animation.h"
#include "core/nodes/NodeGraph.h"
#include "modules/fluid/FluidSim.h"
#include <string>
#include <vector>

namespace gv {

// Ajustes de la sección Exportar (formato 5).
struct ExportSettings {
	std::string folder;            // carpeta de la secuencia PNG (vacío = data/renders)
	std::string name = "gonxo";    // los archivos salen como nombre_0000.png
	int range = 0;                 // 0 = área de trabajo, 1 = toda la línea de tiempo
};

// Una composición de nodos (formato 7), como una composición de After Effects: sus Fluidos, sus emisores, sus
// nodos, su línea de tiempo y sus keyframes. Las rutas de animación son de la composición ("fluid.2.glow").
struct Composition {
	uint32_t id = 1;
	std::string name = "Composición 1";
	std::vector<FluidParams> fluids { FluidParams() }; // al menos uno
	std::vector<Emitter> emitters = defaultEmitters();
	ofFloatColor background = ofFloatColor(0.043f, 0.035f, 0.024f); // Fondo (nodo Salida)
	// Cómo va en la esfera (formato 9): lo usa el nodo Salida equirectangular, y la composición general cuando es
	// equirectangular. Se guarda aunque la Salida sea la normal, para no perderlo al cambiar de una a otra.
	SphereSettings sphere;
	uint32_t seed = 1;     // variación: el aleatorio de las gotas y de los nodos
	NodeGraph graph;
	Timeline timeline;
	Animation animation;

	FluidParams* fluid(uint32_t id);
	const FluidParams* fluid(uint32_t id) const;
	uint32_t nextFluidId() const;
	// «Fluido 2», «Fluido 3»...: el primer número libre.
	std::string nextFluidName() const;
};

// La composición general: las composiciones de nodos como capas en el tiempo.
struct GeneralComp {
	std::vector<Layer> layers;    // la primera es la de arriba (como en After Effects)
	Timeline timeline;
	Animation animation;          // opacidad de las capas: "layer.<id>.opacity"
	ofFloatColor background = ofFloatColor(0.0f, 0.0f, 0.0f);
	// Proyección (formato 9): equirectangular pone cada capa en la esfera con los ajustes de esfera de su composición.
	bool equirect = false;
	int sphereResolution = 2;     // sphereResolutions()

	Layer* layer(uint32_t id);
	const Layer* layer(uint32_t id) const;
	uint32_t nextLayerId() const;
};

// Todo lo que se guarda en un archivo de proyecto (.gonxo, texto JSON).
struct ProjectData {
	std::vector<Composition> comps { Composition() }; // al menos una
	GeneralComp general;
	ExportSettings exportSettings;
	int outputWidth = 1920;
	int outputHeight = 1080;

	ProjectData(); // la composición general empieza con una capa de «Composición 1»
	Composition* comp(uint32_t id);
	const Composition* comp(uint32_t id) const;
	uint32_t nextCompId() const;
	std::string compName(uint32_t id) const; // "?" si no existe
	// «Composición 2», «Composición 3»... (o base + número).
	std::string freeCompName(const std::string& base = "Composición") const;
	// wanted si nadie se llama así; si no, «wanted 2», «wanted 3»...
	std::string uniqueCompName(const std::string& wanted) const;
	// Añade una composición (importada o duplicada) con un número nuevo, un nombre libre y los fps del proyecto.
	Composition& addComposition(Composition c);
	// Borra una composición y sus capas (siempre queda al menos una). false si no se pudo.
	bool removeComposition(uint32_t id);
	// Capa nueva de la composición c que empieza en el fotograma start, al principio de la lista (arriba).
	Layer& addLayer(uint32_t comp, int start);
	void removeLayer(uint32_t id); // con sus keyframes
	// Cambia los fps de todo el proyecto (todas las composiciones y las capas conservan sus segundos).
	void changeFps(int fps);
	int fps() const { return general.timeline.fps; }
};

// Composición nueva con un Fluido, sus emisores y sus nodos. exampleInk: el ejemplo «Tinta y disparos».
Composition makeComposition(uint32_t id, const std::string& name, int fps, float aspect, bool exampleInk = false);

// Animación de la composición general: "layer.<id>.opacity".
std::string layerPath(uint32_t layer, const std::string& key);
class GeneralAnimHost : public AnimHost {
public:
	explicit GeneralAnimHost(GeneralComp& g) : g(g) {}
	bool read(const std::string& path, NodeValue& out) const override;
	bool write(const std::string& path, const NodeValue& v) override;
	std::string group(const std::string& path) const override;
	std::string label(const std::string& path) const override;
	int order(const std::string& path) const override;
	bool isColor(const std::string& path) const override { return false; }
	std::string format(const std::string& path) const override { return "%.2f"; }

private:
	Layer* layerOf(const std::string& path, std::string& key) const;
	GeneralComp& g;
};

// El proyecto como JSON (lo que se guarda en el archivo). También sirve para comparar dos estados.
ofJson projectToJson(const ProjectData& data);
bool saveProject(const std::string& path, const ProjectData& data, std::string& error);
bool loadProject(const std::string& path, ProjectData& data, std::string& error);

// Una composición sola en un archivo .gonxocomp, para usarla en otro proyecto.
bool saveCompositionFile(const std::string& path, const Composition& c, std::string& error);
bool loadCompositionFile(const std::string& path, Composition& c, std::string& error);

}
