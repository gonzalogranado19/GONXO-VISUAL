#include "Project.h"
#include "Version.h"
#include "core/anim/TimelineEditor.h"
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

NodeValue colorValue(const ofFloatColor& c) {
	return { c.r, c.g, c.b };
}

ofFloatColor valueColor(const NodeValue& v) {
	return ofFloatColor(std::clamp(v.x, 0.0f, 1.0f), std::clamp(v.y, 0.0f, 1.0f), std::clamp(v.z, 0.0f, 1.0f));
}

ofJson vec2ToJson(const glm::vec2& v) {
	return ofJson::array({ v.x, v.y });
}

glm::vec2 vec2FromJson(const ofJson& j, const glm::vec2& fallback) {
	if (!j.is_array() || j.size() < 2) return fallback;
	return { j[0].get<float>(), j[1].get<float>() };
}

//--------------------------------------------------------------
ofJson emitterToJson(const Emitter& e) {
	return {
		{ "name", e.name }, { "type", e.type }, { "mode", e.mode }, { "a", vec2ToJson(e.a) }, { "b", vec2ToJson(e.b) },
		{ "angle", e.angle }, { "spread", e.spread }, { "push", e.push }, { "rate", e.rate },
		{ "dropSize", e.dropSize }, { "sizeVariation", e.sizeVariation },
		{ "shotLength", e.shotLength }, { "shotCount", e.shotCount }, { "shotStart", e.shotStart }, { "scatter", e.scatter },
		{ "interval", e.interval }, { "irregularity", e.irregularity }, { "streamLength", e.streamLength },
		{ "wanderAmount", e.wanderAmount }, { "wanderSpeed", e.wanderSpeed },
		{ "color", colorToJson(e.color) }, { "colorMode", e.colorMode }, { "hueStep", e.hueStep },
		{ "ballAmount", e.ballAmount }, { "drag", e.drag }, { "trailAmount", e.trailAmount }, { "trailWidth", e.trailWidth },
		{ "trailMinSpeed", e.trailMinSpeed }, { "trailMaxSpeed", e.trailMaxSpeed }, { "color2", colorToJson(e.color2) },
		{ "enabled", e.enabled }, { "solo", e.solo }, { "seed", e.seed },
	};
}

Emitter emitterFromJson(const ofJson& j, int format) {
	Emitter e;
	e.name = j.value("name", e.name);
	e.type = j.value("type", e.type) == Emitter::Line ? Emitter::Line : Emitter::Point;
	// Formato 3: modo, duración, zona y modo de color. Sin ellos (formato 2) el emisor suelta gotas como antes.
	// Formato 6: también Chorro continuo (2) y Disparo único (3). Formato 8: Cometa (4).
	e.mode = std::clamp(j.value("mode", e.mode), 0, 4);
	e.shotLength = j.value("shotLength", e.shotLength);
	// Formato 4: número de disparos y cuándo empieza. Sin ellos, sin fin y desde el principio, como antes.
	e.shotCount = std::max(j.value("shotCount", e.shotCount), 0);
	e.shotStart = std::max(j.value("shotStart", e.shotStart), 0.0f);
	e.scatter = j.value("scatter", e.scatter);
	e.colorMode = std::clamp(j.value("colorMode", e.colorMode), 0, 3); // 3 (Según velocidad): formato 8
	e.hueStep = j.value("hueStep", e.hueStep);
	// Formato 8: ajustes de la Cometa. Sin ellos, los de siempre (los demás tipos no los usan).
	e.ballAmount = std::clamp(j.value("ballAmount", e.ballAmount), 0.0f, 3.0f);
	e.drag = std::clamp(j.value("drag", e.drag), 0.0f, 1.0f);
	e.trailAmount = std::clamp(j.value("trailAmount", e.trailAmount), 0.0f, 3.0f);
	e.trailWidth = std::clamp(j.value("trailWidth", e.trailWidth), 0.05f, 2.0f);
	e.trailMinSpeed = std::clamp(j.value("trailMinSpeed", e.trailMinSpeed), 0.0f, 2.0f);
	e.trailMaxSpeed = std::clamp(j.value("trailMaxSpeed", e.trailMaxSpeed), 0.05f, 5.0f);
	e.color2 = colorFromJson(j.value("color2", ofJson()), e.color2);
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

// Los parámetros de un Fluido (los mismos en el formato 7 que en el bloque "fluid" de los formatos 1-6).
void readFluidParams(const ofJson& s, FluidParams& f) {
	f.palette = std::clamp(s.value("palette", f.palette), 0, int(fluidPalettes().size()) - 1);
	f.speed = s.value("speed", f.speed);
	f.gravity = s.value("gravity", f.gravity);
	f.gravityAngle = s.value("gravityAngle", f.gravityAngle);
	f.viscosity = s.value("viscosity", f.viscosity);
	f.curl = s.value("curl", f.curl);
	f.fade = s.value("fade", f.fade);
	f.shine = s.value("shine", f.shine);
	f.relief = s.value("relief", f.relief);
	f.edge = s.value("edge", f.edge);
	f.metal = s.value("metal", f.metal);
	f.shadow = s.value("shadow", f.shadow);
	// Formato 3 (v0.3): tinta luminosa y resplandor. Si faltan, valen lo de siempre (sin resplandor).
	f.closedWalls = s.value("closedWalls", f.closedWalls);
	f.inkGain = s.value("inkGain", f.inkGain);
	f.inkRelief = s.value("inkRelief", f.inkRelief);
	f.glow = s.value("glow", f.glow);
	f.glowRadius = s.value("glowRadius", f.glowRadius);
	f.glowThreshold = s.value("glowThreshold", f.glowThreshold);
	f.quality = std::clamp(s.value("quality", f.quality), 0, 3);
	f.wrapX = s.value("wrapX", f.wrapX); // formato 9: Unir bordes
}

ofJson fluidToJson(const FluidParams& f) {
	return {
		{ "id", f.id }, { "name", f.name }, { "palette", f.palette },
		{ "speed", f.speed }, { "viscosity", f.viscosity }, { "curl", f.curl }, { "fade", f.fade },
		{ "gravityAngle", f.gravityAngle }, { "gravity", f.gravity }, { "closedWalls", f.closedWalls }, { "wrapX", f.wrapX },
		{ "shine", f.shine }, { "relief", f.relief }, { "edge", f.edge }, { "metal", f.metal }, { "shadow", f.shadow },
		{ "inkGain", f.inkGain }, { "inkRelief", f.inkRelief },
		{ "glow", f.glow }, { "glowRadius", f.glowRadius }, { "glowThreshold", f.glowThreshold },
		{ "quality", f.quality },
	};
}

FluidParams fluidFromJson(const ofJson& j) {
	FluidParams f;
	f.id = j.value("id", f.id);
	f.name = j.value("name", f.name);
	readFluidParams(j, f);
	return f;
}

// Formato 6: en los emisores de Disparos, lo que animaba o movía «Disparos por segundo» pasa a «Separación».
void convertShotRate(Composition& c) {
	for (const auto& e : c.emitters) {
		if (e.mode != Emitter::Shots) continue;
		if (Track* t = c.animation.track(emitterPath(e.seed, "rate"))) {
			if (!c.animation.track(emitterPath(e.seed, "interval"))) {
				t->path = emitterPath(e.seed, "interval");
				for (auto& k : t->keys) k.value = NodeValue(std::max(1.0f / std::max(k.value.x, 0.05f), 0.02f));
			}
		}
		if (const Node* n = c.graph.findBound("emitter", e.seed)) {
			for (auto& l : c.graph.links) {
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

// Quita las pistas de parámetros que ya no existen.
void cleanTracks(Composition& c) {
	CompAnimHost host(c);
	c.animation.removeTracks([&](const std::string& path) { return !host.exists(path); });
}

//--------------------------------------------------------------
ofJson sphereToJson(const SphereSettings& s) {
	return {
		{ "shape", s.shape }, { "turn", s.turn }, { "latitude", s.latitude }, { "height", s.height }, { "width", s.width },
		{ "roll", s.roll }, { "tilt", s.tilt }, { "aperture", s.aperture }, { "resolution", s.resolution },
	};
}

// Formato 9. Sin "sphere" (proyectos anteriores): los valores por defecto (Envolver 360°).
SphereSettings sphereFromJson(const ofJson& j) {
	SphereSettings s;
	if (!j.is_object()) return s;
	s.shape = j.value("shape", s.shape);
	s.turn = j.value("turn", s.turn);
	s.latitude = j.value("latitude", s.latitude);
	s.height = j.value("height", s.height);
	s.width = j.value("width", s.width);
	s.roll = j.value("roll", s.roll);
	s.tilt = j.value("tilt", s.tilt);
	s.aperture = j.value("aperture", s.aperture);
	s.resolution = j.value("resolution", s.resolution);
	clampSphere(s);
	return s;
}

ofJson compToJson(const Composition& c) {
	ofJson fluids = ofJson::array();
	for (const auto& f : c.fluids) fluids.push_back(fluidToJson(f));
	ofJson emitters = ofJson::array();
	for (const auto& e : c.emitters) emitters.push_back(emitterToJson(e));
	return {
		{ "id", c.id }, { "name", c.name }, { "seed", c.seed }, { "background", colorToJson(c.background) },
		{ "sphere", sphereToJson(c.sphere) },
		{ "fluids", fluids }, { "emitters", emitters },
		{ "graph", graphToJson(c.graph) }, { "timeline", timelineToJson(c.timeline) },
		{ "animation", animationToJson(c.animation) },
	};
}

Composition compFromJson(const ofJson& j, int format) {
	Composition c;
	c.id = j.value("id", c.id);
	c.name = j.value("name", c.name);
	c.seed = j.value("seed", c.seed);
	c.background = colorFromJson(j.value("background", ofJson()), c.background);
	c.sphere = sphereFromJson(j.value("sphere", ofJson()));
	c.fluids.clear();
	if (j.contains("fluids") && j["fluids"].is_array()) {
		for (const auto& f : j["fluids"]) c.fluids.push_back(fluidFromJson(f));
	}
	if (c.fluids.empty()) c.fluids.push_back(FluidParams());
	c.emitters.clear();
	if (j.contains("emitters") && j["emitters"].is_array()) {
		for (const auto& e : j["emitters"]) c.emitters.push_back(emitterFromJson(e, format));
	}
	makeSeedsUnique(c.emitters);
	if (j.contains("graph")) c.graph = graphFromJson(j["graph"]);
	if (j.contains("timeline")) c.timeline = timelineFromJson(j["timeline"]);
	if (j.contains("animation")) c.animation = animationFromJson(j["animation"]);
	syncCompGraph(c, c.fluids.front().id);
	cleanTracks(c);
	return c;
}

ofJson layerToJson(const Layer& l) {
	return {
		{ "id", l.id }, { "comp", l.comp }, { "name", l.name }, { "start", l.start }, { "in", l.in }, { "out", l.out },
		{ "opacity", l.opacity }, { "blend", l.blend }, { "visible", l.visible }, { "solo", l.solo },
	};
}

Layer layerFromJson(const ofJson& j) {
	Layer l;
	l.id = j.value("id", l.id);
	l.comp = j.value("comp", l.comp);
	l.name = j.value("name", l.name);
	l.start = j.value("start", l.start);
	l.in = j.value("in", l.in);
	l.out = std::max(j.value("out", l.out), l.in);
	l.opacity = std::clamp(j.value("opacity", l.opacity), 0.0f, 1.0f);
	l.blend = std::clamp(j.value("blend", l.blend), 0, int(blendModeNames().size()) - 1);
	l.visible = j.value("visible", l.visible);
	l.solo = j.value("solo", l.solo);
	return l;
}

//--------------------------------------------------------------
// Proyectos de antes de la v0.7 (formatos 1-6): un solo Fluido con sus emisores, sus nodos y su línea de tiempo.
// Pasan a ser «Composición 1» y una composición general con una capa de ella. Se ven igual que antes:
//  - el Fondo pasa al nodo Salida;
//  - en los estilos de un solo color, el líquido era del «Color principal»: ese color pasa a todos los emisores
//    (con sus keyframes y sus cables); en Iridiscente y Perla los colores de los emisores se veían menos
//    saturados: se les baja la saturación igual.
Composition legacyComposition(const ofJson& j, int format, float aspect) {
	Composition c;
	c.id = 1;
	c.name = "Composición 1";
	c.fluids = { FluidParams() };
	FluidParams& f = c.fluids.front();
	f.id = 1;
	f.name = "Fluido 1";
	ofFloatColor mainColor(0.788f, 0.541f, 0.114f);
	if (j.contains("fluid")) {
		const ofJson& s = j["fluid"];
		readFluidParams(s, f);
		mainColor = colorFromJson(s.value("mainColor", ofJson()), mainColor);
		c.background = colorFromJson(s.value("background", ofJson()), c.background);
		c.seed = s.value("seed", c.seed);
		if (format < 2) {
			// Formato 1 (v0.1): fuentes automáticas repartidas por un borde -> emisores tipo Punto.
			const int direction = s.value("direction", 0);
			f.gravityAngle = legacyGravityAngle(direction);
			c.emitters = legacyEmitters(direction, s.value("sources", 3), s.value("rate", 1.2f),
				s.value("dropSize", 3.5f), s.value("push", 120.0f), s.value("wander", 0.5f), aspect);
		} else {
			c.emitters.clear();
			if (s.contains("emitters") && s["emitters"].is_array()) {
				for (const auto& e : s["emitters"]) c.emitters.push_back(emitterFromJson(e, format));
			}
			makeSeedsUnique(c.emitters);
		}
	}
	// Formato 4 (v0.4): nodos. Sin ellos (formatos 1-3) se crean Fluido, Salida y un Emisor por emisor,
	// todo conectado: el proyecto se ve igual que antes.
	if (j.contains("graph")) {
		c.graph = graphFromJson(j["graph"]);
		for (auto& n : c.graph.nodes) {
			if (n.type == "fluid") n.bound = 1;
		}
	}
	// Formato 5 (v0.5): línea de tiempo y keyframes. Sin ellos: 25 fps, 30 s y sin animación.
	if (j.contains("timeline")) c.timeline = timelineFromJson(j["timeline"]);
	if (j.contains("animation")) c.animation = animationFromJson(j["animation"]);
	if (format < 6) convertShotRate(c);

	const std::string kLegacyMain = "legacy.mainColor";
	for (auto& t : c.animation.tracks) {
		if (t.path == "fluid.background") t.path = outputPath("background");
		else if (t.path == "fluid.mainColor") t.path = kLegacyMain;
		else if (t.path.rfind("fluid.", 0) == 0) t.path = fluidPath(1, t.path.substr(6));
	}
	syncCompGraph(c, 1);

	// Cables que llegaban a Fondo y a Color principal del Fluido.
	NodeGraph& g = c.graph;
	std::vector<Link> mainLinks;
	const Node* fn = g.findBound("fluid", 1);
	const Node* out = g.findType("output");
	if (fn) {
		const int fluidNode = fn->id;
		const int outNode = out ? out->id : 0;
		std::vector<Link> kept;
		for (const auto& l : g.links) {
			if (l.toNode == fluidNode && l.toSocket == "mainColor") {
				mainLinks.push_back(l);
				continue;
			}
			if (l.toNode == fluidNode && l.toSocket == "background") {
				if (outNode) kept.push_back({ l.fromNode, l.fromSocket, outNode, "background" });
				continue;
			}
			kept.push_back(l);
		}
		g.links = kept;
	}

	const auto& pals = fluidPalettes();
	const float sat = pals[std::clamp(f.palette, 0, int(pals.size()) - 1)].legacySat;
	if (sat <= 0.0f) {
		Track mainTrack;
		const bool animatedMain = c.animation.track(kLegacyMain) != nullptr;
		if (animatedMain) mainTrack = *c.animation.track(kLegacyMain);
		for (auto& e : c.emitters) {
			e.color = mainColor;
			e.colorMode = Emitter::FixedColor;
			const std::string path = emitterPath(e.seed, "color");
			c.animation.removeTrack(path);
			if (animatedMain) {
				Track t = mainTrack;
				t.path = path;
				c.animation.tracks.push_back(t);
			}
			const Node* en = g.findBound("emitter", e.seed);
			if (!en) continue;
			const int emitterNode = en->id;
			g.links.erase(std::remove_if(g.links.begin(), g.links.end(),
				[&](const Link& l) { return l.toNode == emitterNode && l.toSocket == "color"; }), g.links.end());
			for (const auto& l : mainLinks) g.links.push_back({ l.fromNode, l.fromSocket, emitterNode, "color" });
		}
	} else if (sat < 1.0f) {
		for (auto& e : c.emitters) {
			e.color = scaleSaturation(e.color, sat);
			if (Track* t = c.animation.track(emitterPath(e.seed, "color"))) {
				for (auto& k : t->keys) k.value = colorValue(scaleSaturation(valueColor(k.value), sat));
			}
		}
	}
	c.animation.removeTrack(kLegacyMain);
	cleanTracks(c);
	return c;
}

bool readJsonFile(const std::string& path, ofJson& j, std::string& error) {
	try {
		j = ofLoadJson(path);
	} catch (const std::exception& e) {
		error = std::string("El archivo no se entiende: ") + e.what();
		return false;
	}
	if (!j.is_object() || j.value("app", std::string()) != kAppName) {
		error = "El archivo no es de GonxoVisual";
		return false;
	}
	if (j.value("format", 0) > kProjectFormat) {
		error = "El archivo es de una versión más nueva de GonxoVisual. Actualiza el programa.";
		return false;
	}
	return true;
}

void syncFps(Composition& c, int fps) {
	int frame = 0;
	if (c.timeline.fps != fps) TimelineEditor::changeFps(c.timeline, c.animation, fps, frame);
}

}

//--------------------------------------------------------------
FluidParams* Composition::fluid(uint32_t id) {
	for (auto& f : fluids) {
		if (f.id == id) return &f;
	}
	return nullptr;
}

const FluidParams* Composition::fluid(uint32_t id) const {
	for (const auto& f : fluids) {
		if (f.id == id) return &f;
	}
	return nullptr;
}

uint32_t Composition::nextFluidId() const {
	uint32_t next = 1;
	for (const auto& f : fluids) next = std::max(next, f.id + 1);
	return next;
}

std::string Composition::nextFluidName() const {
	for (int n = 1;; ++n) {
		const std::string name = "Fluido " + ofToString(n);
		bool used = false;
		for (const auto& f : fluids) used |= f.name == name;
		if (!used) return name;
	}
}

Layer* GeneralComp::layer(uint32_t id) {
	for (auto& l : layers) {
		if (l.id == id) return &l;
	}
	return nullptr;
}

const Layer* GeneralComp::layer(uint32_t id) const {
	for (const auto& l : layers) {
		if (l.id == id) return &l;
	}
	return nullptr;
}

uint32_t GeneralComp::nextLayerId() const {
	uint32_t next = 1;
	for (const auto& l : layers) next = std::max(next, l.id + 1);
	return next;
}

//--------------------------------------------------------------
ProjectData::ProjectData() {
	comps = { makeComposition(1, "Composición 1", 25, float(outputWidth) / float(outputHeight)) };
	general.timeline = comps.front().timeline;
	general.background = comps.front().background;
	addLayer(1, 0);
}

Composition* ProjectData::comp(uint32_t id) {
	for (auto& c : comps) {
		if (c.id == id) return &c;
	}
	return nullptr;
}

const Composition* ProjectData::comp(uint32_t id) const {
	for (const auto& c : comps) {
		if (c.id == id) return &c;
	}
	return nullptr;
}

uint32_t ProjectData::nextCompId() const {
	uint32_t next = 1;
	for (const auto& c : comps) next = std::max(next, c.id + 1);
	return next;
}

std::string ProjectData::compName(uint32_t id) const {
	const Composition* c = comp(id);
	return c ? c->name : std::string("?");
}

std::string ProjectData::freeCompName(const std::string& base) const {
	for (int n = 1;; ++n) {
		const std::string name = base + " " + ofToString(n);
		bool used = false;
		for (const auto& c : comps) used |= c.name == name;
		if (!used) return name;
	}
}

std::string ProjectData::uniqueCompName(const std::string& wanted) const {
	auto used = [&](const std::string& name) {
		for (const auto& c : comps) {
			if (c.name == name) return true;
		}
		return false;
	};
	if (!wanted.empty() && !used(wanted)) return wanted;
	return freeCompName(wanted.empty() ? std::string("Composición") : wanted);
}

Composition& ProjectData::addComposition(Composition c) {
	c.id = nextCompId();
	c.name = uniqueCompName(c.name);
	syncFps(c, fps());
	comps.push_back(c);
	return comps.back();
}

bool ProjectData::removeComposition(uint32_t id) {
	if (comps.size() <= 1 || !comp(id)) return false;
	std::vector<uint32_t> gone;
	for (const auto& l : general.layers) {
		if (l.comp == id) gone.push_back(l.id);
	}
	for (uint32_t l : gone) removeLayer(l);
	comps.erase(std::remove_if(comps.begin(), comps.end(), [&](const Composition& c) { return c.id == id; }), comps.end());
	return true;
}

Layer& ProjectData::addLayer(uint32_t compId, int start) {
	Layer l;
	l.id = general.nextLayerId();
	l.comp = compId;
	l.name = compName(compId);
	l.start = start;
	l.in = start;
	const Composition* c = comp(compId);
	l.out = start + std::max(c ? c->timeline.duration : 1, 1) - 1;
	general.layers.insert(general.layers.begin(), l);
	return general.layers.front();
}

void ProjectData::removeLayer(uint32_t id) {
	const std::string prefix = layerPath(id, "");
	general.animation.removeTracks([&](const std::string& path) { return path.rfind(prefix, 0) == 0; });
	general.layers.erase(std::remove_if(general.layers.begin(), general.layers.end(),
		[&](const Layer& l) { return l.id == id; }), general.layers.end());
}

void ProjectData::changeFps(int fps) {
	fps = std::clamp(fps, 1, 240);
	const int old = general.timeline.fps;
	if (fps == old) return;
	const double k = double(fps) / double(old);
	for (auto& l : general.layers) {
		l.start = int(std::lround(l.start * k));
		l.in = int(std::lround(l.in * k));
		l.out = std::max(int(std::lround((l.out + 1) * k)) - 1, l.in);
	}
	int frame = 0;
	TimelineEditor::changeFps(general.timeline, general.animation, fps, frame);
	for (auto& c : comps) syncFps(c, fps);
}

Composition makeComposition(uint32_t id, const std::string& name, int fps, float aspect, bool exampleInk) {
	Composition c;
	c.id = id;
	c.name = name;
	c.fluids = { FluidParams() };
	c.emitters = defaultEmitters();
	if (exampleInk) {
		inkShotsExample(aspect, c.fluids.front(), c.emitters);
		c.background = ofFloatColor(0.0f, 0.0f, 0.0f);
	}
	c.timeline.fps = std::clamp(fps, 1, 240);
	c.timeline.duration = 30 * c.timeline.fps;
	c.timeline.workStart = 0;
	c.timeline.workEnd = c.timeline.duration - 1;
	syncCompGraph(c, c.fluids.front().id);
	return c;
}

//--------------------------------------------------------------
std::string layerPath(uint32_t layer, const std::string& key) {
	return "layer." + ofToString(layer) + "." + key;
}

Layer* GeneralAnimHost::layerOf(const std::string& path, std::string& key) const {
	const std::string prefix = "layer.";
	if (path.rfind(prefix, 0) != 0) return nullptr;
	const size_t dot = path.find('.', prefix.size());
	if (dot == std::string::npos) return nullptr;
	const uint32_t id = uint32_t(ofToInt(path.substr(prefix.size(), dot - prefix.size())));
	key = path.substr(dot + 1);
	return g.layer(id);
}

bool GeneralAnimHost::read(const std::string& path, NodeValue& out) const {
	std::string key;
	const Layer* l = layerOf(path, key);
	if (!l || key != "opacity") return false;
	out = NodeValue(l->opacity);
	return true;
}

bool GeneralAnimHost::write(const std::string& path, const NodeValue& v) {
	std::string key;
	Layer* l = layerOf(path, key);
	if (!l || key != "opacity") return false;
	l->opacity = std::clamp(v.x, 0.0f, 1.0f);
	return true;
}

std::string GeneralAnimHost::group(const std::string& path) const {
	std::string key;
	const Layer* l = layerOf(path, key);
	return l ? l->name : std::string("Capa");
}

std::string GeneralAnimHost::label(const std::string& path) const {
	return "Opacidad";
}

int GeneralAnimHost::order(const std::string& path) const {
	std::string key;
	const Layer* l = layerOf(path, key);
	if (!l) return 0;
	for (size_t i = 0; i < g.layers.size(); ++i) {
		if (g.layers[i].id == l->id) return int(i) * 10;
	}
	return 0;
}

//--------------------------------------------------------------
ofJson projectToJson(const ProjectData& d) {
	ofJson comps = ofJson::array();
	for (const auto& c : d.comps) comps.push_back(compToJson(c));
	ofJson layers = ofJson::array();
	for (const auto& l : d.general.layers) layers.push_back(layerToJson(l));
	ofJson j;
	j["app"] = kAppName;
	j["appVersion"] = kVersion;
	j["format"] = kProjectFormat;
	j["output"] = { { "width", d.outputWidth }, { "height", d.outputHeight } };
	j["compositions"] = comps;
	j["general"] = {
		{ "layers", layers }, { "background", colorToJson(d.general.background) },
		{ "timeline", timelineToJson(d.general.timeline) }, { "animation", animationToJson(d.general.animation) },
		{ "equirect", d.general.equirect }, { "sphereResolution", d.general.sphereResolution },
	};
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
	if (!readJsonFile(path, j, error)) return false;
	if (j.value("kind", std::string()) == "composition") {
		error = "Es una composición suelta (.gonxocomp): impórtala desde el panel Proyecto.";
		return false;
	}
	const int format = j.value("format", 0);

	try {
		ProjectData out;
		if (j.contains("output")) {
			out.outputWidth = std::max(j["output"].value("width", out.outputWidth), 16);
			out.outputHeight = std::max(j["output"].value("height", out.outputHeight), 16);
		}
		const float aspect = float(out.outputWidth) / float(out.outputHeight);
		out.general = GeneralComp();
		if (format < 7) {
			// Formatos 1-6: una sola composición; la general tiene una capa de ella y su mismo fondo.
			out.comps = { legacyComposition(j, format, aspect) };
			const Composition& c = out.comps.front();
			out.general.timeline = c.timeline;
			out.general.background = c.background;
			out.addLayer(c.id, 0);
		} else {
			out.comps.clear();
			if (j.contains("compositions") && j["compositions"].is_array()) {
				std::set<uint32_t> ids;
				for (const auto& cj : j["compositions"]) {
					Composition c = compFromJson(cj, format);
					if (c.id == 0 || ids.count(c.id)) c.id = out.nextCompId();
					ids.insert(c.id);
					out.comps.push_back(c);
				}
			}
			if (out.comps.empty()) out.comps = { makeComposition(1, "Composición 1", 25, aspect) };
			if (j.contains("general") && j["general"].is_object()) {
				const ofJson& gj = j["general"];
				if (gj.contains("timeline")) out.general.timeline = timelineFromJson(gj["timeline"]);
				if (gj.contains("animation")) out.general.animation = animationFromJson(gj["animation"]);
				out.general.background = colorFromJson(gj.value("background", ofJson()), out.general.background);
				out.general.equirect = gj.value("equirect", out.general.equirect);
				out.general.sphereResolution = std::clamp(gj.value("sphereResolution", out.general.sphereResolution), 0,
					int(sphereResolutions().size()) - 1);
				if (gj.contains("layers") && gj["layers"].is_array()) {
					std::set<uint32_t> ids;
					for (const auto& lj : gj["layers"]) {
						Layer l = layerFromJson(lj);
						if (!out.comp(l.comp)) continue; // su composición ya no está
						if (l.id == 0 || ids.count(l.id)) l.id = out.general.nextLayerId();
						ids.insert(l.id);
						out.general.layers.push_back(l);
					}
				}
			}
			// Los fps son de todo el proyecto.
			for (auto& c : out.comps) syncFps(c, out.general.timeline.fps);
			GeneralAnimHost host(out.general);
			out.general.animation.removeTracks([&](const std::string& p) { return !host.exists(p); });
		}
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

//--------------------------------------------------------------
bool saveCompositionFile(const std::string& path, const Composition& c, std::string& error) {
	ofJson j;
	j["app"] = kAppName;
	j["appVersion"] = kVersion;
	j["format"] = kProjectFormat;
	j["kind"] = "composition";
	j["composition"] = compToJson(c);
	if (!ofSavePrettyJson(path, j)) {
		error = "No se pudo escribir " + path;
		return false;
	}
	return true;
}

bool loadCompositionFile(const std::string& path, Composition& c, std::string& error) {
	ofJson j;
	if (!readJsonFile(path, j, error)) return false;
	if (j.value("kind", std::string()) != "composition" || !j.contains("composition")) {
		error = "El archivo no es una composición (.gonxocomp). Los proyectos .gonxo se abren con Archivo › Abrir.";
		return false;
	}
	try {
		c = compFromJson(j["composition"], j.value("format", 0));
	} catch (const std::exception& e) {
		error = std::string("La composición tiene datos que no se entienden: ") + e.what();
		return false;
	}
	return true;
}

}
