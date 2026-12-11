#include "FluidNodes.h"
#include "EmitterEditor.h"
#include "core/Ui.h"
#include "core/anim/AnimUi.h"
#include "core/nodes/CoreNodes.h"
#include "modules/path/PenPath.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace gv {

namespace {

const float kEmitterNodeStep = 150.0f; // separación vertical entre nodos Emisor nuevos
const float kFluidNodeStep = 260.0f;   // y entre nodos Fluido

// Valor que se pone en un parámetro (a mano, con keyframes o por un cable), dentro de su rango. Los ángulos guardan
// sus vueltas, como la Rotación de After Effects: de 90° a 450° hay una vuelta entera.
float limit(const SocketDef& s, float v) {
	if (!std::isfinite(v)) v = s.min;
	return s.angle ? limitAngle(v) : std::clamp(v, s.min, s.max);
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

SocketDef backgroundSocket() {
	return colorSocket("background", "Fondo", NodeValue(0.0f),
		"Color del fondo de la composición, detrás de todos los Fluidos. "
		"Cuando la composición es una capa de la composición general, el fondo no sale (como en After Effects).");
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

const SphereParamDef* findSphereParam(const std::string& key) {
	for (const auto& p : sphereParamDefs()) {
		if (p.socket.key == key) return &p;
	}
	return nullptr;
}

const char* const kOutputCategory = "Opciones de salida";
const char* const kEffectsCategory = "Efectos";

// Entrada de cables sin valor propio (emisores, imágenes), que admite varios.
SocketDef multiSocket(const char* key, const char* label, SocketKind kind, const char* help) {
	SocketDef s = outputSocket(key, label, kind);
	s.multi = true;
	s.help = help;
	return s;
}

// Salida verde «Imagen» de los nodos de Efectos: deja pasar la imagen de los Fluidos que toca el efecto.
SocketDef effectImageSocket(const char* help) {
	SocketDef s = outputSocket("image", "Imagen", SocketKind::Image);
	s.help = help;
	return s;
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
		// La x puede salirse un poco: con «Unir bordes» (Envolver 360°) un emisor cruza el borde y sigue por el otro lado.
		if (p.socket.key == "x") c.x = std::clamp(v.x, -1.0f, 2.0f);
		else c.y = std::clamp(v.x, 0.0f, 1.0f);
		setEmitterCenter(e, c);
	}
}

// Número que sigue a "prefijo." en una ruta ("fluid.2.glow" -> 2 y "glow"). false si no encaja.
bool pathId(const std::string& path, const std::string& prefix, uint32_t& id, std::string& key) {
	if (path.compare(0, prefix.size(), prefix) != 0) return false;
	const size_t dot = path.find('.', prefix.size());
	if (dot == std::string::npos || dot == prefix.size()) return false;
	try {
		id = uint32_t(std::stoul(path.substr(prefix.size(), dot - prefix.size())));
	} catch (...) {
		return false;
	}
	key = path.substr(dot + 1);
	return true;
}

std::vector<std::string> paletteNames() {
	std::vector<std::string> names;
	for (const auto& p : fluidPalettes()) names.push_back(p.name);
	return names;
}

const char* const kQualities[] = { "Normal", "Alta", "Máxima", "Ultra" };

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
		num(param("shadow", "Sombra", "Superficie", 0.0f, 0.8f, "%.2f", "Sombra del líquido sobre lo que hay debajo."),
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
		// Cometa: la bola (su Tamaño es dropSize, que en la Cometa va en esta sección) y su estela.
		num(param("ballAmount", "Intensidad", "Bola", 0.0f, 3.0f, "%.2f", "Lo que brilla la bola. 0 = no se ve la bola, solo su estela."),
			[](Emitter& e) { return &e.ballAmount; });
		num(param("drag", "Arrastre", "Bola", 0.0f, 1.0f, "%.2f",
				"Cuánto se lleva la bola el líquido que toca: hace remolinos detrás de ella. 0 = lo atraviesa sin moverlo."),
			[](Emitter& e) { return &e.drag; });
		num(param("trailAmount", "Estela", "Estela", 0.0f, 3.0f, "%.2f", "Cuánta tinta deja la bola al moverse. Cuanto más rápido va, más."),
			[](Emitter& e) { return &e.trailAmount; });
		num(param("trailWidth", "Ancho", "Estela", 0.05f, 2.0f, "%.2f", "Ancho de la estela (1 = como la bola). Al ir más rápido se ensancha hasta este ancho."),
			[](Emitter& e) { return &e.trailWidth; });
		num(param("trailMinSpeed", "Vel. mínima", "Estela", 0.0f, 2.0f, "%.2f",
				"Más despacio que esto, la bola no deja estela. En altos de imagen por segundo: 1 = cruza la imagen de arriba abajo en un segundo."),
			[](Emitter& e) { return &e.trailMinSpeed; });
		num(param("trailMaxSpeed", "Vel. máxima", "Estela", 0.05f, 5.0f, "%.2f",
				"A esta velocidad (o más) la estela sale con toda su fuerza y el color llega al Color rápido."),
			[](Emitter& e) { return &e.trailMaxSpeed; });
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
		pc.socket = colorParam("color", "Color", "Color", "Color del líquido que suelta este emisor (en todos los estilos).");
		pc.color = [](Emitter& e) { return &e.color; };
		d.push_back(pc);
		EmitterParamDef pc2;
		pc2.socket = colorParam("color2", "Color rápido", "Color",
			"Cometa con el modo de color «Según velocidad»: el color de la bola y de la estela a la Velocidad máxima "
			"(despacio, el Color).");
		pc2.color = [](Emitter& e) { return &e.color2; };
		d.push_back(pc2);
		num(param("hueStep", "Paso de color", "Color", 0.0f, 360.0f, "%.0f°", "Cuánto gira el tono en cada gota o disparo (modo de color Rueda)."),
			[](Emitter& e) { return &e.hueStep; });
		return d;
	}();
	return defs;
}

const std::vector<SphereParamDef>& sphereParamDefs() {
	static const std::vector<SphereParamDef> defs = [] {
		std::vector<SphereParamDef> d;
		const auto num = [&](SocketDef s, float* (*ref)(SphereSettings&)) {
			SphereParamDef p;
			p.socket = s;
			p.number = ref;
			d.push_back(p);
		};
		num(angleParam("turn", "Giro", "Esfera",
				"Hacia dónde mira el centro de la composición, dando la vuelta a la esfera: 0° = al frente (el centro de "
				"la imagen equirectangular), 90° = a la derecha, 180° = detrás. Animado, el contenido gira alrededor de la esfera."),
			[](SphereSettings& s) { return &s.turn; });
		num(param("latitude", "Latitud", "Esfera", -90.0f, 90.0f, "%.0f°",
				"Altura del centro de la composición: 0° = el ecuador, 90° = arriba del todo (polo norte), -90° = abajo."),
			[](SphereSettings& s) { return &s.latitude; });
		num(param("height", "Alto", "Esfera", 5.0f, 180.0f, "%.0f°",
				"Cuánto cubre de arriba abajo. 180° = de polo a polo. Menos deja los polos con el color de fondo (allí todo "
				"se aprieta). Para que no se deforme: 360° × alto ÷ ancho de la Salida (180° con una salida 2:1)."),
			[](SphereSettings& s) { return &s.height; });
		num(param("width", "Ancho", "Esfera", 1.0f, 170.0f, "%.0f°",
				"Ancho del plano en grados (el campo de visión). El alto sale de la proporción de la composición."),
			[](SphereSettings& s) { return &s.width; });
		num(param("roll", "Rotación", "Esfera", -180.0f, 180.0f, "%.0f°", "Gira el plano sobre sí mismo."),
			[](SphereSettings& s) { return &s.roll; });
		num(param("tilt", "Inclinación", "Esfera", 0.0f, 180.0f, "%.0f°",
				"Hacia dónde apunta el centro del domo: 0° = arriba del todo (polo norte), 90° = al frente (con el Giro), "
				"180° = abajo."),
			[](SphereSettings& s) { return &s.tilt; });
		num(param("aperture", "Apertura", "Esfera", 5.0f, 360.0f, "%.0f°",
				"Cuánto cubre el domo: 180° = media esfera, 360° = la esfera entera (el borde de la composición llega al "
				"polo de abajo)."),
			[](SphereSettings& s) { return &s.aperture; });
		return d;
	}();
	return defs;
}

bool sphereParamUsed(const SphereSettings& s, const std::string& key) {
	if (key == "latitude") return s.shape != SphereSettings::Dome;
	if (key == "height") return s.shape == SphereSettings::Wrap;
	if (key == "width" || key == "roll") return s.shape == SphereSettings::Plane;
	if (key == "tilt" || key == "aperture") return s.shape == SphereSettings::Dome;
	return true;
}

bool isOutputType(const std::string& type) {
	return type == "output" || type == "outputEquirect";
}

const Node* findOutput(const NodeGraph& g) {
	for (const auto& n : g.nodes) {
		if (isOutputType(n.type)) return &n;
	}
	return nullptr;
}

Node* findOutput(NodeGraph& g) {
	for (auto& n : g.nodes) {
		if (isOutputType(n.type)) return &n;
	}
	return nullptr;
}

bool compEquirect(const Composition& c) {
	const Node* out = findOutput(c.graph);
	return out && out->type == "outputEquirect";
}

int setOutputKind(Composition& c, bool equirect, glm::vec2 pos) {
	NodeGraph& g = c.graph;
	const std::string type = equirect ? "outputEquirect" : "output";
	const Node* old = findOutput(g);
	if (old && old->type == type) return old->id;
	const int oldId = old ? old->id : 0;
	const int id = g.add(type, pos).id; // old deja de valer
	// Sus cables pasan al nodo nuevo (Imagen y Fondo; los de la esfera solo si el nuevo los tiene).
	for (auto& l : g.links) {
		if (l.toNode == oldId) l.toNode = id;
	}
	if (!equirect) {
		g.links.erase(std::remove_if(g.links.begin(), g.links.end(), [&](const Link& l) {
			return l.toNode == id && l.toSocket != "image" && l.toSocket != "background";
		}), g.links.end());
	}
	if (oldId) g.remove(oldId);
	return id;
}

int switchOutput(Composition& c, bool equirect, glm::vec2 pos, std::string& message) {
	const bool was = compEquirect(c);
	const int id = setOutputKind(c, equirect, pos);
	if (was == equirect) return id;
	if (!equirect) {
		message = "Salida normal: la composición se ve y se exporta plana.";
		return id;
	}
	message = "Salida equirectangular: en el visor, «Vista» cambia entre Plano, Equirectangular y Esfera.";
	// Envolver 360°: los bordes izquierdo y derecho se juntan detrás; unidos, no se nota la costura.
	if (c.sphere.shape == SphereSettings::Wrap) {
		bool any = false;
		for (auto& f : c.fluids) {
			any |= !f.wrapX;
			f.wrapX = true;
		}
		if (any) message += " «Unir bordes» activado en los Fluidos para que no se vea la costura de detrás.";
	}
	return id;
}

std::string emitterParamLabel(const Emitter& e, const std::string& key, bool shortForm) {
	const int m = e.mode;
	if (m == Emitter::Comet) {
		if (key == "dropSize") return shortForm ? "Tamaño" : "Tamaño de la bola";
		if (key == "angle") return shortForm ? "" : "Dirección del recorrido";
	}
	if (!shortForm) {
		if (key == "ballAmount") return "Intensidad de la bola";
		if (key == "trailWidth") return "Ancho de la estela";
		if (key == "trailMinSpeed") return "Velocidad mínima";
		if (key == "trailMaxSpeed") return "Velocidad máxima";
	}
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
	const bool comet = m == Emitter::Comet;
	if (key == "ballAmount" || key == "drag" || key == "trailAmount" || key == "trailWidth" || key == "trailMinSpeed"
		|| key == "trailMaxSpeed") {
		return comet;
	}
	if (key == "color2") return comet && e.colorMode == Emitter::SpeedColor;
	if (key == "spread" || key == "push") return !comet;
	if (key == "rate") return m == Emitter::Drops || m == Emitter::Stream;
	if (key == "sizeVariation") return m == Emitter::Drops || m == Emitter::Shots;
	if (key == "shotStart") return m != Emitter::Drops && !comet;
	if (key == "interval" || key == "irregularity") return m == Emitter::Shots;
	if (key == "shotLength") return m == Emitter::Shots || m == Emitter::Single;
	if (key == "streamLength") return m == Emitter::Stream;
	if (key == "scatter") return m != Emitter::Stream && !comet;
	if (key == "hueStep") return e.colorMode == Emitter::WheelColor;
	return true;
}

std::string emitterParamSection(const Emitter& e, const std::string& key, const std::string& section) {
	// La Cometa no tiene chorro: su Tamaño es el de la bola.
	if (e.mode == Emitter::Comet && key == "dropSize") return "Bola";
	return section;
}

//--------------------------------------------------------------
std::vector<NodeType> fluidNodeTypes() {
	std::vector<NodeType> types;
	{
		NodeType t;
		t.key = "fluid";
		t.label = "Fluido";
		t.category = "Generador";
		t.help = "Una simulación de líquido con su textura. Conecta emisores a «Emisores» y su Imagen a la Salida "
			"(o a Mezclar imágenes, para juntarlo con otro Fluido).";
		t.width = 205.0f;
		t.addable = false; // se añade con la entrada «Fluido» del host (crea también sus ajustes)
		OptionDef style;
		style.key = "palette";
		style.label = "Estilo";
		style.items = paletteNames();
		style.help = "La textura del líquido. El color lo pone cada emisor.";
		t.options.push_back(style);
		OptionDef quality;
		quality.key = "quality";
		quality.label = "Calidad";
		quality.items = { kQualities[0], kQualities[1], kQualities[2], kQualities[3] };
		quality.help = "Resolución de la simulación: remolinos más finos y más trabajo para la tarjeta gráfica.";
		t.options.push_back(quality);
		SocketDef emitters;
		emitters.key = "emitters";
		emitters.label = "Emisores";
		emitters.kind = SocketKind::Emitter;
		emitters.multi = true;
		emitters.help = "Los emisores que sueltan líquido en este Fluido. Admite varios cables.";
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
		t.help = "Un emisor del visor. Conecta su salida a Fluido › Emisores para que suelte líquido en ese Fluido.";
		t.width = 190.0f;
		t.addable = false; // se añade con las entradas Gotas, Chorro continuo, Disparos, Disparo único y Cometa
		// Tipo: vive en el emisor (CompNodeHost::getOption). Cambiarlo conserva todo lo demás.
		OptionDef mode;
		mode.key = "mode";
		mode.label = "Tipo";
		for (int m : emitterModeOrder()) mode.items.push_back(emitterModeLabel(m));
		mode.help = "Gotas: gotas sueltas sin parar. Chorro continuo: sale seguido, como una manguera. "
			"Disparos: un chorro rápido cada cierto tiempo. Disparo único: un solo golpe de líquido. "
			"Cometa: una bola que se mueve y deja una estela según lo rápido que va.";
		t.options.push_back(mode);
		for (const auto& p : emitterParamDefs()) t.inputs.push_back(p.socket);
		t.outputs = { outputSocket("emitter", "Emisor", SocketKind::Emitter) };
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "mixImage";
		t.label = "Mezclar imágenes";
		t.category = "Composición";
		t.help = "Junta dos imágenes, como el nodo Mix de Blender o dos capas de After Effects: «Encima» se pone sobre "
			"«Fondo» con su modo de fusión y su opacidad.";
		t.width = 170.0f;
		OptionDef blend;
		blend.key = "blend";
		blend.label = "Fusión";
		blend.items = blendModeNames();
		blend.help = blendModeHelp();
		t.options.push_back(blend);
		SocketDef a = outputSocket("a", "Fondo", SocketKind::Image);
		a.help = "La imagen de abajo.";
		SocketDef b = outputSocket("b", "Encima", SocketKind::Image);
		b.help = "La imagen que se pone encima.";
		t.inputs = { a, b, numberSocket("opacity", "Opacidad", 1.0f, 0.0f, 1.0f, "%.2f",
			"Cuánto se ve la imagen de encima. 0 = nada; 1 = entera.") };
		t.outputs = { outputSocket("image", "Imagen", SocketKind::Image) };
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "explosion";
		t.label = "Explosión";
		t.category = kEffectsCategory;
		t.help = "Conecta su salida a la Apertura de un Emisor (sección Chorro): cada disparo, gota o chorro de ese emisor "
			"sale en muchos rayos a la vez, en todas las direcciones (o en abanico, con menos Apertura). Con Disparo único "
			"es una sola explosión en su Momento; con Disparos, una cada Separación. El Empuje, el Grosor, la Duración y el "
			"color son los del emisor: con color Al azar cada rayo es de un color y con Rueda los rayos dan la vuelta a la "
			"rueda de color. La Cometa no explota. Su salida Imagen deja pasar la imagen del Fluido donde explota, para "
			"llevarla a la Salida o a Mezclar imágenes.";
		t.width = 180.0f;
		SocketDef rays = numberSocket("rays", "Rayos", 12.0f, 3.0f, float(kMaxBurstRays), "%.0f", "Cuántos chorros salen a la vez.");
		SocketDef spread = numberSocket("spread", "Apertura", 360.0f, 0.0f, 360.0f, "%.0f°",
			"360° = en todas las direcciones. Menos = un abanico centrado en la Dirección del emisor.");
		SocketDef shock = numberSocket("shock", "Onda expansiva", 1.0f, 0.0f, 3.0f, "%.2f",
			"Empujón hacia fuera en el momento de la explosión, que aparta el líquido que haya alrededor. 0 = sin onda.");
		SocketDef irregularity = numberSocket("irregularity", "Irregularidad", 0.3f, 0.0f, 1.0f, "%.2f",
			"0 = rayos iguales y repartidos por igual. 1 = cada rayo con su dirección, su fuerza y su largo, al azar.");
		t.inputs = { rays, spread, shock, irregularity };
		t.outputs = { outputSocket("explosion", "Explosión", SocketKind::Float), effectImageSocket(
			"La imagen del Fluido donde suelta líquido el emisor que explota. Llévala a la Salida o a Mezclar imágenes.") };
		// Lo que sale por el cable es la Apertura de la explosión: la que recibe el emisor.
		t.eval = [](const EvalContext&, const Node&, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			out[0] = NodeValue(in[1].x);
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "collision";
		t.label = "Colisión";
		t.category = kEffectsCategory;
		t.help = "El líquido de lo que conectes aquí choca en vez de atravesarse: se frena, se aparta y se abre de lado. "
			"Conecta la salida de dos o más Emisores a «Emisores» (el líquido de cada uno choca con el de los otros) o la "
			"Imagen de dos o más Fluidos a «Fluidos» (todo su líquido choca). Los emisores siguen conectados también a su "
			"Fluido. Hasta 4 nodos Colisión por composición y 4 emisores que chocan por Fluido. Su salida Imagen deja pasar "
			"la imagen de esos Fluidos, uno encima de otro, para llevarla a la Salida o a Mezclar imágenes.";
		t.width = 170.0f;
		t.inputs = {
			multiSocket("emitters", "Emisores", SocketKind::Emitter,
				"Emisores cuyo líquido choca con el de los demás que conectes aquí. Admite varios cables."),
			multiSocket("fluids", "Fluidos", SocketKind::Image,
				"Conecta la Imagen de un Fluido: todo su líquido choca con lo demás de este nodo. Admite varios cables."),
			numberSocket("strength", "Fuerza", 1.0f, 0.0f, 3.0f, "%.2f",
				"0 = se atraviesan, como sin el nodo. 1 = chocan: se frenan y se abren de lado. Más = además se apartan "
				"con más fuerza, como si rebotaran."),
		};
		t.outputs = { effectImageSocket("La imagen de los Fluidos que chocan (los de «Fluidos» y aquellos a los que van los "
			"Emisores), uno encima de otro. Llévala a la Salida o a Mezclar imágenes.") };
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "output";
		t.label = "Salida";
		t.category = kOutputCategory;
		t.help = "Lo que se ve en el visor y lo que se exporta, sobre el Fondo de la composición: la imagen plana, a la "
			"resolución de la Salida del proyecto.";
		t.width = 150.0f;
		t.unique = true;
		t.addable = false; // se añade con las entradas de «Opciones de salida» del host: sustituye a la otra Salida
		SocketDef image = outputSocket("image", "Imagen", SocketKind::Image);
		t.inputs = { image, backgroundSocket() };
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "outputEquirect";
		t.label = "Salida equirectangular";
		t.category = kOutputCategory;
		t.help = "Como la Salida, pero pone la composición en una esfera y saca la imagen equirectangular (2:1): la esfera "
			"desenrollada, la que piden las pantallas esféricas, los vídeos 360° y los servidores de vídeo de esferas. "
			"En el visor, «Vista» enseña la composición plana, la imagen equirectangular o la esfera en 3D.";
		t.width = 205.0f;
		t.unique = true;
		t.addable = false;
		OptionDef shape;
		shape.key = "shape";
		shape.label = "Forma";
		shape.items = sphereShapeNames();
		shape.help = sphereShapeHelp();
		t.options.push_back(shape);
		OptionDef res;
		res.key = "resolution";
		res.label = "Resolución";
		res.items = sphereResolutionNames();
		res.def = 2;
		res.help = "Tamaño de la imagen equirectangular que se exporta (siempre el doble de ancha que de alta).";
		t.options.push_back(res);
		SocketDef image = outputSocket("image", "Imagen", SocketKind::Image);
		t.inputs = { image, backgroundSocket() };
		for (const auto& p : sphereParamDefs()) t.inputs.push_back(p.socket);
		types.push_back(t);
	}
	return types;
}

const NodeRegistry& compNodeRegistry() {
	static const NodeRegistry reg = [] {
		NodeRegistry r;
		r.add(coreNodeTypes());
		r.add(animationNodeTypes());
		r.add(fluidNodeTypes());
		return r;
	}();
	return reg;
}

//--------------------------------------------------------------
const FluidLive* CompDrive::fluid(uint32_t id) const {
	const auto it = fluids.find(id);
	return it == fluids.end() ? nullptr : &it->second;
}

bool CompDrive::fluidDriven(uint32_t id, const std::string& key) const {
	const FluidLive* f = fluid(id);
	return f && f->driven.count(key) > 0;
}

bool CompDrive::emitterIsDriven(uint32_t seed, const std::string& key) const {
	const auto it = emitterDriven.find(seed);
	return it != emitterDriven.end() && it->second.count(key) > 0;
}

bool CompDrive::isActive(uint32_t seed) const {
	const auto it = emitterFluids.find(seed);
	return it != emitterFluids.end() && !it->second.empty();
}

const Emitter* CompDrive::emitter(uint32_t seed) const {
	for (const auto& e : emitters) {
		if (e.seed == seed) return &e;
	}
	return nullptr;
}

CompDrive evaluateComp(const Composition& c, const NodeRegistry& reg, const EvalContext& ctx) {
	CompDrive d;
	d.emitters = c.emitters;
	d.background = c.background;
	const NodeGraph& g = c.graph;
	NodeEval ev(g, reg, ctx);

	// Emisores: lo que mueven los cables.
	const NodeType* explosionType = reg.find("explosion");
	for (auto& e : d.emitters) {
		e.burstRays = 0;
		const Node* en = g.findBound("emitter", e.seed);
		if (!en) continue;
		for (const auto& p : emitterParamDefs()) {
			if (!ev.activeLink(*en, p.socket.key)) continue;
			writeEmitter(e, p, ev.input(*en, p.socket));
			d.emitterDriven[e.seed].insert(p.socket.key);
		}
		// Explosión: un nodo Explosión conectado (directamente) a la Apertura.
		const Link* l = ev.activeLink(*en, "spread");
		const Node* xn = l ? g.find(l->fromNode) : nullptr;
		if (!explosionType || !xn || xn->type != "explosion" || e.mode == Emitter::Comet) continue;
		const auto in = [&](const char* key, float def) {
			const int i = explosionType->inputIndex(key);
			return i < 0 ? def : ev.input(*xn, explosionType->inputs[i]).x;
		};
		const float rays = in("rays", 12.0f);
		e.burstRays = std::clamp(std::isfinite(rays) ? int(std::lround(rays)) : 12, 1, kMaxBurstRays);
		e.burstShock = std::clamp(in("shock", 1.0f), 0.0f, 3.0f);
		e.burstIrregularity = std::clamp(in("irregularity", 0.3f), 0.0f, 1.0f);
	}

	// Fluidos: sus parámetros con cable y los emisores que tienen conectados.
	for (const auto& f : c.fluids) {
		FluidLive& live = d.fluids[f.id];
		live.params = f;
		const Node* fn = g.findBound("fluid", f.id);
		if (!fn || fn->muted) continue; // silenciado: no recibe líquido ni se ve
		for (const auto& p : fluidParamDefs()) {
			if (!ev.activeLink(*fn, p.socket.key)) continue;
			*p.number(live.params) = limit(p.socket, ev.input(*fn, p.socket).x);
			live.driven.insert(p.socket.key);
		}
		for (const Link* l : g.linksInto(fn->id, "emitters")) {
			const Node* en = g.find(l->fromNode);
			if (!en || en->type != "emitter" || en->muted) continue;
			auto& list = d.emitterFluids[en->bound];
			if (std::find(list.begin(), list.end(), f.id) == list.end()) list.push_back(f.id);
		}
	}
	// Cada Fluido recibe una copia de sus emisores (visibles; si alguno está en «Solo», solo esos).
	bool anySolo = false;
	for (const auto& e : d.emitters) anySolo |= e.enabled && e.solo && d.isActive(e.seed);
	for (const auto& e : d.emitters) {
		if (!e.enabled || (anySolo && !e.solo)) continue;
		const auto it = d.emitterFluids.find(e.seed);
		if (it == d.emitterFluids.end()) continue;
		for (uint32_t id : it->second) d.fluids[id].emitters.push_back(e);
	}

	// Colisión: cada nodo es un grupo (hasta 4). Sus emisores ocupan un canal en cada Fluido al que van (hasta 4 por
	// Fluido; un emisor en dos nodos va solo con el primero) y sus Fluidos chocan enteros.
	if (const NodeType* colType = reg.find("collision")) {
		const int si = colType->inputIndex("strength");
		std::map<uint32_t, int> nextChannel; // por Fluido
		std::set<uint32_t> placed;           // emisores que ya chocan
		int group = 0;
		for (const auto& n : g.nodes) {
			if (group >= kMaxCollisionGroups) break;
			if (n.type != "collision" || n.muted) continue;
			const float strength = si < 0 ? 1.0f : std::clamp(ev.input(n, colType->inputs[si]).x, 0.0f, 3.0f);
			bool used = false;
			for (const Link* l : g.linksInto(n.id, "emitters")) {
				const Node* en = g.find(l->fromNode);
				if (!en || en->type != "emitter" || en->muted || !placed.insert(en->bound).second) continue;
				const auto it = d.emitterFluids.find(en->bound);
				if (it == d.emitterFluids.end()) continue;
				for (uint32_t fid : it->second) {
					int& next = nextChannel[fid];
					if (next >= 4) continue;
					FluidCollision& fc = d.fluids[fid].collision;
					fc.channel[en->bound] = next;
					fc.channelGroup[next] = group;
					fc.strength[group] = strength;
					++next;
					used = true;
				}
			}
			for (const Link* l : g.linksInto(n.id, "fluids")) {
				const Node* fn = g.find(l->fromNode);
				if (!fn || fn->type != "fluid" || fn->muted || !c.fluid(fn->bound)) continue;
				FluidCollision& fc = d.fluids[fn->bound].collision;
				if (fc.wholeGroup >= 0) continue;
				fc.wholeGroup = group;
				fc.strength[group] = strength;
				used = true;
			}
			if (used) ++group;
		}
	}

	// Salida: el Fondo, la esfera (Salida equirectangular) y el árbol de imágenes.
	d.sphere = c.sphere;
	const Node* out = findOutput(g);
	if (!out) return d;
	const NodeType* outType = reg.find(out->type);
	if (outType && ev.activeLink(*out, "background")) {
		const int i = outType->inputIndex("background");
		if (i >= 0) {
			d.background = toColor(ev.input(*out, outType->inputs[i]));
			d.backgroundDriven = true;
		}
	}
	d.equirect = out->type == "outputEquirect";
	if (d.equirect && outType) {
		for (const auto& p : sphereParamDefs()) {
			const int i = outType->inputIndex(p.socket.key);
			if (i < 0 || !ev.activeLink(*out, p.socket.key)) continue;
			*p.number(d.sphere) = limit(p.socket, ev.input(*out, outType->inputs[i]).x);
			d.sphereDriven.insert(p.socket.key);
		}
		clampSphere(d.sphere);
	}
	const NodeType* mixType = reg.find("mixImage");
	std::set<int> visiting;
	// Lo que sale por un conector de imagen. Un nodo silenciado: Fluido no da nada; Mezclar deja pasar su Fondo; los
	// Efectos (Explosión, Colisión) siguen dejando pasar la imagen de sus Fluidos.
	std::function<int(int)> build = [&](int nodeId) -> int {
		const Node* n = g.find(nodeId);
		if (!n || !visiting.insert(nodeId).second) return -1;
		int result = -1;
		if (n->type == "fluid" && !n->muted && c.fluid(n->bound)) {
			ImageOp op;
			op.kind = ImageOp::Fluid;
			op.fluid = n->bound;
			d.ops.push_back(op);
			result = int(d.ops.size()) - 1;
		} else if (n->type == "mixImage") {
			const auto inA = g.linksInto(n->id, "a"), inB = g.linksInto(n->id, "b");
			const int a = inA.empty() ? -1 : build(inA.back()->fromNode);
			const int b = inB.empty() ? -1 : build(inB.back()->fromNode);
			if (n->muted) {
				result = a;
			} else {
				ImageOp op;
				op.kind = ImageOp::Mix;
				op.a = a;
				op.b = b;
				op.blend = std::clamp(n->option("blend", 0), 0, int(blendModeNames().size()) - 1);
				op.opacity = 1.0f;
				if (mixType) {
					const int i = mixType->inputIndex("opacity");
					if (i >= 0) op.opacity = std::clamp(ev.input(*n, mixType->inputs[i]).x, 0.0f, 1.0f);
				}
				d.ops.push_back(op);
				result = int(d.ops.size()) - 1;
			}
		} else if (n->type == "collision" || n->type == "explosion") {
			// Efectos: dejan pasar la imagen de los Fluidos que tocan, uno encima de otro (también silenciados: el
			// efecto se apaga, la imagen sigue).
			std::vector<int> parts;
			std::set<uint32_t> shown; // Fluidos que ya van en parts
			const auto addPart = [&](int op, size_t from) {
				if (op < 0) return;
				for (size_t k = from; k < d.ops.size(); ++k) {
					if (d.ops[k].kind == ImageOp::Fluid) shown.insert(d.ops[k].fluid);
				}
				parts.push_back(op);
			};
			std::vector<int> emitterNodes;
			if (n->type == "collision") {
				for (const Link* l : g.linksInto(n->id, "fluids")) {
					const size_t from = d.ops.size();
					addPart(build(l->fromNode), from);
				}
				for (const Link* l : g.linksInto(n->id, "emitters")) emitterNodes.push_back(l->fromNode);
			} else {
				for (const auto& l : g.links) {
					if (l.fromNode == n->id && l.fromSocket == "explosion" && l.toSocket == "spread") emitterNodes.push_back(l.toNode);
				}
			}
			// Los Fluidos a los que van esos emisores.
			for (int enId : emitterNodes) {
				const Node* en = g.find(enId);
				if (!en || en->type != "emitter") continue;
				for (const auto& l : g.links) {
					if (l.fromNode != enId || l.toSocket != "emitters") continue;
					const Node* fn = g.find(l.toNode);
					if (!fn || fn->type != "fluid" || shown.count(fn->bound)) continue;
					const size_t from = d.ops.size();
					addPart(build(fn->id), from);
				}
			}
			for (int p : parts) {
				if (result < 0) {
					result = p;
					continue;
				}
				ImageOp op;
				op.kind = ImageOp::Mix;
				op.a = result;
				op.b = p;
				op.blend = 0; // Normal, como al añadir un Fluido
				op.opacity = 1.0f;
				d.ops.push_back(op);
				result = int(d.ops.size()) - 1;
			}
		}
		visiting.erase(nodeId);
		return result;
	};
	const auto in = g.linksInto(out->id, "image");
	d.root = in.empty() ? -1 : build(in.back()->fromNode);
	return d;
}

CompDrive compDriveAt(const Composition& comp, const NodeRegistry& reg, double frame) {
	Composition c = comp;
	CompAnimHost host(c);
	applyAnimation(c.animation, host, frame);
	EvalContext ctx;
	ctx.time = float(frame / std::max(c.timeline.fps, 1));
	ctx.seed = c.seed;
	setupIntegrals(ctx, c);
	return evaluateComp(c, reg, ctx);
}

void setupIntegrals(EvalContext& ctx, const Composition& c) {
	const Composition* comp = &c;
	ctx.integrate = [comp](const Node& n, const std::string& key, double (*f)(double), double seconds, double& out) {
		const Track* tr = comp->animation.track(nodePath(n.id, key));
		if (!tr || tr->keys.empty()) return false;
		// Con un cable activo manda el cable, no los keyframes.
		const auto in = comp->graph.linksInto(n.id, key);
		if (!in.empty()) {
			const Node* from = comp->graph.find(in.back()->fromNode);
			if (from && !from->muted) return false;
		}
		// Suma por tramos entre keyframes (en cada tramo la curva es suave), con el valor en el centro de trocitos
		// iguales: así un keyframe «mantener» no se cuela en el tramo de antes.
		const double fps = double(std::max(comp->timeline.fps, 1));
		const double end = seconds * fps;
		const double lo = std::min(0.0, end), hi = std::max(0.0, end);
		std::vector<double> cuts { lo };
		for (const auto& k : tr->keys) {
			if (k.frame > lo && k.frame < hi) cuts.push_back(double(k.frame));
		}
		cuts.push_back(hi);
		const int steps = 24;
		double sum = 0.0;
		for (size_t i = 0; i + 1 < cuts.size(); ++i) {
			const double h = (cuts[i + 1] - cuts[i]) / steps;
			if (h <= 0.0) continue;
			for (int j = 0; j < steps; ++j) {
				const double v = tr->evaluate(cuts[i] + (j + 0.5) * h).x;
				sum += (f ? f(v) : v) * h;
			}
		}
		out = (end < 0.0 ? -sum : sum) / fps;
		return std::isfinite(out);
	};
}

//--------------------------------------------------------------
bool syncCompGraph(Composition& c, uint32_t defaultFluid) {
	NodeGraph& g = c.graph;
	bool changed = false;
	// Al menos un Fluido, cada uno con un número distinto.
	if (c.fluids.empty()) {
		c.fluids.push_back(FluidParams());
		changed = true;
	}
	{
		std::set<uint32_t> used;
		for (auto& f : c.fluids) {
			if (f.id == 0 || !used.insert(f.id).second) {
				f.id = c.nextFluidId();
				used.insert(f.id);
				changed = true;
			}
		}
	}
	if (!c.fluid(defaultFluid)) defaultFluid = c.fluids.front().id;

	// Solo una Salida (la normal o la equirectangular).
	{
		std::vector<int> extra;
		bool first = true;
		for (const auto& n : g.nodes) {
			if (!isOutputType(n.type)) continue;
			if (first) first = false;
			else extra.push_back(n.id);
		}
		for (int id : extra) {
			g.remove(id);
			changed = true;
		}
	}
	// Un nodo Fluido por Fluido (y ninguno de Fluidos que ya no existen).
	{
		std::set<uint32_t> seen;
		std::vector<int> stale;
		for (const auto& n : g.nodes) {
			if (n.type == "fluid" && (!c.fluid(n.bound) || !seen.insert(n.bound).second)) stale.push_back(n.id);
		}
		for (int id : stale) {
			g.remove(id);
			changed = true;
		}
	}
	for (const auto& f : c.fluids) {
		if (g.findBound("fluid", f.id)) continue;
		// Debajo del último Fluido, o a la izquierda de la Salida.
		glm::vec2 pos(0.0f);
		bool any = false;
		for (const auto& n : g.nodes) {
			if (n.type != "fluid") continue;
			pos = any ? glm::vec2(pos.x, std::max(pos.y, n.pos.y + kFluidNodeStep)) : n.pos + glm::vec2(0.0f, kFluidNodeStep);
			any = true;
		}
		if (!any) {
			if (const Node* out = findOutput(g)) pos = out->pos - glm::vec2(280.0f, 0.0f);
		}
		Node& n = g.add("fluid", pos);
		n.bound = f.id;
		const int id = n.id;
		const Node* out = findOutput(g);
		if (out && !g.hasLinkInto(out->id, "image")) g.links.push_back({ id, "image", out->id, "image" });
		changed = true;
	}
	if (!findOutput(g)) {
		const Node* first = g.findBound("fluid", c.fluids.front().id);
		const glm::vec2 pos = first ? first->pos + glm::vec2(280.0f, 0.0f) : glm::vec2(280.0f, 0.0f);
		const int fluidId = first ? first->id : 0;
		const int outId = g.add("output", pos).id;
		if (fluidId) g.links.push_back({ fluidId, "image", outId, "image" });
		changed = true;
	}

	// Un nodo Emisor por emisor, y ninguno de emisores que ya no existen.
	std::set<uint32_t> seeds;
	for (const auto& e : c.emitters) seeds.insert(e.seed);
	std::set<uint32_t> seen;
	std::vector<int> stale;
	for (const auto& n : g.nodes) {
		if (n.type == "emitter" && (!seeds.count(n.bound) || !seen.insert(n.bound).second)) stale.push_back(n.id);
	}
	for (int id : stale) {
		g.remove(id);
		changed = true;
	}
	const Node* target = g.findBound("fluid", defaultFluid);
	const int targetId = target ? target->id : 0;
	const glm::vec2 targetPos = target ? target->pos : glm::vec2(0.0f);
	bool any = false;
	float y = targetPos.y;
	for (const auto& n : g.nodes) {
		if (n.type != "emitter") continue;
		y = any ? std::max(y, n.pos.y + kEmitterNodeStep) : n.pos.y + kEmitterNodeStep;
		any = true;
	}
	for (const auto& e : c.emitters) {
		if (g.findBound("emitter", e.seed)) continue;
		Node& n = g.add("emitter", { targetPos.x - 250.0f, y });
		n.bound = e.seed;
		if (targetId) g.links.push_back({ n.id, "emitter", targetId, "emitters" });
		y += kEmitterNodeStep;
		changed = true;
	}
	changed |= g.removeDanglingLinks();
	return changed;
}

// La Imagen de un nodo llega a la Salida: directamente si no le llegaba nada; si no, con un Mezclar imágenes
// (lo de antes de Fondo y este nodo Encima).
static void attachImage(NodeGraph& g, int nodeId) {
	const Node* out = findOutput(g);
	if (!out) return;
	const int outId = out->id;
	const auto in = g.linksInto(outId, "image");
	if (in.empty()) {
		g.links.push_back({ nodeId, "image", outId, "image" });
		return;
	}
	const Link prev = *in.back();
	g.links.erase(std::remove_if(g.links.begin(), g.links.end(),
		[&](const Link& l) { return l.toNode == outId && l.toSocket == "image"; }), g.links.end());
	const glm::vec2 outPos = out->pos;
	const int mixId = g.add("mixImage", outPos).id; // ojo: añadir nodos mueve los demás en memoria
	if (Node* o = g.find(outId)) o->pos = outPos + glm::vec2(230.0f, 0.0f);
	g.links.push_back({ prev.fromNode, prev.fromSocket, mixId, "a" });
	g.links.push_back({ nodeId, "image", mixId, "b" });
	g.links.push_back({ mixId, "image", outId, "image" });
}

int addFluid(Composition& c, glm::vec2 pos, const FluidParams* from) {
	FluidParams f = from ? *from : FluidParams();
	f.id = c.nextFluidId();
	f.name = c.nextFluidName();
	c.fluids.push_back(f);
	Node& n = c.graph.add("fluid", pos);
	n.bound = f.id;
	const int fluidNode = n.id;
	attachImage(c.graph, fluidNode);
	return fluidNode;
}

std::vector<uint32_t> emitterTargets(const Composition& c, uint32_t seed) {
	std::vector<uint32_t> out;
	const Node* en = c.graph.findBound("emitter", seed);
	if (!en) return out;
	for (const auto& l : c.graph.links) {
		if (l.fromNode != en->id || l.toSocket != "emitters") continue;
		const Node* fn = c.graph.find(l.toNode);
		if (fn && fn->type == "fluid" && std::find(out.begin(), out.end(), fn->bound) == out.end()) out.push_back(fn->bound);
	}
	return out;
}

bool connectEmitterTo(Composition& c, uint32_t seed, uint32_t fluid) {
	NodeGraph& g = c.graph;
	const Node* en = g.findBound("emitter", seed);
	const Node* fn = g.findBound("fluid", fluid);
	if (!en || !fn) return false;
	const int from = en->id, to = fn->id;
	g.links.erase(std::remove_if(g.links.begin(), g.links.end(), [&](const Link& l) {
		if (l.fromNode != from || l.toSocket != "emitters") return false;
		const Node* n = g.find(l.toNode);
		return n && n->type == "fluid";
	}), g.links.end());
	g.links.push_back({ from, "emitter", to, "emitters" });
	return true;
}

//--------------------------------------------------------------
bool fluidParamWidget(const char* key, FluidParams& f, const CompDrive& d) {
	const FluidParamDef* p = findFluidParam(key);
	if (!p) return false;
	const SocketDef& s = p->socket;
	const std::string label = s.label + "##" + s.key;
	const bool driven = d.fluidDriven(f.id, s.key);
	const FluidLive* live = d.fluid(f.id);
	float liveValue = live ? *p->number(const_cast<FluidParams&>(live->params)) : *p->number(f); // solo lectura
	bool changed = false;
	// Rombo de keyframe a la izquierda (el dial de los ángulos ocupa casi dos filas).
	animBegin(fluidPath(f.id, s.key), s.angle ? ImGui::GetFrameHeight() * 1.9f : 0.0f);
	if (s.angle) {
		// El (?) lo dibuja el dial, a la altura de su casilla.
		if (driven) {
			beginDriven();
			angleDial(label.c_str(), liveValue, s.help.empty() ? nullptr : s.help.c_str());
			endDriven();
		} else {
			changed = angleDial(label.c_str(), *p->number(f), s.help.c_str());
		}
		animEnd();
		return changed;
	}
	const ImGuiSliderFlags flags = s.log ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None;
	if (driven) {
		beginDriven();
		ImGui::SliderFloat(label.c_str(), &liveValue, s.min, s.max, s.format.c_str(), flags);
		endDriven();
	} else {
		changed = ImGui::SliderFloat(label.c_str(), p->number(f), s.min, s.max, s.format.c_str(), flags);
	}
	animEnd();
	if (!s.help.empty()) help(s.help.c_str());
	return changed;
}

bool backgroundWidget(Composition& c, const CompDrive& d) {
	bool changed = false;
	animBegin(outputPath("background"));
	if (d.backgroundDriven) {
		ofFloatColor col = d.background;
		beginDriven();
		colorEdit("Fondo", col);
		endDriven();
	} else {
		changed = colorEdit("Fondo", c.background);
	}
	animEnd();
	help(backgroundSocket().help.c_str());
	return changed;
}

namespace {

// Un ajuste de la esfera en Propiedades: con su rombo de keyframe; morado si lo mueve un cable.
bool sphereParamWidget(const SphereParamDef& p, Composition& c, const CompDrive& d) {
	const SocketDef& s = p.socket;
	const std::string label = s.label + "##esfera_" + s.key;
	bool changed = false;
	float liveValue = *p.number(const_cast<SphereSettings&>(d.sphere));
	const bool driven = d.sphereDriven.count(s.key) > 0;
	animBegin(spherePath(s.key), s.angle ? ImGui::GetFrameHeight() * 1.9f : 0.0f);
	if (s.angle) {
		if (driven) {
			beginDriven();
			angleDial(label.c_str(), liveValue, s.help.c_str());
			endDriven();
		} else {
			changed = angleDial(label.c_str(), *p.number(c.sphere), s.help.c_str());
		}
		animEnd();
		return changed;
	}
	if (driven) {
		beginDriven();
		ImGui::SliderFloat(label.c_str(), &liveValue, s.min, s.max, s.format.c_str());
		endDriven();
	} else {
		changed = ImGui::SliderFloat(label.c_str(), p.number(c.sphere), s.min, s.max, s.format.c_str(), ImGuiSliderFlags_AlwaysClamp);
	}
	animEnd();
	help(s.help.c_str());
	return changed;
}

}

bool sphereWidgets(Composition& c, const CompDrive& d) {
	bool changed = false;
	const auto& shapes = sphereShapeNames();
	int shape = std::clamp(c.sphere.shape, 0, int(shapes.size()) - 1);
	if (ImGui::BeginCombo("Forma##esfera", shapes[shape].c_str())) {
		for (int i = 0; i < int(shapes.size()); ++i) {
			if (ImGui::Selectable(shapes[i].c_str(), i == shape) && i != shape) {
				c.sphere.shape = i;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
	help(sphereShapeHelp());
	for (const auto& p : sphereParamDefs()) {
		if (sphereParamUsed(c.sphere, p.socket.key)) changed |= sphereParamWidget(p, c, d);
	}
	const auto names = sphereResolutionNames();
	int res = std::clamp(c.sphere.resolution, 0, int(names.size()) - 1);
	if (ImGui::BeginCombo("Resolución##esfera", names[res].c_str())) {
		for (int i = 0; i < int(names.size()); ++i) {
			if (ImGui::Selectable(names[i].c_str(), i == res) && i != res) {
				c.sphere.resolution = i;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
	help("Tamaño de la imagen equirectangular que se exporta (siempre el doble de ancha que de alta). La composición "
		"se calcula a la resolución de la Salida del proyecto y se pone en la esfera a este tamaño.");
	if (changed) clampSphere(c.sphere);
	return changed;
}

//--------------------------------------------------------------
std::string fluidPath(uint32_t fluid, const std::string& key) {
	return "fluid." + std::to_string(fluid) + "." + key;
}

std::string emitterPath(uint32_t seed, const std::string& key) {
	return "emitter." + std::to_string(seed) + "." + key;
}

std::string outputPath(const std::string& key) {
	return "output." + key;
}

std::string spherePath(const std::string& key) {
	return "sphere." + key;
}

std::string nodePath(int node, const std::string& key) {
	return "node." + std::to_string(node) + "." + key;
}

std::string inputAnimPath(const Node& n, const SocketDef& s) {
	if (s.kind != SocketKind::Float && s.kind != SocketKind::Color) return ""; // imágenes y emisores: solo cables
	if (n.type == "fluid") return findFluidParam(s.key) ? fluidPath(n.bound, s.key) : "";
	if (n.type == "emitter") return findEmitterParam(s.key) ? emitterPath(n.bound, s.key) : "";
	if (isOutputType(n.type)) {
		if (s.key == "background") return outputPath("background");
		return n.type == "outputEquirect" && findSphereParam(s.key) ? spherePath(s.key) : "";
	}
	return nodePath(n.id, s.key);
}

namespace {

// Ajuste de la esfera de una ruta "sphere.<clave>" (nullptr si no lo es).
const SphereParamDef* sphereParamOf(const std::string& path) {
	const std::string prefix = "sphere.";
	if (path.compare(0, prefix.size(), prefix) != 0) return nullptr;
	return findSphereParam(path.substr(prefix.size()));
}

}

bool emitterPathSeed(const std::string& path, uint32_t& seed) {
	std::string key;
	return pathId(path, "emitter.", seed, key);
}

Emitter* CompAnimHost::emitter(const std::string& path, std::string& key) const {
	uint32_t seed = 0;
	if (!pathId(path, "emitter.", seed, key)) return nullptr;
	for (auto& e : c.emitters) {
		if (e.seed == seed) return &e;
	}
	return nullptr;
}

FluidParams* CompAnimHost::fluid(const std::string& path, std::string& key) const {
	uint32_t id = 0;
	if (!pathId(path, "fluid.", id, key)) return nullptr;
	return findFluidParam(key) ? c.fluid(id) : nullptr;
}

bool CompAnimHost::nodeInput(const std::string& path, Node*& n, const NodeType*& t, const SocketDef*& s) const {
	uint32_t id = 0;
	std::string key;
	if (!pathId(path, "node.", id, key)) return false;
	n = c.graph.find(int(id));
	if (!n || n->type == "fluid" || n->type == "emitter" || isOutputType(n->type)) return false; // tienen sus rutas
	t = compNodeRegistry().find(n->type);
	const int i = t ? t->inputIndex(key) : -1;
	if (i < 0) return false;
	s = &t->inputs[i];
	return s->kind == SocketKind::Float || s->kind == SocketKind::Color;
}

bool CompAnimHost::read(const std::string& path, NodeValue& out) const {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) {
		const auto it = n->values.find(s->key);
		out = it != n->values.end() ? it->second : s->def;
		return true;
	}
	if (FluidParams* f = fluid(path, key)) {
		out = NodeValue(*findFluidParam(key)->number(*f));
		return true;
	}
	if (path == outputPath("background")) {
		out = fromColor(c.background);
		return true;
	}
	if (const SphereParamDef* sp = sphereParamOf(path)) {
		out = NodeValue(*sp->number(c.sphere));
		return true;
	}
	Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return false;
	out = readEmitter(*e, *p);
	return true;
}

bool CompAnimHost::write(const std::string& path, const NodeValue& v) {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) {
		if (s->kind == SocketKind::Color) {
			n->values[s->key] = v;
		} else {
			float x = std::isfinite(v.x) ? v.x : s->def.x;
			if (!s->free) x = std::clamp(x, s->min, s->max);
			n->values[s->key] = NodeValue(x);
		}
		return true;
	}
	if (FluidParams* f = fluid(path, key)) {
		const FluidParamDef* p = findFluidParam(key);
		*p->number(*f) = limit(p->socket, v.x);
		return true;
	}
	if (path == outputPath("background")) {
		c.background = toColor(v);
		return true;
	}
	if (const SphereParamDef* sp = sphereParamOf(path)) {
		*sp->number(c.sphere) = limit(sp->socket, v.x);
		return true;
	}
	Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return false;
	writeEmitter(*e, *p, v);
	return true;
}

std::string CompAnimHost::group(const std::string& path) const {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) {
		// «Oscilador»; con varios del mismo tipo, «Oscilador 2» (por orden en la composición).
		int count = 0, index = 0;
		for (const auto& other : c.graph.nodes) {
			if (other.type != n->type) continue;
			++count;
			if (other.id == n->id) index = count;
		}
		return count > 1 ? t->label + " " + std::to_string(index) : t->label;
	}
	if (const FluidParams* f = fluid(path, key)) return f->name;
	if (path == outputPath("background")) return "Salida";
	if (sphereParamOf(path)) return "Salida equirectangular";
	const Emitter* e = emitter(path, key);
	return e ? e->name : "?";
}

std::string CompAnimHost::label(const std::string& path) const {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) return s->section.empty() ? s->label : s->section + " / " + s->label;
	if (fluid(path, key)) {
		const FluidParamDef* p = findFluidParam(key);
		return p->socket.section + " / " + p->socket.label;
	}
	if (path == outputPath("background")) return "Fondo";
	if (const SphereParamDef* sp = sphereParamOf(path)) return sp->socket.label;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return path;
	const std::string own = emitterParamLabel(*e, key, false);
	return own.empty() ? p->socket.label : own;
}

int CompAnimHost::order(const std::string& path) const {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) {
		// Después de los Fluidos, la Salida y los emisores, en el orden de los nodos.
		return 1000000 + 100 * int(n - c.graph.nodes.data()) + int(s - t->inputs.data());
	}
	if (const FluidParams* f = fluid(path, key)) {
		return 100 * int(f - c.fluids.data()) + int(findFluidParam(key) - fluidParamDefs().data());
	}
	if (path == outputPath("background")) return 900;
	if (const SphereParamDef* sp = sphereParamOf(path)) return 910 + int(sp - sphereParamDefs().data());
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	if (!p) return 1 << 30;
	return 1000 * (int(e - c.emitters.data()) + 1) + int(p - emitterParamDefs().data());
}

bool CompAnimHost::isColor(const std::string& path) const {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) return s->kind == SocketKind::Color;
	if (fluid(path, key)) return false;
	if (path == outputPath("background")) return true;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	return p && p->color != nullptr;
}

std::string CompAnimHost::format(const std::string& path) const {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) return s->format;
	if (fluid(path, key)) return findFluidParam(key)->socket.format;
	if (const SphereParamDef* sp = sphereParamOf(path)) return sp->socket.format;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	return p ? p->socket.format : "%.2f";
}

bool CompAnimHost::isAngle(const std::string& path) const {
	std::string key;
	Node* n = nullptr;
	const NodeType* t = nullptr;
	const SocketDef* s = nullptr;
	if (nodeInput(path, n, t, s)) return s->angle;
	if (fluid(path, key)) return findFluidParam(key)->socket.angle;
	if (const SphereParamDef* sp = sphereParamOf(path)) return sp->socket.angle;
	const Emitter* e = emitter(path, key);
	const EmitterParamDef* p = e ? findEmitterParam(key) : nullptr;
	return p && p->socket.angle;
}

//--------------------------------------------------------------
CompNodeHost::CompNodeHost(Composition& comp, EmitterEditor& ed, float asp, uint32_t& active)
	: c(comp), editor(ed), aspect(asp), activeFluid(active) {
}

Emitter* CompNodeHost::emitterOf(const Node& n) const {
	if (n.type != "emitter") return nullptr;
	for (auto& e : c.emitters) {
		if (e.seed == n.bound) return &e;
	}
	return nullptr;
}

FluidParams* CompNodeHost::fluidOf(const Node& n) const {
	return n.type == "fluid" ? c.fluid(n.bound) : nullptr;
}

bool CompNodeHost::getValue(const Node& n, const SocketDef& s, NodeValue& out) const {
	if (const FluidParams* f = fluidOf(n)) {
		const FluidParamDef* p = findFluidParam(s.key);
		if (!p) return false;
		out = NodeValue(*p->number(const_cast<FluidParams&>(*f)));
		return true;
	}
	if (n.type == "emitter") {
		const EmitterParamDef* p = findEmitterParam(s.key);
		const Emitter* e = emitterOf(n);
		if (!p || !e) return false;
		out = readEmitter(*e, *p);
		return true;
	}
	if (isOutputType(n.type) && s.key == "background") {
		out = fromColor(c.background);
		return true;
	}
	if (n.type == "outputEquirect") {
		const SphereParamDef* p = findSphereParam(s.key);
		if (!p) return false;
		out = NodeValue(*p->number(const_cast<SphereSettings&>(c.sphere)));
		return true;
	}
	return false;
}

bool CompNodeHost::setValue(Node& n, const SocketDef& s, const NodeValue& v) {
	if (FluidParams* f = fluidOf(n)) {
		const FluidParamDef* p = findFluidParam(s.key);
		if (!p) return false;
		*p->number(*f) = limit(s, v.x);
		return true;
	}
	if (n.type == "emitter") {
		const EmitterParamDef* p = findEmitterParam(s.key);
		Emitter* e = emitterOf(n);
		if (!p || !e) return false;
		writeEmitter(*e, *p, v);
		return true;
	}
	if (isOutputType(n.type) && s.key == "background") {
		c.background = toColor(v);
		return true;
	}
	if (n.type == "outputEquirect") {
		const SphereParamDef* p = findSphereParam(s.key);
		if (!p) return false;
		*p->number(c.sphere) = limit(s, v.x);
		return true;
	}
	return false;
}

std::string CompNodeHost::title(const Node& n, const NodeType& t) const {
	if (const Emitter* e = emitterOf(n)) return e->enabled ? e->name : e->name + "  (oculto)";
	if (const FluidParams* f = fluidOf(n)) return f->name;
	return t.label;
}

std::string CompNodeHost::label(const Node& n, const SocketDef& s) const {
	if (const Emitter* e = emitterOf(n)) {
		const std::string own = emitterParamLabel(*e, s.key, true);
		if (!own.empty()) return own;
	}
	return s.label;
}

std::string CompNodeHost::section(const Node& n, const SocketDef& s) const {
	if (const Emitter* e = emitterOf(n)) return emitterParamSection(*e, s.key, s.section);
	return s.section;
}

bool CompNodeHost::inputVisible(const Node& n, const SocketDef& s) const {
	if (const Emitter* e = emitterOf(n)) return emitterParamUsed(*e, s.key);
	if (n.type == "outputEquirect") return sphereParamUsed(c.sphere, s.key);
	if (const FluidParams* f = fluidOf(n)) {
		// La superficie depende del estilo: Tinta luminosa tiene Intensidad y Relieve; los demás, el material.
		const bool ink = emissiveStyle(*f);
		if (s.key == "inkGain" || s.key == "inkRelief") return ink;
		if (s.key == "shine" || s.key == "relief" || s.key == "edge" || s.key == "metal" || s.key == "shadow") return !ink;
	}
	return true;
}

bool CompNodeHost::getOption(const Node& n, const OptionDef& o, int& out) const {
	if (const FluidParams* f = fluidOf(n)) {
		if (o.key == "palette") out = f->palette;
		else if (o.key == "quality") out = f->quality;
		else return false;
		return true;
	}
	if (n.type == "outputEquirect") {
		if (o.key == "shape") out = c.sphere.shape;
		else if (o.key == "resolution") out = c.sphere.resolution;
		else return false;
		return true;
	}
	const Emitter* e = emitterOf(n);
	if (!e || o.key != "mode") return false;
	const auto& order = emitterModeOrder();
	out = int(std::find(order.begin(), order.end(), e->mode) - order.begin());
	return true;
}

bool CompNodeHost::setOption(Node& n, const OptionDef& o, int v) {
	if (FluidParams* f = fluidOf(n)) {
		if (o.key == "palette") applyStyle(*f, v);
		else if (o.key == "quality") f->quality = std::clamp(v, 0, 3);
		else return false;
		return true;
	}
	if (n.type == "outputEquirect") {
		if (o.key == "shape") c.sphere.shape = v;
		else if (o.key == "resolution") c.sphere.resolution = v;
		else return false;
		clampSphere(c.sphere);
		return true;
	}
	Emitter* e = emitterOf(n);
	if (!e || o.key != "mode") return false;
	const auto& order = emitterModeOrder();
	setEmitterMode(*e, order[std::clamp(v, 0, int(order.size()) - 1)]);
	return true;
}

bool CompNodeHost::canDelete(const Node& n) const {
	if (isOutputType(n.type)) return false; // se cambia por la otra desde Añadir › Opciones de salida
	if (n.type == "fluid") return c.fluids.size() > 1;
	return true;
}

void CompNodeHost::onDelete(const Node& n) {
	if (n.type == "emitter") editor.remove(c.emitters, n.bound); // borrar el nodo Emisor borra el emisor
	if (n.type == "fluid") {
		c.fluids.erase(std::remove_if(c.fluids.begin(), c.fluids.end(), [&](const FluidParams& f) { return f.id == n.bound; }),
			c.fluids.end());
		if (!c.fluid(activeFluid) && !c.fluids.empty()) activeFluid = c.fluids.front().id;
	}
}

bool CompNodeHost::canDuplicate(const Node& n) const {
	return !isOutputType(n.type);
}

namespace {

// Lo que viaja con un nodo al copiarlo: los ajustes de su emisor o su Fluido y sus keyframes. Las rutas se guardan
// sin el principio ("emitter.<semilla>.", "fluid.<id>." o "node.<id>."), que puede cambiar al pegar.
struct EmitterClip {
	Emitter emitter;
	std::vector<Track> tracks;
};
struct FluidClip {
	FluidParams fluid;
	std::vector<Track> tracks;
};
struct NodeClip {
	std::vector<Track> tracks;
};

std::vector<Track> tracksUnder(const Animation& a, const std::string& prefix) {
	std::vector<Track> out;
	for (const auto& t : a.tracks) {
		if (t.path.compare(0, prefix.size(), prefix) != 0) continue;
		Track copy = t;
		copy.path = t.path.substr(prefix.size());
		out.push_back(copy);
	}
	return out;
}

void addTracksUnder(Animation& a, const std::string& prefix, const std::vector<Track>& tracks) {
	for (const auto& t : tracks) {
		Track copy = t;
		copy.path = prefix + t.path;
		a.removeTrack(copy.path);
		a.tracks.push_back(copy);
	}
}

}

void CompNodeHost::onDuplicated(NodeGraph& g, int sourceId, int copyId) {
	Node* copy = g.find(copyId);
	if (!copy) return;
	if (copy->type != "emitter" && copy->type != "fluid") {
		// Otro nodo (Oscilador, Valor...): la copia se lleva sus keyframes.
		addTracksUnder(c.animation, nodePath(copyId, ""), tracksUnder(c.animation, nodePath(sourceId, "")));
		return;
	}
	if (copy->type == "emitter") {
		// Duplicar un nodo Emisor duplica el emisor (como Mayús+D en el visor), conectado a los mismos Fluidos.
		const uint32_t source = copy->bound;
		const std::vector<uint32_t> targets = emitterTargets(c, source);
		copy->bound = editor.duplicate(c.emitters, source);
		if (!copy->bound) return;
		for (uint32_t id : targets) {
			if (const Node* fn = g.findBound("fluid", id)) g.links.push_back({ copyId, "emitter", fn->id, "emitters" });
		}
	} else if (copy->type == "fluid") {
		// Duplicar un Fluido: otro con los mismos ajustes (sin emisores), encima de lo que llega a la Salida.
		const FluidParams* src = c.fluid(copy->bound);
		if (!src) return;
		FluidParams f = *src;
		f.id = c.nextFluidId();
		f.name = c.nextFluidName();
		const std::string srcName = src->name;
		c.fluids.push_back(f); // src deja de valer
		copy->bound = f.id;
		activeFluid = f.id;
		attachImage(g, copyId);
		message = f.name + ": una copia de " + srcName + ", encima de lo que ya se veía. Conecta emisores a su entrada «Emisores».";
	}
	(void)sourceId;
}

std::any CompNodeHost::copyExtra(const Node& n) const {
	if (const Emitter* e = emitterOf(n)) return EmitterClip { *e, tracksUnder(c.animation, emitterPath(e->seed, "")) };
	if (const FluidParams* f = fluidOf(n)) return FluidClip { *f, tracksUnder(c.animation, fluidPath(f->id, "")) };
	if (isOutputType(n.type)) return {};
	return NodeClip { tracksUnder(c.animation, nodePath(n.id, "")) };
}

void CompNodeHost::onPasted(NodeGraph& g, const std::vector<int>& ids, const std::vector<std::any>& extras) {
	const uint32_t target = c.fluid(activeFluid) ? activeFluid : c.fluids.front().id; // el Fluido que se edita
	std::vector<int> emitterNodes, imageNodes, failed;
	std::vector<std::string> fluidNames;
	for (size_t i = 0; i < ids.size(); ++i) {
		Node* n = g.find(ids[i]);
		if (!n) continue;
		const std::any* extra = i < extras.size() ? &extras[i] : nullptr;
		if (n->type == "emitter") {
			const EmitterClip* clip = extra ? std::any_cast<EmitterClip>(extra) : nullptr;
			if (!clip) {
				failed.push_back(n->id);
				continue;
			}
			n->bound = editor.paste(c.emitters, clip->emitter);
			addTracksUnder(c.animation, emitterPath(n->bound, ""), clip->tracks);
			emitterNodes.push_back(n->id);
		} else if (n->type == "fluid") {
			const FluidClip* clip = extra ? std::any_cast<FluidClip>(extra) : nullptr;
			if (!clip) {
				failed.push_back(n->id);
				continue;
			}
			// Su número y su nombre si están libres en esta composición; si no, los siguientes.
			FluidParams f = clip->fluid;
			if (f.id == 0 || c.fluid(f.id)) f.id = c.nextFluidId();
			const bool nameUsed = std::any_of(c.fluids.begin(), c.fluids.end(), [&](const FluidParams& x) { return x.name == f.name; });
			if (nameUsed || f.name.empty()) f.name = c.nextFluidName();
			c.fluids.push_back(f);
			n->bound = f.id;
			addTracksUnder(c.animation, fluidPath(f.id, ""), clip->tracks);
			activeFluid = f.id;
			fluidNames.push_back(f.name);
			imageNodes.push_back(n->id);
		} else {
			if (const NodeClip* clip = extra ? std::any_cast<NodeClip>(extra) : nullptr) {
				addTracksUnder(c.animation, nodePath(n->id, ""), clip->tracks);
			}
			if (n->type == "mixImage") imageNodes.push_back(n->id);
		}
	}
	for (int id : failed) g.remove(id);

	// Lo que da imagen y no va a ningún sitio llega a la Salida, para que se vea enseguida.
	for (int id : imageNodes) {
		const bool used = std::any_of(g.links.begin(), g.links.end(), [&](const Link& l) { return l.fromNode == id; });
		if (!used) attachImage(g, id); // ojo: puede añadir nodos (no guardar punteros a nodos)
	}
	// Un emisor pegado sin su Fluido suelta líquido en el que se edita, como uno nuevo.
	int connected = 0;
	for (int id : emitterNodes) {
		const Node* n = g.find(id);
		if (!n) continue;
		const uint32_t seed = n->bound;
		if (emitterTargets(c, seed).empty() && connectEmitterTo(c, seed, target)) ++connected;
	}
	if (connected) {
		const FluidParams* f = c.fluid(target);
		message = (connected == 1 ? std::string("El emisor pegado suelta") : std::string("Los emisores pegados sueltan")) +
			" líquido en " + (f ? f->name : std::string("el Fluido")) + ". Para cambiarlo: «Fluido» en Propiedades o su cable.";
	} else if (!fluidNames.empty()) {
		message = fluidNames.back() + " pegado, encima de lo que ya se veía.";
	}
}

void CompNodeHost::onSelect(const Node& n) {
	if (n.type == "emitter") editor.select(c.emitters, n.bound); // también se selecciona en el visor y en Propiedades
	if (n.type == "fluid" && c.fluid(n.bound)) activeFluid = n.bound; // Propiedades enseña ese Fluido
}

int CompNodeHost::animState(const Node& n, const SocketDef& s) const {
	const std::string path = inputAnimPath(n, s);
	if (path.empty()) return -1;
	if (c.animation.hasKey(path, frame)) return 2;
	return c.animation.animated(path) ? 1 : 0;
}

bool CompNodeHost::keyframe(Node& n, const SocketDef& s, bool add) {
	const std::string path = inputAnimPath(n, s);
	if (path.empty()) return false;
	CompAnimHost host(c);
	const std::string what = host.group(path) + " / " + host.label(path);
	const std::string at = " fotograma " + std::to_string(frame) + ": " + what;
	if (add) {
		NodeValue v;
		if (!host.read(path, v)) return false;
		c.animation.setKey(path, frame, v);
		message = "Keyframe en el" + at;
		return true;
	}
	if (!c.animation.removeKey(path, frame)) {
		message = "No hay keyframe en el" + at;
		return false;
	}
	message = "Keyframe quitado del" + at;
	return true;
}

int CompNodeHost::addEmitter(NodeGraph& g, glm::vec2 pos, int mode, int shape) {
	const FluidParams* f = c.fluid(activeFluid);
	if (!f) f = &c.fluids.front();
	editor.add(c.emitters, mode, shape, { 0.5f, 0.5f }, aspect, f->gravityAngle);
	const uint32_t seed = c.emitters.back().seed;
	Node& n = g.add("emitter", pos);
	n.bound = seed;
	const int id = n.id;
	if (const Node* fn = g.findBound("fluid", f->id)) g.links.push_back({ id, "emitter", fn->id, "emitters" });
	return id;
}

std::vector<NodeHost::AddEntry> CompNodeHost::addEntries() {
	std::vector<AddEntry> entries;
	entries.push_back({ "Generador", "Fluido",
		"Otra simulación de líquido, con su estilo, su viscosidad y su gravedad. Se junta con lo que ya llegaba a la Salida "
		"con un Mezclar imágenes. Conecta emisores a su entrada «Emisores».",
		[this](NodeGraph&, glm::vec2 p) {
			const int id = addFluid(c, p);
			activeFluid = c.fluids.back().id;
			message = c.fluids.back().name + " añadido. Conecta emisores a su entrada «Emisores» (o elige el Fluido de cada "
				"emisor en Propiedades).";
			return id;
		} });
	// Animación: el Recorrido pluma sale con dos keyframes de Progreso (0 % al principio del área de trabajo y 100 %
	// al final), para que en cuanto tenga trazo ya se mueva.
	entries.push_back({ "Animación", "Recorrido pluma",
		"Un trazo que dibujas en el visor (como la Pluma de After Effects) y un punto que lo recorre. Conecta sus salidas "
		"Posición X y Posición Y a las de un Emisor para que vaya por el trazo.",
		[this](NodeGraph& g, glm::vec2 p) {
			const int id = g.add("penPath", p).id;
			const Timeline& t = c.timeline;
			const std::string path = nodePath(id, "progress");
			c.animation.setKey(path, t.workStart, NodeValue(0.0f));
			c.animation.setKey(path, std::max(t.workEnd, t.workStart + 1), NodeValue(100.0f));
			message = "Recorrido pluma: haz clic en el visor para poner los puntos del trazo y conecta Posición X / Y a las "
				"de un Emisor.";
			return id;
		} });
	for (const auto& k : emitterAddKinds()) {
		const int mode = k.mode, shape = k.shape;
		entries.push_back({ "Generador", k.label, std::string(k.help) + " Sale en el centro de la imagen, conectado al Fluido que se edita.",
			[this, mode, shape](NodeGraph& g, glm::vec2 p) { return addEmitter(g, p, mode, shape); } });
	}
	// Opciones de salida: cada composición tiene una Salida; elegir la otra la sustituye, con sus cables.
	entries.push_back({ kOutputCategory, "Salida",
		"La salida normal: la imagen plana, a la resolución de la Salida del proyecto. Sustituye a la Salida "
		"equirectangular (con sus cables).",
		[this](NodeGraph&, glm::vec2 p) { return switchOutput(c, false, p, message); } });
	entries.push_back({ kOutputCategory, "Salida equirectangular",
		"Pone la composición en una esfera y saca la imagen equirectangular (2:1) para pantallas esféricas, vídeos 360° o "
		"cúpulas. Sustituye a la Salida (con sus cables). En el visor, «Vista» enseña la esfera en 3D.",
		[this](NodeGraph&, glm::vec2 p) { return switchOutput(c, true, p, message); } });
	return entries;
}

}
