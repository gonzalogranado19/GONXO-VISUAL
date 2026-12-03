#pragma once

#include "ofMain.h"
#include "modules/fluid/FluidSim.h"
#include <string>

namespace gv {

// Todo lo que se guarda en un archivo de proyecto (.gonxo, texto JSON).
struct ProjectData {
	FluidParams fluid;
	int outputWidth = 1920;
	int outputHeight = 1080;
};

bool saveProject(const std::string& path, const ProjectData& data, std::string& error);
bool loadProject(const std::string& path, ProjectData& data, std::string& error);

}
