#include "Project.h"
#include "Version.h"

namespace gv {

namespace {

ofJson colorToJson(const ofFloatColor& c) {
	return ofJson::array({ c.r, c.g, c.b });
}

ofFloatColor colorFromJson(const ofJson& j, const ofFloatColor& fallback) {
	if (!j.is_array() || j.size() < 3) return fallback;
	return ofFloatColor(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

}

bool saveProject(const std::string& path, const ProjectData& d, std::string& error) {
	const FluidParams& f = d.fluid;
	ofJson j;
	j["app"] = kAppName;
	j["appVersion"] = kVersion;
	j["format"] = kProjectFormat;
	j["output"] = { { "width", d.outputWidth }, { "height", d.outputHeight } };
	j["fluid"] = {
		{ "palette", f.palette }, { "direction", f.direction },
		{ "speed", f.speed }, { "gravity", f.gravity }, { "viscosity", f.viscosity }, { "curl", f.curl }, { "fade", f.fade },
		{ "sources", f.sources }, { "rate", f.rate }, { "dropSize", f.dropSize }, { "push", f.push }, { "wander", f.wander },
		{ "shine", f.shine }, { "relief", f.relief }, { "edge", f.edge }, { "metal", f.metal }, { "shadow", f.shadow },
		{ "mainColor", colorToJson(f.mainColor) }, { "background", colorToJson(f.background) },
		{ "seed", f.seed }, { "quality", f.quality },
	};
	if (!ofSavePrettyJson(path, j)) {
		error = "No se pudo escribir " + path;
		return false;
	}
	return true;
}

bool loadProject(const std::string& path, ProjectData& d, std::string& error) {
	ofJson j;
	try {
		j = ofLoadJson(path);
	} catch (const std::exception& e) {
		error = std::string("El archivo no es un proyecto válido: ") + e.what();
		return false;
	}
	if (!j.is_object() || j.value("app", std::string()) != kAppName) {
		error = "El archivo no es un proyecto de GonxoVisual";
		return false;
	}
	const int format = j.value("format", 0);
	if (format > kProjectFormat) {
		error = "El proyecto es de una versión más nueva de GonxoVisual. Actualiza el programa.";
		return false;
	}
	// Aquí irán las conversiones de formatos antiguos (format < kProjectFormat).

	ProjectData out;
	if (j.contains("output")) {
		out.outputWidth = j["output"].value("width", out.outputWidth);
		out.outputHeight = j["output"].value("height", out.outputHeight);
	}
	if (j.contains("fluid")) {
		const ofJson& s = j["fluid"];
		FluidParams& f = out.fluid;
		f.palette = s.value("palette", f.palette);
		f.direction = s.value("direction", f.direction);
		f.speed = s.value("speed", f.speed);
		f.gravity = s.value("gravity", f.gravity);
		f.viscosity = s.value("viscosity", f.viscosity);
		f.curl = s.value("curl", f.curl);
		f.fade = s.value("fade", f.fade);
		f.sources = s.value("sources", f.sources);
		f.rate = s.value("rate", f.rate);
		f.dropSize = s.value("dropSize", f.dropSize);
		f.push = s.value("push", f.push);
		f.wander = s.value("wander", f.wander);
		f.shine = s.value("shine", f.shine);
		f.relief = s.value("relief", f.relief);
		f.edge = s.value("edge", f.edge);
		f.metal = s.value("metal", f.metal);
		f.shadow = s.value("shadow", f.shadow);
		f.mainColor = colorFromJson(s.value("mainColor", ofJson()), f.mainColor);
		f.background = colorFromJson(s.value("background", ofJson()), f.background);
		f.seed = s.value("seed", f.seed);
		f.quality = s.value("quality", f.quality);
	}
	d = out;
	return true;
}

}
