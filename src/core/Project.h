#pragma once

#include "ofMain.h"
#include "core/nodes/NodeGraph.h"
#include "modules/fluid/FluidSim.h"
#include <string>

namespace gv {

// Todo lo que se guarda en un archivo de proyecto (.gonxo, texto JSON).
struct ProjectData {
	FluidParams fluid;
	NodeGraph graph;    // editor de nodos (formato 4). Vacío = se crean los nodos básicos al abrir
	int outputWidth = 1920;
	int outputHeight = 1080;
};

// El proyecto como JSON (lo que se guarda en el archivo). También sirve para comparar dos estados.
ofJson projectToJson(const ProjectData& data);
bool saveProject(const std::string& path, const ProjectData& data, std::string& error);
bool loadProject(const std::string& path, ProjectData& data, std::string& error);

}
