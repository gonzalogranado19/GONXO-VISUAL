#include "Project.h"
#include "Version.h"
#include "modules/fluid/FluidNodes.h"

#include <algorithm>
#include <set>

namespace gv {

namespace {

ofJson colorToJson(const ofFloatColor& c) {
	return ofJson::array({ c.r, c.g, c.b });
}

ofFloatColor colorFromJson(const ofJson& j, const ofFloatColor& fallback) {
	if (!j.is_array() || j.size() < 3) return fallback;
	return ofFloatColor(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

ofJson vec2ToJson(const glm::vec2& v) {
	return ofJson::array({ v.x, v.y });
}

glm::vec2 vec2FromJson(const ofJson& j, const glm::vec2& fallback) {
	if (!j.is_array() || j.size() < 2) return fallback;
	return { j[0].get<float>(), j[1].get<float>() };
}

ofJson emitterToJson(const Emitter& e) {
	return {
		{ "name", e.name }, { "type", e.type }, { "mode", e.mode }, { "a", vec2ToJson(e.a) }, { "b", vec2ToJson(e.b) },
		{ "angle", e.angle }, { "spread", e.spread }, { "push", e.push }, { "rate", e.rate },
		{ "dropSize", e.dropSize }, { "sizeVariation", e.sizeVariation },
		{ "shotLength", e.shotLength }, { "shotCount", e.shotCount }, { "shotStart", e.shotStart }, { "scatter", e.scatter },
		{ "interval", e.interval }, { "irregularity", e.irregularity }, { "streamLength", e.streamLength },
		{ "wanderAmount", e.wanderAmount }, { "wanderSpeed", e.wanderSpeed },
		{ "color", colorToJson(e.color) }, { "colorMode", e.colorMode }, { "hueStep", e.hueStep },
		{ "enabled", e.enabled }, { "solo", e.solo }, { "seed", e.seed },
	};
}

Emitter emitterFromJson(const ofJson& j, int format) {
	Emitter e;
	e.name = j.value("name", e.name);
	e.type = j.value("type", e.type) == Emitter::Line ? Emitter::Line : Emitter::Point;
	// Formato 3: modo, duración, zona y modo de color. Sin ellos (formato 2) el emisor suelta gotas como antes.
	// Formato 6: también Chorro continuo (2) y Disparo único (3).
	e.mode = std::clamp(j.value("mode", e.mode), 0, 3);
	e.shotLength = j.value("shotLength", e.shotLength);
	// Formato 4: número de disparos y cuándo empieza. Sin ellos, sin fin y desde el principio, como antes.
	e.shotCount = std::max(j.value("shotCount", e.shotCount), 0);
	e.shotStart = std::max(j.value("shotStart", e.shotStart), 0.0f);
	e.scatter = j.value("scatter", e.scatter);
	e.colorMode = std::clamp(j.value("colorMode", e.colorMode), 0, 2);
	e.hueStep = j.value("hueStep", e.hueStep);
	e.a = vec2FromJson(j.value("a", ofJson()), e.a);
	e.b = vec2FromJson(j.value("b", ofJson()), e.b);
	e.angle = j.value("angle", e.angle);
	e.spread = j.value("spread", e.spread);
	e.push = j.value("push", e.push);
	e.rate = j.value("rate", e.rate);
	e.dropSize = j.value("dropSize", e.dropSize);
	e.sizeVariation = j.value("sizeVariation", e.sizeVariation);
	e.wanderAmount = j.value("wanderAmount", e.wanderAmount);
	e.wanderSpeed = j.value("wanderSpeed", e.wanderSpeed);
	e.color = colorFromJson(j.value("color", ofJson()), e.color);
	e.enabled = j.value("enabled", e.enabled);
	e.solo = j.value("solo", e.solo);
	e.seed = j.value("seed", e.seed);
	e.interval = std::max(j.value("interval", e.interval), 0.02f);
	e.irregularity = std::clamp(j.value("irregularity", e.irregularity), 0.0f, 1.0f);
	e.streamLength = std::max(j.value("streamLength", e.streamLength), 0.0f);
	if (format < 6 && e.mode == Emitter::Shots) {
		// Antes los disparos iban por «disparos por segundo», con separaciones al azar entre la mitad y vez y
		// media: la misma separación media y la misma variación salen igual.
		e.interval = e.rate > 0.0f ? std::max(1.0f / e.rate, 0.02f) : 1.0f;
		e.irregularity = 1.0f;
	}
	return e;
}

// Formato 6: en los emisores de Disparos, lo que animaba o movía «Disparos por segundo» pasa a «Separación».
void convertShotRate(ProjectData& d) {
	for (const auto& e : d.fluid.emitters) {
		if (e.mode != Emitter::Shots) continue;
		if (Track* t = d.animation.track(emitterPath(e.seed, "rate"))) {
			if (!d.animation.track(emitterPath(e.seed, "interval"))) {
				t->path = emitterPath(e.seed, "interval");
				for (auto& k : t->keys) k.value = NodeValue(std::max(1.0f / std::max(k.value.x, 0.05f), 0.02f));
			}
		}
		if (const Node* n = d.graph.findBound("emitter", e.seed)) {
			for (auto& l : d.graph.links) {
				if (l.toNode == n->id && l.toSocket == "rate") l.toSocket = "interval";
			}
		}
	}
}

// Cada emisor necesita una semilla distinta (es su aleatorio propio).
void makeSeedsUnique(std::vector<Emitter>& emitters) {
	std::set<uint32_t> used;
	uint32_t next = 1;
	for (const auto& e : emitters) next = std::max(next, e.seed + 1);
	for (auto& e : emitters) {
		if (!used.insert(e.seed).second) {
			e.seed = next++;
			used.insert(e.seed);
		}
	}
}

}

ofJson projectToJson(const ProjectData& d) {
	const FluidParams& f = d.fluid;
	ofJson emitters = ofJson::array();
	for (const auto& e : f.emitters) emitters.push_back(emitterToJson(e));
	ofJson j;
	j["app"] = kAppName;
	j["appVersion"] = kVersion;
	j["format"] = kProjectFormat;
	j["output"] = { { "width", d.outputWidth }, { "height", d.outputHeight } };
	j["fluid"] = {
		{ "palette", f.palette },
		{ "speed", f.speed }, { "viscosity", f.viscosity }, { "curl", f.curl }, { "fade", f.fade },
		{ "gravityAngle", f.gravityAngle }, { "gravity", f.gravity }, { "closedWalls", f.closedWalls },
		{ "emitters", emitters },
		{ "shine", f.shine }, { "relief", f.relief }, { "edge", f.edge }, { "metal", f.metal }, { "shadow", f.shadow },
		{ "mainColor", colorToJson(f.mainColor) }, { "background", colorToJson(f.background) },
		{ "inkGain", f.inkGain }, { "inkRelief", f.inkRelief },
		{ "glow", f.glow }, { "glowRadius", f.glowRadius }, { "glowThreshold", f.glowThreshold },
		{ "seed", f.seed }, { "quality", f.quality },
	};
	j["graph"] = graphToJson(d.graph);
	j["timeline"] = timelineToJson(d.timeline);
	j["animation"] = animationToJson(d.animation);
	j["export"] = { { "folder", d.exportSettings.folder }, { "name", d.exportSettings.name }, { "range", d.exportSettings.range } };
	return j;
}

bool saveProject(const std::string& path, const ProjectData& d, std::string& error) {
	const ofJson j = projectToJson(d);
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

	try {
		ProjectData out;
		if (j.contains("output")) {
			out.outputWidth = j["output"].value("width", out.outputWidth);
			out.outputHeight = j["output"].value("height", out.outputHeight);
		}
		if (j.contains("fluid")) {
			const ofJson& s = j["fluid"];
			FluidParams& f = out.fluid;
			f.palette = s.value("palette", f.palette);
			f.speed = s.value("speed", f.speed);
			f.gravity = s.value("gravity", f.gravity);
			f.viscosity = s.value("viscosity", f.viscosity);
			f.curl = s.value("curl", f.curl);
			f.fade = s.value("fade", f.fade);
			f.shine = s.value("shine", f.shine);
			f.relief = s.value("relief", f.relief);
			f.edge = s.value("edge", f.edge);
			f.metal = s.value("metal", f.metal);
			f.shadow = s.value("shadow", f.shadow);
			f.mainColor = colorFromJson(s.value("mainColor", ofJson()), f.mainColor);
			f.background = colorFromJson(s.value("background", ofJson()), f.background);
			// Formato 3 (v0.3): tinta luminosa y resplandor. Si faltan, valen lo de siempre (sin resplandor).
			f.closedWalls = s.value("closedWalls", f.closedWalls);
			f.inkGain = s.value("inkGain", f.inkGain);
			f.inkRelief = s.value("inkRelief", f.inkRelief);
			f.glow = s.value("glow", f.glow);
			f.glowRadius = s.value("glowRadius", f.glowRadius);
			f.glowThreshold = s.value("glowThreshold", f.glowThreshold);
			f.seed = s.value("seed", f.seed);
			f.quality = std::clamp(s.value("quality", f.quality), 0, 3);

			if (format < 2) {
				// Formato 1 (v0.1): fuentes automáticas repartidas por un borde -> emisores tipo Punto.
				const int direction = s.value("direction", 0);
				const float aspect = float(std::max(out.outputWidth, 1)) / float(std::max(out.outputHeight, 1));
				f.gravityAngle = legacyGravityAngle(direction);
				f.emitters = legacyEmitters(direction, s.value("sources", 3), s.value("rate", 1.2f),
					s.value("dropSize", 3.5f), s.value("push", 120.0f), s.value("wander", 0.5f), aspect);
			} else {
				f.gravityAngle = s.value("gravityAngle", f.gravityAngle);
				f.emitters.clear();
				if (s.contains("emitters") && s["emitters"].is_array()) {
					for (const auto& e : s["emitters"]) f.emitters.push_back(emitterFromJson(e, format));
				}
				makeSeedsUnique(f.emitters);
			}
		}
		// Formato 4 (v0.4): nodos. Sin ellos (formatos 1-3) se crean Fluido, Salida y un Emisor por emisor,
		// todo conectado: el proyecto se ve igual que antes.
		if (j.contains("graph")) out.graph = graphFromJson(j["graph"]);
		syncFluidGraph(out.graph, out.fluid);
		// Formato 5 (v0.5): línea de tiempo, keyframes y exportación. Sin ellos: 25 fps, 30 s y sin animación.
		if (j.contains("timeline")) out.timeline = timelineFromJson(j["timeline"]);
		if (j.contains("animation")) out.animation = animationFromJson(j["animation"]);
		if (format < 6) convertShotRate(out);
		FluidAnimHost host(out.fluid);
		out.animation.removeTracks([&](const std::string& path) { return !host.exists(path); });
		if (j.contains("export") && j["export"].is_object()) {
			const ofJson& x = j["export"];
			out.exportSettings.folder = x.value("folder", out.exportSettings.folder);
			out.exportSettings.name = x.value("name", out.exportSettings.name);
			out.exportSettings.range = std::clamp(x.value("range", out.exportSettings.range), 0, 1);
		}
		d = out;
	} catch (const std::exception& e) {
		error = std::string("El proyecto tiene datos que no se entienden: ") + e.what();
		return false;
	}
	return true;
}

}
