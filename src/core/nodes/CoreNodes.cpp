#include "CoreNodes.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

const double kTwoPi = 6.283185307179586;

// Aleatorio que depende solo de sus números: el mismo instante da siempre lo mismo.
uint32_t mix32(uint32_t h) {
	h ^= h >> 16;
	h *= 0x7feb352dU;
	h ^= h >> 15;
	h *= 0x846ca68bU;
	h ^= h >> 16;
	return h;
}

float hash01(uint32_t seed, uint32_t node, uint32_t salt, int64_t k) {
	uint32_t h = mix32(seed * 0x9E3779B9U + 0x632BE5ABU);
	h = mix32(h ^ (node * 0x85EBCA6BU));
	h = mix32(h ^ (salt * 0xC2B2AE35U));
	h = mix32(h ^ uint32_t(k) ^ (uint32_t(uint64_t(k) >> 32) * 0x27D4EB2FU));
	return float(h >> 8) * (1.0f / 16777216.0f);
}

float smooth01(float f) {
	return f * f * (3.0f - 2.0f * f);
}

NodeValue hsvToRgb(float h, float s, float v) {
	h = float(h - std::floor(h)) * 6.0f;
	s = std::clamp(s, 0.0f, 1.0f);
	const int i = int(h) % 6;
	const float f = h - std::floor(h);
	const float p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
	switch (i) {
	case 0: return { v, t, p };
	case 1: return { q, v, p };
	case 2: return { p, v, t };
	case 3: return { p, q, v };
	case 4: return { t, p, v };
	default: return { v, p, q };
	}
}

OptionDef combo(const std::string& key, const std::string& label, std::vector<std::string> items, int def, const std::string& help) {
	OptionDef o;
	o.key = key;
	o.label = label;
	o.items = std::move(items);
	o.def = def;
	o.help = help;
	return o;
}

OptionDef checkbox(const std::string& key, const std::string& label, bool def, const std::string& help) {
	OptionDef o;
	o.key = key;
	o.label = label;
	o.def = def ? 1 : 0;
	o.help = help;
	return o;
}

}

//--------------------------------------------------------------
SocketDef numberSocket(const std::string& key, const std::string& label, float def, float min, float max,
	const std::string& format, const std::string& help) {
	SocketDef s;
	s.key = key;
	s.label = label;
	s.kind = SocketKind::Float;
	s.def = NodeValue(def);
	s.min = min;
	s.max = max;
	s.format = format;
	s.help = help;
	return s;
}

SocketDef freeSocket(const std::string& key, const std::string& label, float def, const std::string& help) {
	SocketDef s = numberSocket(key, label, def, 0.0f, 0.0f, "%.3f", help);
	s.free = true;
	return s;
}

SocketDef colorSocket(const std::string& key, const std::string& label, const NodeValue& def, const std::string& help) {
	SocketDef s;
	s.key = key;
	s.label = label;
	s.kind = SocketKind::Color;
	s.def = def;
	s.help = help;
	return s;
}

SocketDef outputSocket(const std::string& key, const std::string& label, SocketKind kind) {
	SocketDef s;
	s.key = key;
	s.label = label;
	s.kind = kind;
	return s;
}

//--------------------------------------------------------------
std::vector<NodeType> coreNodeTypes() {
	std::vector<NodeType> types;

	{
		NodeType t;
		t.key = "value";
		t.label = "Valor";
		t.category = "Entrada";
		t.help = "Un número fijo para conectarlo a varios sitios.";
		t.width = 130.0f;
		SocketDef v = freeSocket("value", "Valor", 0.5f, "Arrastra para cambiarlo. Doble clic o Ctrl+clic para escribirlo.");
		v.field = true;
		t.inputs = { v };
		t.outputs = { outputSocket("value", "Valor", SocketKind::Float) };
		t.eval = [](const EvalContext&, const Node&, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			out[0] = NodeValue(in[0].x);
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "time";
		t.label = "Tiempo";
		t.category = "Entrada";
		t.help = "Segundos desde que empezó la simulación (R reinicia).";
		t.width = 120.0f;
		t.outputs = { outputSocket("seconds", "Segundos", SocketKind::Float) };
		t.eval = [](const EvalContext& ctx, const Node&, const std::vector<NodeValue>&, std::vector<NodeValue>& out) {
			out[0] = NodeValue(ctx.time);
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "color";
		t.label = "Color";
		t.category = "Entrada";
		t.help = "Un color fijo.";
		t.width = 130.0f;
		SocketDef c = colorSocket("color", "Color", { 1.0f, 0.45f, 0.1f });
		c.field = true;
		t.inputs = { c };
		t.outputs = { outputSocket("color", "Color", SocketKind::Color) };
		t.eval = [](const EvalContext&, const Node&, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			out[0] = in[0];
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "oscillator";
		t.label = "Oscilador";
		t.category = "Control";
		t.help = "Un valor que sube y baja solo, como un LFO: conéctalo a cualquier parámetro para animarlo.";
		t.width = 175.0f;
		t.options = { combo("wave", "Forma", { "Seno", "Triángulo", "Sierra", "Cuadrada", "Ruido suave" }, 0,
			"Seno: sube y baja suave.\nTriángulo: sube y baja en línea recta.\nSierra: sube y vuelve de golpe.\n"
			"Cuadrada: salta entre Mínimo y Máximo.\nRuido suave: va y viene sin repetirse.") };
		SocketDef freq = numberSocket("frequency", "Frecuencia", 0.25f, 0.01f, 10.0f, "%.2f Hz",
			"Vueltas por segundo. 0,25 Hz = una vuelta cada 4 segundos.");
		freq.log = true;
		t.inputs = {
			freq,
			numberSocket("phase", "Fase", 0.0f, 0.0f, 1.0f, "%.2f", "Adelanta la onda. 0,5 = media vuelta (útil para que dos osciladores vayan al revés)."),
			freeSocket("min", "Mínimo", 0.0f, "Valor más bajo."),
			freeSocket("max", "Máximo", 1.0f, "Valor más alto."),
		};
		t.outputs = { outputSocket("value", "Valor", SocketKind::Float) };
		t.eval = [](const EvalContext& ctx, const Node& n, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			// Vueltas dadas hasta ahora. Con la Frecuencia animada, la suma de lo que ha ido valiendo: la onda acelera o
			// frena poco a poco (tiempo × frecuencia daría saltos al cambiarla).
			double turns = double(ctx.time) * double(in[0].x);
			double integral = 0.0;
			if (ctx.integrate && ctx.integrate(n, "frequency", nullptr, double(ctx.time), integral)) turns = integral;
			const double x = turns + double(in[1].x);
			const double f = x - std::floor(x);
			float s = 0.0f;
			switch (n.option("wave", 0)) {
			case 1: s = float(1.0 - std::abs(2.0 * f - 1.0)); break;
			case 2: s = float(f); break;
			case 3: s = f < 0.5 ? 1.0f : 0.0f; break;
			case 4: {
				const int64_t k = int64_t(std::floor(x));
				const float a = hash01(ctx.seed, uint32_t(n.id), 7u, k), b = hash01(ctx.seed, uint32_t(n.id), 7u, k + 1);
				s = a + (b - a) * smooth01(float(f));
				break;
			}
			default: s = float(0.5 + 0.5 * std::sin(kTwoPi * x)); break;
			}
			out[0] = NodeValue(in[2].x + (in[3].x - in[2].x) * s);
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "random";
		t.label = "Aleatorio";
		t.category = "Control";
		t.help = "Un valor al azar nuevo cada cierto tiempo. Con la misma semilla sale siempre la misma serie.";
		t.width = 175.0f;
		SocketDef every = numberSocket("interval", "Cada", 1.0f, 0.05f, 10.0f, "%.2f s", "Cada cuántos segundos cambia el valor.");
		every.log = true;
		SocketDef seed = freeSocket("seed", "Semilla", 0.0f, "Cambia la serie de valores al azar. Dos nodos con semillas distintas no coinciden.");
		seed.format = "%.0f";
		t.inputs = {
			every,
			freeSocket("min", "Mínimo", 0.0f, "Valor más bajo."),
			freeSocket("max", "Máximo", 1.0f, "Valor más alto."),
			numberSocket("smooth", "Suavizado", 0.0f, 0.0f, 1.0f, "%.2f", "0 = salta de golpe; 1 = pasa de un valor al siguiente poco a poco."),
			seed,
		};
		t.outputs = { outputSocket("value", "Valor", SocketKind::Float) };
		t.eval = [](const EvalContext& ctx, const Node& n, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			double x = double(ctx.time) / std::max(double(in[0].x), 0.01);
			// Con «Cada» animado: los cambios que han tocado hasta ahora, sumando poco a poco (sin saltos).
			double integral = 0.0;
			const auto perSecond = [](double every) { return 1.0 / std::max(every, 0.01); };
			if (ctx.integrate && ctx.integrate(n, "interval", perSecond, double(ctx.time), integral)) x = integral;
			const int64_t k = int64_t(std::floor(x));
			const float f = float(x - std::floor(x));
			const uint32_t salt = uint32_t(int32_t(std::lround(in[4].x))) + 101u;
			const float a = hash01(ctx.seed, uint32_t(n.id), salt, k), b = hash01(ctx.seed, uint32_t(n.id), salt, k + 1);
			const float sm = std::clamp(in[3].x, 0.0f, 1.0f);
			float w = 0.0f;
			if (sm > 0.0f) w = smooth01(std::clamp((f - (1.0f - sm)) / sm, 0.0f, 1.0f));
			const float v = a + (b - a) * w;
			out[0] = NodeValue(in[1].x + (in[2].x - in[1].x) * v);
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "math";
		t.label = "Matemáticas";
		t.category = "Conversor";
		t.help = "Operaciones con números, como el nodo Math de Blender.";
		t.width = 165.0f;
		t.options = {
			combo("op", "Operación", { "Sumar", "Restar", "Multiplicar", "Dividir", "Potencia", "Mínimo", "Máximo",
				"Módulo", "Absoluto", "Seno", "Coseno", "Redondear", "Mayor que", "Menor que" }, 2,
				"Qué hacer con A y B. Seno y Coseno usan radianes, como en Blender."),
			checkbox("clamp", "Limitar", false, "Deja el resultado entre 0 y 1."),
		};
		t.inputs = { freeSocket("a", "A", 0.5f), freeSocket("b", "B", 0.5f) };
		t.outputs = { outputSocket("value", "Valor", SocketKind::Float) };
		t.inputVisible = [](const Node& n, const SocketDef& s) {
			const int op = n.option("op", 2);
			return s.key != "b" || op < 8 || op > 11;
		};
		t.eval = [](const EvalContext&, const Node& n, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			const float a = in[0].x, b = in[1].x;
			float r = 0.0f;
			switch (n.option("op", 2)) {
			case 0: r = a + b; break;
			case 1: r = a - b; break;
			case 2: r = a * b; break;
			case 3: r = b != 0.0f ? a / b : 0.0f; break;
			case 4: r = (a < 0.0f && b != std::floor(b)) ? 0.0f : std::pow(a, b); break;
			case 5: r = std::min(a, b); break;
			case 6: r = std::max(a, b); break;
			case 7: r = b != 0.0f ? std::fmod(a, b) : 0.0f; break;
			case 8: r = std::abs(a); break;
			case 9: r = std::sin(a); break;
			case 10: r = std::cos(a); break;
			case 11: r = std::round(a); break;
			case 12: r = a > b ? 1.0f : 0.0f; break;
			case 13: r = a < b ? 1.0f : 0.0f; break;
			default: break;
			}
			if (!std::isfinite(r)) r = 0.0f;
			if (n.option("clamp", 0)) r = std::clamp(r, 0.0f, 1.0f);
			out[0] = NodeValue(r);
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "maprange";
		t.label = "Mapear rango";
		t.category = "Conversor";
		t.help = "Pasa un valor de un rango a otro, como el nodo Map Range de Blender. "
			"Por ejemplo, un oscilador de 0 a 1 convertido en un ángulo de 200° a 340°.";
		t.width = 165.0f;
		t.options = { checkbox("clamp", "Limitar", true, "El resultado no se sale del rango «A mín.» – «A máx.».") };
		t.inputs = {
			freeSocket("value", "Valor", 0.5f),
			freeSocket("fromMin", "De mín.", 0.0f),
			freeSocket("fromMax", "De máx.", 1.0f),
			freeSocket("toMin", "A mín.", 0.0f),
			freeSocket("toMax", "A máx.", 1.0f),
		};
		t.outputs = { outputSocket("result", "Resultado", SocketKind::Float) };
		t.eval = [](const EvalContext&, const Node& n, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			const float span = in[2].x - in[1].x;
			float f = span != 0.0f ? (in[0].x - in[1].x) / span : 0.0f;
			if (n.option("clamp", 1)) f = std::clamp(f, 0.0f, 1.0f);
			out[0] = NodeValue(in[3].x + (in[4].x - in[3].x) * f);
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "hsv";
		t.label = "Combinar HSV";
		t.category = "Conversor";
		t.help = "Crea un color a partir de Tono, Saturación y Valor. Un oscilador en Tono recorre la rueda de color.";
		t.width = 160.0f;
		t.inputs = {
			numberSocket("h", "Tono", 0.0f, 0.0f, 1.0f, "%.2f", "Posición en la rueda de color: 0 rojo, 0,33 verde, 0,66 azul, 1 rojo otra vez."),
			numberSocket("s", "Saturación", 1.0f, 0.0f, 1.0f),
			numberSocket("v", "Valor", 1.0f, 0.0f, 1.0f, "%.2f", "Brillo."),
		};
		t.outputs = { outputSocket("color", "Color", SocketKind::Color) };
		t.eval = [](const EvalContext&, const Node&, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			out[0] = hsvToRgb(in[0].x, in[1].x, std::max(in[2].x, 0.0f));
		};
		types.push_back(t);
	}
	{
		NodeType t;
		t.key = "mixcolor";
		t.label = "Mezclar color";
		t.category = "Color";
		t.help = "Mezcla dos colores con un factor, como el nodo Mix de Blender.";
		t.width = 165.0f;
		t.options = { combo("blend", "Fusión", { "Mezclar", "Sumar", "Multiplicar", "Trama" }, 0,
			"Mezclar: de A a B.\nSumar: aclara.\nMultiplicar: oscurece.\nTrama: aclara suave.") };
		t.inputs = {
			numberSocket("factor", "Factor", 0.5f, 0.0f, 1.0f, "%.2f", "0 = A; 1 = B (o el efecto completo)."),
			colorSocket("a", "A", NodeValue(0.5f)),
			colorSocket("b", "B", NodeValue(0.5f)),
		};
		t.outputs = { outputSocket("color", "Color", SocketKind::Color) };
		t.eval = [](const EvalContext&, const Node& n, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
			const float f = std::clamp(in[0].x, 0.0f, 1.0f);
			const NodeValue a = in[1], b = in[2];
			NodeValue r;
			switch (n.option("blend", 0)) {
			case 1: r = a + b * f; break;
			case 2: r = glm::mix(a, a * b, f); break;
			case 3: r = glm::mix(a, NodeValue(1.0f) - (NodeValue(1.0f) - a) * (NodeValue(1.0f) - b), f); break;
			default: r = glm::mix(a, b, f); break;
			}
			out[0] = r;
		};
		types.push_back(t);
	}
	return types;
}

}
