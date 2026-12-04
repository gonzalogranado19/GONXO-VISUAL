#pragma once

#include "ofMain.h"
#include "core/anim/Animation.h"
#include "core/nodes/NodeGraph.h"
#include "modules/fluid/FluidSim.h"
#include <string>

namespace gv {

// Ajustes de la sección Exportar (formato 5).
struct ExportSettings {
	std::string folder;            // carpeta de la secuencia PNG (vacío = data/renders)
	std::string name = "gonxo";    // los archivos salen como nombre_0000.png
	int range = 0;                 // 0 = área de trabajo, 1 = toda la línea de tiempo
};

// Todo lo que se guarda en un archivo de proyecto (.gonxo, texto JSON).
struct ProjectData {
	FluidParams fluid;
	NodeGraph graph;    // editor de nodos (formato 4). Vacío = se crean los nodos básicos al abrir
	Timeline timeline;  // fps, duración y área de trabajo (formato 5)
	Animation animation; // keyframes (formato 5)
	ExportSettings exportSettings;
	int outputWidth = 1920;
	int outputHeight = 1080;
};

// El proyecto como JSON (lo que se guarda en el archivo). También sirve para comparar dos estados.
ofJson projectToJson(const ProjectData& data);
bool saveProject(const std::string& path, const ProjectData& data, std::string& error);
bool loadProject(const std::string& path, ProjectData& data, std::string& error);

}
