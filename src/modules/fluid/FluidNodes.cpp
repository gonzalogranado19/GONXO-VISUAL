#include "FluidNodes.h"
#include "EmitterEditor.h"
#include "core/Ui.h"
#include "core/anim/AnimUi.h"
#include "core/nodes/CoreNodes.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

const float kEmitterNodeStep = 150.0f; // separación vertical entre nodos Emisor nuevos

float wrap360(float a) {
	a = std::fmod(a, 360.0f);
	return a < 0.0f ? a + 360.0f : a;
}

// Valor que llega por un cable, dentro del rango del parámetro (los ángulos dan la vuelta).
float limit(const SocketDef& s, float v) {
	if (!std::isfinite(v)) v = s.min;
	return s.angle ? wrap360(v) : std::clamp(v, s.min, s.max);
}

NodeValue fromColor(const ofFloatColor& c) {
	return { c.r, c.g, c.b };
}

ofFloatColor toColor(const NodeValue& v) {
	return ofFloatColor(std::clamp(v.x, 0.0f, 1.0f), std::clamp(v.y, 0.0f, 1.0f), std::clamp(v.z, 0.0f, 1.0f));
}

SocketDef param(const char* key, const char* label, const char* section, float min, float max, const char* format, const char* help) {
	SocketDef s = numberSocket(key, label, min, min, max, format, help);
	s.section = section;
	return s;
}

SocketDef angleParam(const char* key, const char* label, const char* section, const char* help) {
	SocketDef s = param(key, label, section, 0.0f, 360.0f, "%.0f°", help);
	s.angle = true;
	return s;
}

SocketDef colorParam(const char* key, const char* label, const char* section, const char* help) {
	SocketDef s = colorSocket(key, label, NodeValue(1.0f), help);
	s.section = section;
	return s;
}

const FluidParamDef* findFluidParam(const std::string& key) {
	for (const auto& p : fluidParamDefs()) {
		if (p.socket.key == key) return &p;
	}
	return nullptr;
}

const EmitterParamDef* findEmitterParam(const std::string& key) {
	for (const auto& p : emitterParamDefs()) {
		if (p.socket.key == key) return &p;
	}
	return nullptr;
}

// Centro del emisor (Punto: su posición; Línea: el centro del segmento).
glm::vec2 emitterCenter(const Emitter& e) {
	return e.type == Emitter::Line ? (e.a + e.b) * 0.5f : e.a;
}

void setEmitterCenter(Emitter& e, const glm::vec2& c) {
	const glm::vec2 d = c - emitterCenter(e);
	e.a += d;
	e.b = e.type == Emitter::Line ? e.b + d : e.a;
}

NodeValue readEmitter(const Emitter& e, const EmitterParamDef& p) {
	Emitter& m = const_cast<Emitter&>(e); // solo lectura
	if (p.number) return NodeValue(*p.number(m));
	if (p.color) return fromColor(*p.color(m));
	const glm::vec2 c = emitterCenter(e);
	return NodeValue(p.socket.key == "x" ? c.x : c.y);
}

void writeEmitter(Emitter& e, const EmitterParamDef& p, const NodeValue& v) {
	if (p.number) {
		*p.number(e) = limit(p.socket, v.x);
	} else if (p.color) {
		*p.color(e) = toColor(v);
	} else {
		glm::vec2 c = emitterCenter(e);
		(p.socket.key == "x" ? c.x : c.y) = std::clamp(v.x, 0.0f, 1.0f);
		setEmitterCenter(e, c);
	}
}

bool emissiveStyle(const FluidParams& f) {
	const auto& pals = fluidPalettes();
	return pals[std::clamp(f.palette, 0, int(pals.size()) - 1)].emissive > 0.5f;
}

}

//--------------------------------------------------------------
const std::vector<FluidParamDef>& fluidParamDefs() {
	static const std::vector<FluidParamDef> defs = [] {
		std::vector<FluidParamDef> d;
		const auto num = [&](SocketDef s, float* (*ref)(FluidParams&)) {
			FluidParamDef p;
			p.socket = s;
			p.number = ref;
			d.push_back(p);
		};
		const auto col = [&](SocketDef s, ofFloatColor* (*ref)(FluidParams&)) {
			FluidParamDef p;
			p.socket = s;
			p.color = ref;
			d.push_back(p);
		};
		col(colorParam("mainColor", "Color principal", "Estilo", "Color del líquido en los estilos de un solo color (Oro líquido, Mercurio, Miel, Lava...)."),
			[](FluidParams& p) { return &p.mainColor; });
		col(colorParam("background", "Fondo", "Estilo", "Color del fondo, detrás del líquido."),
			[](FluidParams& p) { return &p.background; });
		num(angleParam("gravityAngle", "Ángulo", "Gravedad",
				"Hacia dónde cae el líquido: 270° abajo, 90° arriba, 0° derecha, 180° izquierda. "
				"El líquido desaparece por el borde hacia el que cae (salvo con paredes cerradas)."),
			[](FluidParams& p) { return &p.gravityAngle; });
		num(param("gravity", "Fuerza", "Gravedad", 0.0f, 300.0f, "%.0f", "Lo rápido que cae. 0 = flota."),
			[](FluidParams& p) { return &p.gravity; });
		num(param("speed", "Velocidad", "Movimiento", 0.1f, 2.0f, "%.2f", "Velocidad de toda la simulación. 1 = normal; 0,5 = cámara lenta."),
			[](FluidParams& p) { return &p.speed; });
		num(param("viscosity", "Viscosidad", "Movimiento", 0.0f, 3.0f, "%.2f", "Cuánto frena el líquido. Más alto = más espeso."),
			[](FluidParams& p) { return &p.viscosity; });
		num(param("curl", "Remolinos", "Movimiento", 0.0f, 40.0f, "%.1f", "Cuánto se enrosca el líquido en remolinos."),
			[](FluidParams& p) { return &p.curl; });
		num(param("fade", "Desvanecimiento", "Movimiento", 0.0f, 1.5f, "%.2f", "Lo rápido que se borra el color. 0 = se queda para siempre."),
			[](FluidParams& p) { return &p.fade; });
		num(param("shine", "Brillo", "Superficie", 0.0f, 3.0f, "%.2f", "Reflejos de luz sobre el líquido."),
			[](FluidParams& p) { return &p.shine; });
		num(param("relief", "Relieve", "Superficie", 0.0f, 40.0f, "%.1f", "Cuánto volumen parece tener el líquido."),
			[](FluidParams& p) { return &p.relief; });
		num(param("edge", "Grosor del borde", "Superficie", 0.03f, 0.8f, "%.2f", "Lo ancho que es el borde suave del líquido."),
			[](FluidParams& p) { return &p.edge; });
		num(param("metal", "Metalizado", "Superficie", 0.0f, 1.0f, "%.2f", "0 = como plástico; 1 = metal que refleja."),
			[](FluidParams& p) { return &p.metal; });
		num(param("shadow", "Sombra", "Superficie", 0.0f, 0.8f, "%.2f", "Sombra del líquido sobre el fondo."),
			[](FluidParams& p) { return &p.shadow; });
		num(param("inkGain", "Intensidad", "Superficie", 0.1f, 4.0f, "%.2f",
				"Cuánto brilla la tinta. Donde se acumula mucha, el color se aclara hacia el blanco."),
			[](FluidParams& p) { return &p.inkGain; });
		num(param("inkRelief", "Relieve", "Superficie", 0.0f, 2.0f, "%.2f", "Sombreado suave que marca las vetas y los remolinos. 0 = tinta plana."),
			[](FluidParams& p) { return &p.inkRelief; });
		num(param("glow", "Intensidad", "Resplandor", 0.0f, 3.0f, "%.2f",
				"Halo de luz alrededor de lo que más brilla, como el Glow de After Effects. 0 = sin resplandor."),
			[](FluidParams& p) { return &p.glow; });
		num(param("glowRadius", "Radio", "Resplandor", 0.0f, 1.0f, "%.2f", "Lo lejos que llega el halo."),
			[](FluidParams& p) { return &p.glowRadius; });
		num(param("glowThreshold", "Umbral", "Resplandor", 0.0f, 1.0f, "%.2f",
				"Solo brilla lo que es más claro que este valor. Bájalo para que brille más zona."),
			[](FluidParams& p) { return &p.glowThreshold; });
		return d;
	}();
	return defs;
}

const std::vector<EmitterParamDef>& emitterParamDefs() {
	static const std::vector<EmitterParamDef> defs = [] {
		std::vector<EmitterParamDef> d;
		const auto num = [&](SocketDef s, float* (*ref)(Emitter&)) {
			EmitterParamDef p;
			p.socket = s;
			p.number = ref;
			d.push_back(p);
		};
		EmitterParamDef px, py, pc;
		px.socket = param("x", "Posición X", "Lugar", 0.0f, 1.0f, "%.3f", "De izquierda (0) a derecha (1). Con un oscilador, el emisor va y viene.");
		py.socket = param("y", "Posición Y", "Lugar", 0.0f, 1.0f, "%.3f", "De abajo (0) a arriba (1).");
		d.push_back(px);
		d.push_back(py);
		num(angleParam("angle", "Dirección", "Lugar", "Hacia dónde salen las gotas: 0° derecha, 90° arriba, 180° izquierda, 270° abajo."),
			[](Emitter& e) { return &e.angle; });
		num(param("scatter", "Zona", "Lugar", 0.0f, 1.0f, "%.2f", "De dónde sale cada gota o disparo. 0 = del emisor; 1 = de cualquier sitio de la imagen."),
			[](Emitter& e) { return &e.scatter; });
		num(param("wanderAmount", "Recorrido", "Lugar", 0.0f, 1.0f, "%.2f", "Cuánto se balancea el emisor de lado a lado."),
			[](Emitter& e) { return &e.wanderAmount; });
		num(param("wanderSpeed", "Vel. recorrido", "Lugar", 0.0f, 5.0f, "%.2f", "Lo rápido que va y viene el recorrido."),
			[](Emitter& e) { return &e.wanderSpeed; });
		num(param("spread", "Apertura", "Chorro", 0.0f, 360.0f, "%.0f°", "Ancho del chorro. 0° = todas en la misma dirección; 360° = en cualquier dirección."),
			[](Emitter& e) { return &e.spread; });
		num(param("push", "Empuje", "Chorro", 0.0f, kPushReference, "%.0f", "Fuerza con la que sale el líquido (la longitud de la flecha en el visor)."),
			[](Emitter& e) { return &e.push; });
		SocketDef rate = param("rate", "Ritmo", "Chorro", 0.1f, 30.0f, "%.2f",
			"Gotas: cuántas suelta cada segundo. Chorro continuo: cuánto líquido sale (caudal).");
		rate.log = true;
		num(rate, [](Emitter& e) { return &e.rate; });
		num(param("dropSize", "Tamaño", "Chorro", 0.3f, 12.0f, "%.2f", "Tamaño de gota (grosor del chorro en los demás tipos)."),
			[](Emitter& e) { return &e.dropSize; });
		num(param("sizeVariation", "Variación", "Chorro", 0.0f, 1.0f, "%.2f", "0 = todas iguales; 1 = unas mucho más grandes que otras."),
			[](Emitter& e) { return &e.sizeVariation; });
		// Tiempo (en segundos de la línea de tiempo).
		num(param("shotStart", "Empieza a los", "Tiempo", 0.0f, 120.0f, "%.1f s",
				"Segundo en el que empieza: el primer disparo, el disparo único o el chorro. 0 = enseguida."),
			[](Emitter& e) { return &e.shotStart; });
		SocketDef interval = param("interval", "Separación", "Tiempo", 0.05f, 20.0f, "%.2f s",
			"Segundos entre un disparo y el siguiente.");
		interval.log = true;
		num(interval, [](Emitter& e) { return &e.interval; });
		num(param("irregularity", "Irregularidad", "Tiempo", 0.0f, 1.0f, "%.2f",
				"0 = un disparo cada Separación exacta; 1 = entre la mitad y vez y media, al azar."),
			[](Emitter& e) { return &e.irregularity; });
		num(param("shotLength", "Duración", "Tiempo", 0.05f, 2.0f, "%.2f s", "Cuánto dura cada disparo. Más largo = cometa más larga."),
			[](Emitter& e) { return &e.shotLength; });
		num(param("streamLength", "Duración", "Tiempo", 0.0f, 120.0f, "%.1f s", "Cuánto tiempo sale el chorro. 0 = sin fin."),
			[](Emitter& e) { return &e.streamLength; });
		pc.socket = colorParam("color", "Color", "Color", "Color de las gotas (estilos que tiñen cada gota: Iridiscente, Perla, Tinta luminosa).");
		pc.color = [](Emitter& e) { return &e.color; };
		d.push_back(pc);
		num(param("hueStep", "Paso de color", "Color", 0.0f, 360.0f, "%.0f°", "Cuánto gira el tono en cada gota o disparo (modo de color Rueda)."),
			[](Emitter& e) { return &e.hueStep; });
		return d;
	}();
	return defs;
}

std::string emitterParamLabel(const Emitter& e, const std::string& key, bool shortForm) {
	const int m = e.mode;
	if (key == "rate") return m == Emitter::Stream ? "Caudal" : shortForm ? "Gotas/s" : "Gotas por segundo";
	if (key == "dropSize") return m == Emitter::Drops ? (shortForm ? "Tamaño" : "Tamaño de gota") : "Grosor";
	if (key == "push") return m == Emitter::Single ? "Fuerza" : "Empuje";
	if (key == "shotStart") {
		if (m == Emitter::Shots) return "Primer disparo";
		if (m == Emitter::Single) return "Momento";
		return "Empieza a los";
	}
	if (key == "sizeVariation" && !shortForm) return m == Emitter::Drops ? "Variación tamaño" : "Variación grosor";
	return "";
}

bool emitterParamUsed(const Emitter& e, const std::string& key) {
	const int m = e.mode;
	if (key == "rate") return m == Emitter::Drops || m == Emitter::Stream;
	if (key == "sizeVariation") return m == Emitter::Drops || m == Emitter::Shots;
	if (key == "shotStart") return m != Emitter::Drops;
	if (key == "interval" || key == "irregularity") return m == Emitter::Shots;
	if (key == "shotLength") return m == Emitter::Shots || m == Emitter::Single;
	if (key == "streamLength") return m == Emitter::Stream;
	if (key == "scatter") return m != Emitter::Stream;
	if (key == "hueStep") return e.colorMode == Emitter::WheelColor;
	return true;
}

//--------------------------------------------------------------
std::vector<NodeType> fluidNodeTypes() {
	std::vector<NodeType> types;
	{
		NodeType t;
		t.key = "fluid";
		t.label = "Fluido";
		t.category = "Generador";
		t.help = "La simulación de líquido. Conecta emisores a «Emisores» y su Imagen a la Salida.";
		t.width = 205.0f;
		t.unique = true;
		t.addable = false;
		SocketDef emitters;
		emitters.key = "emitters";
		emitters.label = "Emisores";
		emitters.kind = SocketKind::Emitter;
		emitters.multi = true;
		emitters.help = "Los emisores que sueltan líquido. Admite varios cables.";
		t.inputs.push_back(emitters);
		for (const auto& p : fluidParamDefs()) t.inputs.push_back(p.socket);
		t.outputs = { outputSocket("image", "Imagen", SocketKind::Image) };
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "emitter";
		t.label = "Emisor";
		t.category = "Generador";
		t.help = "Un emisor del visor. Conecta su salida a Fluido › Emisores para que suelte líquido.";
		t.width = 190.0f;
		t.addable = false; // se añade con las entradas Gotas, Chorro continuo, Disparos y Disparo único
		// Tipo: vive en el emisor (FluidNodeHost::getOption). Cambiarlo conserva todo lo demás.
		OptionDef mode;
		mode.key = "mode";
		mode.label = "Tipo";
		for (int m : emitterModeOrder()) mode.items.push_back(emitterModeLabel(m));
		mode.help = "Gotas: gotas sueltas sin parar. Chorro continuo: sale seguido, como una manguera. "
			"Disparos: un chorro rápido cada cierto tiempo. Disparo único: un solo golpe de líquido.";
		t.options.push_back(mode);
		for (const auto& p : emitterParamDefs()) t.inputs.push_back(p.socket);
		t.outputs = { outputSocket("emitter", "Emisor", SocketKind::Emitter) };
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "output";
		t.label = "Salida";
		t.category = "Salida";
		t.help = "Lo que se ve en el visor y lo que se exporta.";
		t.width = 125.0f;
		t.unique = true;
		t.addable = false;
		SocketDef image = outputSocket("image", "Imagen", SocketKind::Image);
		t.inputs = { image };
		types.push_back(t);
	}
	return types;
}

//--------------------------------------------------------------
bool FluidDrive::isDriven(const std::string& key) const {
	return driven.count(key) > 0;
}

bool FluidDrive::isDriven(uint32_t seed, const std::string& key) const {
	const auto it = emitterDriven.find(seed);
	return it != emitterDriven.end() && it->second.count(key) > 0;
}

bool FluidDrive::isActive(uint32_t seed) const {
	return active.count(seed) > 0;
}

const Emitter* FluidDrive::emitter(uint32_t seed) const {
	for (const auto& e : live.emitters) {
		if (e.seed == seed) return &e;
	}
	return nullptr;
}

FluidDrive evaluateFluid(const NodeGraph& g, const NodeRegistry& reg, const FluidParams& base, const EvalContext& ctx) {
	FluidDrive d;
	d.live = base;
	NodeEval ev(g, reg, ctx);
	const Node* fluid = g.findType("fluid");
	const Node* out = g.findType("output");
	d.imageConnected = false;
	if (fluid && out) {
		const Link* l = ev.activeLink(*out, "image");
		d.imageConnected = l && l->fromNode == fluid->id;
	}
	if (fluid && !fluid->muted) {
		for (const auto& p : fluidParamDefs()) {
			if (!ev.activeLink(*fluid, p.socket.key)) continue;
			const NodeValue v = ev.input(*fluid, p.socket);
			if (p.number) *p.number(d.live) = limit(p.socket, v.x);
			else if (p.color) *p.color(d.live) = toColor(v);
			d.driven.insert(p.socket.key);
		}
		for (const Link* l : g.linksInto(fluid->id, "emitters")) {
			const Node* en = g.find(l->fromNode);
			if (en && en->type == "emitter" && !en->muted) d.active.insert(en->bound);
		}
	}
	for (auto& e : d.live.emitters) {
		if (const Node* en = g.findBound("emitter", e.seed)) {
			for (const auto& p : emitterParamDefs()) {
				if (!ev.activeLink(*en, p.socket.key)) continue;
				writeEmitter(e, p, ev.input(*en, p.socket));
				d.emitterDriven[e.seed].insert(p.socket.key);
			}
		}
		// Un emisor sin conectar al Fluido no suelta líquido.
		if (!d.active.count(e.seed)) e.enabled = false;
	}
	return d;
}

bool syncFluidGraph(NodeGraph& g, const FluidParams& f) {
	bool changed = false;
	// Solo un Fluido y una Salida.
	for (const char* type : { "fluid", "output" }) {
		std::vector<int> extra;
		bool first = true;
		for (const auto& n : g.nodes) {
			if (n.type != type) continue;
			if (first) first = false;
			else extra.push_back(n.id);
		}
		for (int id : extra) {
			g.remove(id);
			changed = true;
		}
	}
	if (!g.findType("fluid")) {
		const Node* out = g.findType("output");
		g.add("fluid", out ? out->pos - glm::vec2(280.0f, 0.0f) : glm::vec2(0.0f));
		changed = true;
	}
	const int fluidId = g.findType("fluid")->id;
	const glm::vec2 fluidPos = g.findType("fluid")->pos;
	if (!g.findType("output")) {
		const int outId = g.add("output", fluidPos + glm::vec2(280.0f, 0.0f)).id;
		g.links.push_back({ fluidId, "image", outId, "image" });
		changed = true;
	}

	// Un nodo Emisor por emisor, y ninguno de emisores que ya no existen.
	std::set<uint32_t> seeds;
	for (const auto& e : f.emitters) seeds.insert(e.seed);
	std::set<uint32_t> seen;
	std::vector<int> stale;
	for (const auto& n : g.nodes) {
		if (n.type == "emitter" && (!seeds.count(n.bound) || !seen.insert(n.bound).second)) stale.push_back(n.id);
	}
	for (int id : stale) {
		g.remove(id);
		changed = true;
	}
	bool any = false;
	float y = fluidPos.y;
	for (const auto& n : g.nodes) {
		if (n.type != "emitter") continue;
		y = any ? std::max(y, n.pos.y + kEmitterNodeStep) : n.pos.y + kEmitterNodeStep;
		any = true;
	}
	for (const auto& e : f.emitters) {
		if (g.findBound("emitter", e.seed)) continue;
		Node& n = g.add("emitter", { fluidPos.x - 250.0f, y });
		n.bound = e.seed;
		g.links.push_back({ n.id, "emitter", fluidId, "emitters" });
		y += kEmitterNodeStep;
		changed = true;
	}
	changed |= g.removeDanglingLinks();
	return changed;
}

//--------------------------------------------------------------
bool fluidParamWidget(const char* key, FluidParams& f, const FluidDrive& d) {
	const FluidParamDef* p = findFluidParam(key);
	if (!p) return false;
	const SocketDef& s = p->socket;
	const std::string label = s.label + "##" + s.key;
	const bool driven = d.isDriven(s.key);
	FluidParams& live = const_cast<FluidParams&>(d.live); // solo lectura
	bool changed = false;
	// Rombo de keyframe a la izquierda (el dial de los ángulos ocupa casi dos filas).
	animBegin(fluidPath(s.key), s.angle ? ImGui::GetFrameHeight() * 1.9f : 0.0f);
	if (p->color) {
		if (driven) {
			ofFloatColor c = *p->color(live);
			beginDriven();
			colorEdit(label.c_str(), c);
			endDriven();
		} else {
			changed = colorEdit(label.c_str(), *p->color(f));
		}
	} else if (s.angle) {
		// El (?) lo dibuja el dial, a la altura de su casilla.
		if (driven) {
			float v = *p->number(live);
			beginDriven();
			angleDial(label.c_str(), v, s.help.empty() ? nullptr : s.help.c_str());
			endDriven();
		} else {
			changed = angleDial(label.c_str(), *p->number(f), s.help.c_str());
		}
		animEnd();
		return changed;
	} else {
		const ImGuiSliderFlags flags = s.log ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None;
		if (driven) {
			float v = *p->number(live);
			beginDriven();
			ImGui::SliderFloat(label.c_str(), &v, s.min, s.max, s.format.c_str(), flags);
			endDriven();
		} else {
			changed = ImGui::SliderFloat(label.c_str(), p->number(f), s.min, s.max, s.format.c_str(), flags);
		}
	}
	animEnd();
	if (!s.help.empty()) help(s.help.c_str());
	return changed;
}

//--------------------------------------------------------------
std::string fluidPath(const std::string& key) {
	return "fluid." + key;
}

std::string emitterPath(uint32_t seed, const std::string& key) {
	return "emitter." + std::to_string(seed) + "." + key;
}

bool emitterPathSeed(const std::string& path, uint32_t& seed) {
	const std::string prefix = "emitter.";
	if (path.compare(0, prefix.size(), prefix) != 0) return false;
	const size_t dot = path.find('.', prefix.size());
	if (dot == std::string::npos || dot == prefix.size()) return false;
	try {
		seed = uint32_t(std::stoul(path.substr(prefix.size(), dot - prefix.size())));
	} catch (...) {
		return false;
	}
	return true;
}

namespace {

// "fluid.glow" -> definición del parámetro del fluido.
const FluidParamDef* fluidDefOf(const std::string& path) {
	const std::string prefix = "fluid.";
	if (path.compare(0, prefix.size(), prefix) != 0) return nullptr;
	return findFluidParam(path.substr(prefix.size()));
}

}

Emitter* FluidAnimHost::emitter(const std::string& path, std::string& key) const {
	uint32_t seed = 0;
	if (!emitterPathSeed(path, seed)) return nullptr;
	key = path.substr(path.find('.', 8) + 1);
	for (auto& e : f.emitters) {
		if (e.seed == seed) return &e;
	}
	return nullptr;
}

bool FluidAnimHost::read(const std::string& path, NodeValue& out) const {
	if (const FluidParamDef* p = fluidDefOf(path)) {
		if (p->number) out = NodeValue(*p->number(f));
		else out = fromColor(*p->color(f));
		return true;
	}
	std::string key;
	Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return false;
	out = readEmitter(*e, *p);
	return true;
}

bool FluidAnimHost::write(const std::string& path, const NodeValue& v) {
	if (const FluidParamDef* p = fluidDefOf(path)) {
		if (p->number) *p->number(f) = limit(p->socket, v.x);
		else *p->color(f) = toColor(v);
		return true;
	}
	std::string key;
	Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return false;
	writeEmitter(*e, *p, v);
	return true;
}

std::string FluidAnimHost::group(const std::string& path) const {
	if (fluidDefOf(path)) return "Fluido";
	std::string key;
	const Emitter* e = emitter(path, key);
	return e ? e->name : "?";
}

std::string FluidAnimHost::label(const std::string& path) const {
	if (const FluidParamDef* p = fluidDefOf(path)) return p->socket.section + " / " + p->socket.label;
	std::string key;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return path;
	const std::string own = emitterParamLabel(*e, key, false);
	return own.empty() ? p->socket.label : own;
}

int FluidAnimHost::order(const std::string& path) const {
	if (const FluidParamDef* p = fluidDefOf(path)) return int(p - fluidParamDefs().data());
	std::string key;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return 1 << 30;
	return 1000 * (int(e - f.emitters.data()) + 1) + int(p - emitterParamDefs().data());
}

bool FluidAnimHost::isColor(const std::string& path) const {
	if (const FluidParamDef* p = fluidDefOf(path)) return p->color != nullptr;
	std::string key;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	return p && p->color != nullptr;
}

std::string FluidAnimHost::format(const std::string& path) const {
	if (const FluidParamDef* p = fluidDefOf(path)) return p->socket.format;
	std::string key;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	return p ? p->socket.format : "%.2f";
}

//--------------------------------------------------------------
FluidNodeHost::FluidNodeHost(FluidParams& fp, EmitterEditor& ed, float asp)
	: f(fp), editor(ed), aspect(asp) {
}

Emitter* FluidNodeHost::emitterOf(const Node& n) const {
	if (n.type != "emitter") return nullptr;
	for (auto& e : f.emitters) {
		if (e.seed == n.bound) return &e;
	}
	return nullptr;
}

bool FluidNodeHost::getValue(const Node& n, const SocketDef& s, NodeValue& out) const {
	if (n.type == "fluid") {
		const FluidParamDef* p = findFluidParam(s.key);
		if (!p) return false;
		if (p->number) out = NodeValue(*p->number(f));
		else if (p->color) out = fromColor(*p->color(f));
		return true;
	}
	if (n.type == "emitter") {
		const EmitterParamDef* p = findEmitterParam(s.key);
		const Emitter* e = emitterOf(n);
		if (!p || !e) return false;
		out = readEmitter(*e, *p);
		return true;
	}
	return false;
}

bool FluidNodeHost::setValue(Node& n, const SocketDef& s, const NodeValue& v) {
	if (n.type == "fluid") {
		const FluidParamDef* p = findFluidParam(s.key);
		if (!p) return false;
		if (p->number) *p->number(f) = limit(s, v.x);
		else if (p->color) *p->color(f) = toColor(v);
		return true;
	}
	if (n.type == "emitter") {
		const EmitterParamDef* p = findEmitterParam(s.key);
		Emitter* e = emitterOf(n);
		if (!p || !e) return false;
		writeEmitter(*e, *p, v);
		return true;
	}
	return false;
}

std::string FluidNodeHost::title(const Node& n, const NodeType& t) const {
	if (const Emitter* e = emitterOf(n)) return e->enabled ? e->name : e->name + "  (oculto)";
	return t.label;
}

std::string FluidNodeHost::label(const Node& n, const SocketDef& s) const {
	if (const Emitter* e = emitterOf(n)) {
		const std::string own = emitterParamLabel(*e, s.key, true);
		if (!own.empty()) return own;
	}
	return s.label;
}

bool FluidNodeHost::inputVisible(const Node& n, const SocketDef& s) const {
	if (const Emitter* e = emitterOf(n)) return emitterParamUsed(*e, s.key);
	if (n.type == "fluid") {
		// La superficie depende del estilo: Tinta luminosa tiene Intensidad y Relieve; los demás, el material.
		const bool ink = emissiveStyle(f);
		if (s.key == "inkGain" || s.key == "inkRelief") return ink;
		if (s.key == "shine" || s.key == "relief" || s.key == "edge" || s.key == "metal" || s.key == "shadow") return !ink;
	}
	return true;
}

bool FluidNodeHost::getOption(const Node& n, const OptionDef& o, int& out) const {
	const Emitter* e = emitterOf(n);
	if (!e || o.key != "mode") return false;
	const auto& order = emitterModeOrder();
	out = int(std::find(order.begin(), order.end(), e->mode) - order.begin());
	return true;
}

bool FluidNodeHost::setOption(Node& n, const OptionDef& o, int v) {
	Emitter* e = emitterOf(n);
	if (!e || o.key != "mode") return false;
	const auto& order = emitterModeOrder();
	e->mode = order[std::clamp(v, 0, int(order.size()) - 1)];
	return true;
}

bool FluidNodeHost::canDelete(const Node& n) const {
	return n.type != "fluid" && n.type != "output";
}

void FluidNodeHost::onDelete(const Node& n) {
	if (n.type == "emitter") editor.remove(f, n.bound); // borrar el nodo Emisor borra el emisor
}

bool FluidNodeHost::canDuplicate(const Node& n) const {
	return n.type != "fluid" && n.type != "output";
}

void FluidNodeHost::onDuplicated(NodeGraph& g, int sourceId, int copyId) {
	Node* copy = g.find(copyId);
	if (!copy || copy->type != "emitter") return;
	// Duplicar un nodo Emisor duplica el emisor (como Mayús+D en el visor) y lo conecta al Fluido.
	copy->bound = editor.duplicate(f, copy->bound);
	const Node* fluid = g.findType("fluid");
	if (copy->bound && fluid) g.links.push_back({ copyId, "emitter", fluid->id, "emitters" });
}

void FluidNodeHost::onSelect(const Node& n) {
	if (n.type == "emitter") editor.select(f, n.bound); // también se selecciona en el visor y en Propiedades
}

int FluidNodeHost::addEmitter(NodeGraph& g, glm::vec2 pos, int mode, int shape) {
	editor.add(f, mode, shape, { 0.5f, 0.5f }, aspect);
	const uint32_t seed = f.emitters.back().seed;
	Node& n = g.add("emitter", pos);
	n.bound = seed;
	const int id = n.id;
	if (const Node* fluid = g.findType("fluid")) g.links.push_back({ id, "emitter", fluid->id, "emitters" });
	return id;
}

std::vector<NodeHost::AddEntry> FluidNodeHost::addEntries() {
	std::vector<AddEntry> entries;
	for (const auto& k : emitterAddKinds()) {
		const int mode = k.mode, shape = k.shape;
		entries.push_back({ "Generador", k.label, std::string(k.help) + " Sale en el centro de la imagen, ya conectado al Fluido.",
			[this, mode, shape](NodeGraph& g, glm::vec2 p) { return addEmitter(g, p, mode, shape); } });
	}
	return entries;
}

}
