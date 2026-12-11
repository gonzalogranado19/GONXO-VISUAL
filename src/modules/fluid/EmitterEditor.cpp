#include "EmitterEditor.h"
#include "FluidNodes.h"
#include "core/Ui.h"
#include "core/anim/AnimUi.h"
#include "imgui_stdlib.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace gv {

namespace {

const ImU32 kSelected = IM_COL32(255, 160, 50, 255); // naranja, como en Blender
const ImU32 kShadow = IM_COL32(0, 0, 0, 110);

ImVec2 iv(const glm::vec2& v) {
	return ImVec2(v.x, v.y);
}

// Dirección en pantalla (y hacia abajo) para un ángulo en grados (y hacia arriba).
glm::vec2 screenDir(float deg) {
	const float r = glm::radians(deg);
	return { std::cos(r), -std::sin(r) };
}

glm::vec2 clamp01(const glm::vec2& v) {
	return glm::clamp(v, glm::vec2(0.0f), glm::vec2(1.0f));
}

float distToSegment(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b) {
	const glm::vec2 ab = b - a;
	const float t = glm::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
	return glm::length(p - (a + ab * t));
}

// Desplazamiento que mantiene el emisor entero dentro del visor.
glm::vec2 clampDelta(const Emitter& e, const glm::vec2& d) {
	glm::vec2 lo = e.a, hi = e.a;
	if (e.type == Emitter::Line) {
		lo = glm::min(e.a, e.b);
		hi = glm::max(e.a, e.b);
	}
	return glm::clamp(d, -lo, glm::vec2(1.0f) - hi);
}

// Con los bordes unidos, el centro del emisor vuelve a 0..1 (los dos extremos de una Línea juntos).
void wrapCenter(Emitter& e) {
	const float cx = e.type == Emitter::Line ? (e.a.x + e.b.x) * 0.5f : e.a.x;
	const float k = std::floor(cx);
	e.a.x -= k;
	e.b.x -= k;
}

bool samePlace(const Emitter& x, const Emitter& y) {
	return x.a == y.a && x.b == y.b && x.angle == y.angle && x.push == y.push;
}

uint32_t nextSeed(const std::vector<Emitter>& list) {
	uint32_t s = 0;
	for (const auto& e : list) s = std::max(s, e.seed);
	return s + 1;
}

bool nameUsed(const std::vector<Emitter>& list, const std::string& name) {
	for (const auto& e : list) {
		if (e.name == name) return true;
	}
	return false;
}

// "Emisor N" con el primer número libre.
// «Chorro 1», «Chorro 2»...: el primer número libre para ese nombre.
std::string nextName(const std::vector<Emitter>& list, const std::string& base) {
	for (int n = 1;; ++n) {
		const std::string name = base + " " + std::to_string(n);
		if (!nameUsed(list, name)) return name;
	}
}

// Deslizador de un parámetro del emisor: morado y con el valor de este momento si lo mueve un nodo.
bool paramSlider(bool isDriven, float liveValue, const char* label, float* v, float min, float max, const char* fmt, ImGuiSliderFlags flags) {
	if (!isDriven) return ImGui::SliderFloat(label, v, min, max, fmt, flags);
	float shownValue = liveValue;
	beginDriven();
	ImGui::SliderFloat(label, &shownValue, min, max, fmt, flags);
	endDriven();
	return false;
}

// Ojo de visibilidad, como en el Outliner de Blender.
bool eyeToggle(const char* id, bool& visible) {
	const float s = ImGui::GetFrameHeight();
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const bool pressed = ImGui::InvisibleButton(id, ImVec2(s, s));
	if (pressed) visible = !visible;
	const bool hot = ImGui::IsItemHovered();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImU32 col = ImGui::GetColorU32(visible ? ImGuiCol_Text : ImGuiCol_TextDisabled, hot ? 1.0f : 0.85f);
	const float cx = p.x + s * 0.5f, cy = p.y + s * 0.5f, w = s * 0.36f, h = s * 0.2f;
	if (visible) {
		dl->PathLineTo(ImVec2(cx - w, cy));
		dl->PathBezierCubicCurveTo(ImVec2(cx - w * 0.5f, cy - h * 1.6f), ImVec2(cx + w * 0.5f, cy - h * 1.6f), ImVec2(cx + w, cy));
		dl->PathBezierCubicCurveTo(ImVec2(cx + w * 0.5f, cy + h * 1.6f), ImVec2(cx - w * 0.5f, cy + h * 1.6f), ImVec2(cx - w, cy));
		dl->PathStroke(col, ImDrawFlags_Closed, 1.5f);
		dl->AddCircleFilled(ImVec2(cx, cy), h * 0.75f, col);
	} else {
		// Ojo cerrado: el párpado y tres pestañas.
		dl->PathLineTo(ImVec2(cx - w, cy - h * 0.3f));
		dl->PathBezierCubicCurveTo(ImVec2(cx - w * 0.5f, cy + h * 1.1f), ImVec2(cx + w * 0.5f, cy + h * 1.1f), ImVec2(cx + w, cy - h * 0.3f));
		dl->PathStroke(col, ImDrawFlags_None, 1.5f);
		for (float k : { -0.55f, 0.0f, 0.55f }) {
			dl->AddLine(ImVec2(cx + k * w, cy + h * 0.55f), ImVec2(cx + k * w * 1.25f, cy + h * 1.5f), col, 1.0f);
		}
	}
	tooltip(visible ? "Visible: suelta líquido (H oculta)" : "Oculto (Alt+H muestra todos)");
	return pressed;
}

// Nombre para una copia, como Blender: "Emisor 1" -> "Emisor 1.001".
std::string copyName(const std::vector<Emitter>& list, std::string base) {
	const size_t dot = base.rfind('.');
	if (dot != std::string::npos && base.size() - dot == 4
		&& std::all_of(base.begin() + dot + 1, base.end(), [](char c) { return c >= '0' && c <= '9'; })) {
		base = base.substr(0, dot);
	}
	for (int n = 1;; ++n) {
		char suffix[8];
		std::snprintf(suffix, sizeof(suffix), ".%03d", n % 1000);
		if (!nameUsed(list, base + suffix) || n >= 999) return base + suffix;
	}
}

}

//--------------------------------------------------------------
std::vector<std::vector<ImVec2>> mapPolyline(const ViewMap& map, const std::vector<glm::vec2>& flat) {
	std::vector<std::vector<ImVec2>> runs;
	std::vector<ImVec2> cur;
	const auto flush = [&]() {
		if (cur.size() >= 2) runs.push_back(cur);
		cur.clear();
	};
	glm::vec2 prev(0.0f);
	for (const auto& p : flat) {
		glm::vec2 s;
		if (!map.toScreen || !map.toScreen(p, s)) {
			flush();
			continue;
		}
		if (!cur.empty() && map.maxJump > 0.0f && glm::distance(s, prev) > map.maxJump) flush();
		cur.push_back(iv(s));
		prev = s;
	}
	flush();
	return runs;
}

//--------------------------------------------------------------
// Coordenadas: la composición va de 0 a 1 con y hacia arriba; la pantalla en píxeles con y hacia abajo. Sin
// Salida equirectangular, la imagen ocupa el rectángulo del visor; con ella, vmap dice dónde se ve cada punto.

bool EmitterEditor::project(const glm::vec2& flat, glm::vec2& s) const {
	return vmap.toScreen(flat, s);
}

// Píxeles por alto de imagen alrededor de un punto (las distancias de la simulación van en altos de imagen).
float EmitterEditor::scaleAt(const glm::vec2& flat) const {
	const float eps = 0.01f;
	glm::vec2 s0, s1;
	if (project(flat, s0)) {
		for (float k : { eps, -eps }) {
			if (project(flat + glm::vec2(0.0f, k), s1)) {
				const float d = glm::distance(s0, s1);
				if (vmap.maxJump <= 0.0f || d < vmap.maxJump) return std::max(d / eps, 1.0f);
			}
		}
	}
	return viewSize.y;
}

// Dirección en pantalla de un ángulo de la composición (grados, 0 = derecha, 90 = arriba) en ese punto.
glm::vec2 EmitterEditor::dirAt(const glm::vec2& flat, float degrees) const {
	const float r = glm::radians(degrees);
	const glm::vec2 d(std::cos(r) / std::max(vmap.aspect, 1e-4f), std::sin(r));
	const float eps = 0.004f;
	glm::vec2 s0, s1;
	if (project(flat, s0)) {
		for (float k : { eps, -eps }) {
			if (!project(flat + d * k, s1)) continue;
			const float len = glm::distance(s0, s1);
			if (len < 1e-3f || (vmap.maxJump > 0.0f && len > vmap.maxJump)) continue;
			return (s1 - s0) / len * (k > 0.0f ? 1.0f : -1.0f);
		}
	}
	return screenDir(degrees);
}

EmitterEditor::Gizmo EmitterEditor::gizmo(const Emitter& e) const {
	Gizmo g;
	g.flat = e.type == Emitter::Line ? (e.a + e.b) * 0.5f : e.a;
	g.visible = project(g.flat, g.c);
	if (e.type == Emitter::Line) {
		g.hasA = project(e.a, g.a);
		g.hasB = project(e.b, g.b);
		std::vector<glm::vec2> pts;
		const int n = 24;
		for (int i = 0; i <= n; ++i) pts.push_back(glm::mix(e.a, e.b, float(i) / n));
		g.line = mapPolyline(vmap, pts);
	}
	g.scale = scaleAt(g.flat);
	g.dir = dirAt(g.flat, e.angle);
	g.side = glm::vec2(-g.dir.y, g.dir.x);
	g.radius = std::sqrt(std::max(e.dropSize, 0.01f) * kDropScale) * g.scale;
	g.base = e.type == Emitter::Line ? 10.0f : g.radius;
	g.arrow = 0.3f * g.scale;
	g.tip = g.c + g.dir * (g.base + std::max(e.push, 0.0f) / kPushReference * g.arrow);
	return g;
}

//--------------------------------------------------------------
EmitterEditor::Hit EmitterEditor::hitTest(const std::vector<Emitter>& list, const glm::vec2& m) const {
	auto test = [&](int i) {
		if (!list[i].enabled) return Drag::None;
		const Emitter& e = shown(list[i]); // donde se dibuja ahora
		const Gizmo g = gizmo(e);
		// La Cometa no tiene flecha: su Dirección (la del Recorrido) se cambia en Propiedades.
		if (g.visible && e.mode != Emitter::Comet && glm::distance(m, g.tip) < 9.0f) return Drag::Arrow;
		if (e.type == Emitter::Line) {
			if (g.hasA && glm::distance(m, g.a) < 8.0f) return Drag::HandleA;
			if (g.hasB && glm::distance(m, g.b) < 8.0f) return Drag::HandleB;
			for (const auto& run : g.line) {
				for (size_t k = 1; k < run.size(); ++k) {
					if (distToSegment(m, { run[k - 1].x, run[k - 1].y }, { run[k].x, run[k].y }) < 6.0f) return Drag::Body;
				}
			}
		} else if (g.visible && glm::distance(m, g.c) < std::max(g.radius, 10.0f)) {
			return Drag::Body;
		}
		return Drag::None;
	};
	// Primero el seleccionado; después los demás, de arriba (último) a abajo.
	if (hasSelection(list)) {
		const Drag d = test(selected);
		if (d != Drag::None) return { selected, d };
	}
	for (int i = int(list.size()) - 1; i >= 0; --i) {
		if (i == selected) continue;
		const Drag d = test(i);
		if (d != Drag::None) return { i, d };
	}
	return {};
}

//--------------------------------------------------------------
void EmitterEditor::drawEmitter(ImDrawList* dl, const Emitter& e, bool isSelected, bool isHot, bool dimmed) const {
	const ImU32 col = isSelected ? kSelected : IM_COL32(255, 255, 255, dimmed ? 70 : isHot ? 235 : 150);
	const ImU32 faint = isSelected ? IM_COL32(255, 160, 50, 120) : IM_COL32(255, 255, 255, dimmed ? 30 : 70);
	const float th = isSelected ? 2.0f : 1.5f;
	// Cada trazo lleva una sombra oscura debajo para verse también sobre líquidos claros.
	auto line = [&](const glm::vec2& p, const glm::vec2& q, float w, ImU32 c) {
		dl->AddLine(iv(p), iv(q), kShadow, w + 2.0f);
		dl->AddLine(iv(p), iv(q), c, w);
	};
	auto dot = [&](const glm::vec2& p, float r, ImU32 c) {
		dl->AddCircleFilled(iv(p), r + 1.5f, kShadow);
		dl->AddCircleFilled(iv(p), r, c);
	};

	const Gizmo g = gizmo(e);
	const glm::vec2 c = g.c;
	const glm::vec2 dir = g.dir;
	const glm::vec2 side = g.side;
	const float base = g.base;
	// Recorrido: línea fina hasta donde va y viene, en la dirección deg (de la composición), con un tope en cada punta.
	// Se dibuja por puntos para que en la esfera siga su superficie.
	const auto wanderLine = [&](float deg) {
		const float w = std::clamp(e.wanderAmount, 0.0f, 1.0f) * kWanderRange; // en altos de imagen
		if (w * g.scale <= 1.0f) return;
		const float r = glm::radians(deg);
		const glm::vec2 d(std::cos(r) / std::max(vmap.aspect, 1e-4f), std::sin(r));
		std::vector<glm::vec2> pts;
		const int n = 24;
		for (int i = 0; i <= n; ++i) pts.push_back(g.flat + d * (w * (2.0f * float(i) / n - 1.0f)));
		for (const auto& run : mapPolyline(vmap, pts)) dl->AddPolyline(run.data(), int(run.size()), faint, ImDrawFlags_None, 1.0f);
		for (float k : { -1.0f, 1.0f }) {
			const glm::vec2 end = g.flat + d * (w * k);
			glm::vec2 s;
			if (!project(end, s)) continue;
			const glm::vec2 t = dirAt(end, deg);
			const glm::vec2 across(-t.y, t.x);
			dl->AddLine(iv(s - across * 4.0f), iv(s + across * 4.0f), faint, 1.0f);
		}
	};

	if (e.mode == Emitter::Comet) {
		if (!g.visible) return;
		// La bola (su tamaño) y, con Recorrido, la línea por la que va y viene. Sin flecha ni zona.
		const float r = g.radius;
		dl->AddCircle(iv(c), r, kShadow, 0, th + 2.0f);
		dl->AddCircle(iv(c), r, col, 0, th);
		dl->AddCircle(iv(c), r * 0.6f, faint, 0, 1.0f);
		dot(c, 2.5f, col);
		wanderLine(e.angle);
		if (isSelected) {
			const glm::vec2 at = c + glm::vec2(r + 6.0f, -r - ImGui::GetFontSize());
			dl->AddText(iv(at + glm::vec2(1.0f)), IM_COL32(0, 0, 0, 160), e.name.c_str());
			dl->AddText(iv(at), col, e.name.c_str());
		}
		return;
	}

	if (e.type == Emitter::Line) {
		for (const auto& run : g.line) {
			dl->AddPolyline(run.data(), int(run.size()), kShadow, ImDrawFlags_None, th + 2.5f);
			dl->AddPolyline(run.data(), int(run.size()), col, ImDrawFlags_None, th + 0.5f);
		}
		if (g.hasA) dot(g.a, isSelected ? 5.5f : 4.5f, col);
		if (g.hasB) dot(g.b, isSelected ? 5.5f : 4.5f, col);
	} else {
		if (!g.visible) return;
		const float r = g.radius;
		dl->AddCircle(iv(c), r, kShadow, 0, th + 2.0f);
		dl->AddCircle(iv(c), r, col, 0, th);
		dot(c, 2.5f, col);
		// Recorrido: hasta dónde se balancea el punto (de lado, perpendicular a la flecha).
		wanderLine(e.angle + 90.0f);
	}
	if (!g.visible) return; // sin centro a la vista no hay flecha

	// Zona: óvalo fino con el área de donde salen las gotas o los disparos.
	// El chorro continuo no la usa: siempre sale del emisor.
	const float zone = std::clamp(e.scatter, 0.0f, 1.0f);
	if (zone > 0.001f && e.mode != Emitter::Stream) {
		std::vector<glm::vec2> pts;
		const int n = 64;
		for (int i = 0; i <= n; ++i) {
			const float t = float(i) / n * 6.2831853f;
			pts.push_back(g.flat + glm::vec2(std::cos(t), std::sin(t)) * (zone * 0.5f));
		}
		for (const auto& run : mapPolyline(vmap, pts)) dl->AddPolyline(run.data(), int(run.size()), faint, ImDrawFlags_None, 1.0f);
	}

	// Flecha: ángulo = dirección, longitud = empuje. Las líneas finas marcan la apertura del chorro.
	const glm::vec2 tip = g.tip;
	const float len = glm::length(tip - c);
	if (e.burstRays > 0) {
		// Explosión: un rayo fino por cada chorro que sale a la vez (sin la irregularidad, que cambia en cada disparo).
		const int n = std::min(e.burstRays, kMaxBurstRays);
		const float spread = std::clamp(e.spread, 0.0f, 360.0f);
		const bool full = spread >= 359.5f;
		for (int k = 0; k < n; ++k) {
			float a = e.angle;
			if (full) a += 360.0f * float(k) / float(n);
			else if (n > 1) a += -0.5f * spread + spread * float(k) / float(n - 1);
			const glm::vec2 d = dirAt(g.flat, a);
			dl->AddLine(iv(c + d * base), iv(c + d * std::max(len * 0.6f, base + 8.0f)), faint, 1.0f);
		}
	} else if (e.spread > 0.5f) {
		for (float s : { -0.5f, 0.5f }) {
			const glm::vec2 d = dirAt(g.flat, e.angle + s * std::min(e.spread, 360.0f));
			dl->AddLine(iv(c + d * base), iv(c + d * std::max(len * 0.8f, base + 6.0f)), faint, 1.0f);
		}
	}
	line(c + dir * base, tip, th, col);
	const glm::vec2 back = tip - dir * 11.0f;
	dl->AddTriangleFilled(iv(tip + dir * 1.5f), iv(back + side * 6.5f), iv(back - side * 6.5f), kShadow);
	dl->AddTriangleFilled(iv(tip), iv(back + side * 5.0f), iv(back - side * 5.0f), col);

	if (isSelected) {
		const float r = e.type == Emitter::Line ? 8.0f : g.radius;
		const glm::vec2 at = c + glm::vec2(r + 6.0f, -r - ImGui::GetFontSize());
		dl->AddText(iv(at + glm::vec2(1.0f)), IM_COL32(0, 0, 0, 160), e.name.c_str());
		dl->AddText(iv(at), col, e.name.c_str());
	}
}

//--------------------------------------------------------------
bool EmitterEditor::viewer(std::vector<Emitter>& list, const ImVec2& imageMin, const ImVec2& imageSize, bool hovered, bool showOverlays,
	const ViewMap* map) {
	viewMin = { imageMin.x, imageMin.y };
	viewSize = { std::max(imageSize.x, 1.0f), std::max(imageSize.y, 1.0f) };
	if (map) {
		vmap = *map;
	} else {
		// La imagen tal cual en el rectángulo del visor.
		const glm::vec2 vMin = viewMin, vSize = viewSize;
		vmap = ViewMap();
		vmap.toScreen = [vMin, vSize](const glm::vec2& n, glm::vec2& s) {
			s = { vMin.x + n.x * vSize.x, vMin.y + (1.0f - n.y) * vSize.y };
			return true;
		};
		vmap.toFlat = [vMin, vSize](const glm::vec2& s, glm::vec2& n) {
			n = { (s.x - vMin.x) / vSize.x, 1.0f - (s.y - vMin.y) / vSize.y };
			return true;
		};
		vmap.aspect = vSize.x / vSize.y;
	}
	const float aspect = vmap.aspect;
	if (!hasSelection(list)) {
		selected = -1;
		grabbing = false;
		drag = Drag::None;
	}
	ImGuiIO& io = ImGui::GetIO();
	const glm::vec2 mouse(io.MousePos.x, io.MousePos.y);
	// Punto de la composición bajo el ratón. Fuera de ella (fuera de la esfera, o en la parte que no ocupa) se
	// queda el último: lo que se arrastra se para en el borde.
	{
		glm::vec2 mf;
		if (vmap.toFlat(mouse, mf)) {
			glm::vec2 step = mf - mouseFlat;
			if (vmap.wrapX) step.x -= std::round(step.x); // por la costura de atrás, el camino corto
			if (grabbing || drag != Drag::None) dragTotal += step;
			mouseFlat = mf;
		}
	}
	const auto onImage = [&]() {
		glm::vec2 mf;
		return vmap.toFlat(mouse, mf);
	};
	bool changed = false;
	bool clickUsed = false;

	// Lienzo invisible sobre la imagen: recoge los clics y arrastres.
	ImGui::SetCursorScreenPos(imageMin);
	ImGui::InvisibleButton("lienzo", ImVec2(viewSize.x, viewSize.y));
	const bool canvasHovered = ImGui::IsItemHovered();
	const bool activated = ImGui::IsItemActivated();
	const bool active = ImGui::IsItemActive();
	const bool deactivated = ImGui::IsItemDeactivated();

	// G (mover) en curso: el emisor sigue al ratón. Clic o Intro confirma; clic derecho o Esc cancela.
	if (grabbing) {
		Emitter& e = list[selected];
		const Emitter before = e;
		moveBy(e, dragStart, dragTotal);
		changed |= !samePlace(before, e);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)
			|| ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
			grabbing = false;
			clickUsed = true;
		} else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
			e = dragStart;
			grabbing = false;
			clickUsed = true;
			changed = !samePlace(before, e);
		}
	}

	// Clic: seleccionar (o deseleccionar en vacío) y empezar a arrastrar la parte tocada.
	if (activated && !clickUsed && !grabbing) {
		renaming = -1;
		const Hit h = showOverlays ? hitTest(list, mouse) : Hit {};
		selected = h.index;
		++picks;
		drag = h.part;
		if (h.index >= 0) {
			dragStart = list[h.index];
			dragTotal = glm::vec2(0.0f);
		}
	}
	if (active && drag != Drag::None && hasSelection(list) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
		Emitter& e = list[selected];
		const Emitter before = e;
		// Un extremo de la Línea: donde está el ratón (con los bordes unidos, por el lado más cerca del otro extremo).
		const auto handle = [&](const glm::vec2& other) {
			glm::vec2 p = mouseFlat;
			if (vmap.wrapX) {
				p.x += std::round(other.x - p.x);
				p.y = std::clamp(p.y, 0.0f, 1.0f);
				return p;
			}
			return clamp01(p);
		};
		switch (drag) {
		case Drag::Body:
			moveBy(e, dragStart, dragTotal);
			break;
		case Drag::HandleA:
			e.a = handle(e.b);
			if (vmap.wrapX) wrapCenter(e);
			break;
		case Drag::HandleB:
			e.b = handle(e.a);
			if (vmap.wrapX) wrapCenter(e);
			break;
		case Drag::Arrow: {
			// La punta de la flecha marca dirección y empuje. Ctrl: ángulo en pasos de 15°. Se mide en la composición
			// (en altos de imagen), así vale también sobre la esfera.
			const Gizmo g = gizmo(shown(e));
			glm::vec2 v = mouseFlat - g.flat;
			if (vmap.wrapX) v.x -= std::round(v.x);
			v.x *= aspect;
			const float len = glm::length(v) * g.scale; // en píxeles
			if (len > 2.0f) {
				float a = glm::degrees(std::atan2(v.y, v.x));
				if (io.KeyCtrl) a = std::round(a / 15.0f) * 15.0f;
				// Las vueltas se suman: dar la vuelta entera con la flecha deja 360° más (como en After Effects).
				e.angle = limitAngle(nearestAngle(a, e.angle));
			}
			e.push = std::clamp(std::max(len - g.base, 0.0f) / g.arrow * kPushReference, 0.0f, 2000.0f);
			break;
		}
		default:
			break;
		}
		changed |= !samePlace(before, e);
	}
	if (deactivated || !active) drag = Drag::None;

	// Atajos de Blender con el ratón sobre el visor.
	if (hovered && !io.WantTextInput && !grabbing && drag == Drag::None) {
		if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_A)) {
			addPos = onImage() ? clamp01(mouseFlat) : glm::vec2(0.5f);
			ImGui::OpenPopup("anadir_emisor");
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_G)) {
			startGrab(list);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_D)) {
			if (duplicateSelected(list)) {
				changed = true;
				startGrab(list);
			}
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_X) || ImGui::IsKeyChordPressed(ImGuiKey_Delete)) {
			changed |= deleteSelected(list);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_H)) {
			changed |= hideSelected(list);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_H)) {
			changed |= revealAll(list);
		}
	}
	if (ImGui::BeginPopup("anadir_emisor")) {
		ImGui::TextDisabled("Añadir");
		ImGui::Separator();
		changed |= addMenuItems(list, addPos, aspect);
		ImGui::EndPopup();
	}

	// Gizmos (ocultos con «Overlays»). Nunca salen en la exportación: se dibujan solo en la interfaz.
	Hit hot;
	if (showOverlays && canvasHovered && !active && !grabbing) {
		hot = hitTest(list, mouse);
		if (hot.index >= 0) ImGui::SetMouseCursor(hot.part == Drag::Arrow ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_ResizeAll);
	}
	if (showOverlays) {
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 imageMax(imageMin.x + viewSize.x, imageMin.y + viewSize.y);
		dl->PushClipRect(imageMin, imageMax, true);
		// Atenuados: los que no sueltan líquido (otro está en Solo, o su nodo no está conectado al Fluido).
		bool anySolo = false, anyVisible = false;
		for (const auto& e : list) {
			anySolo |= e.enabled && connected(e) && e.solo;
			anyVisible |= e.enabled;
		}
		for (int i = 0; i < int(list.size()); ++i) {
			const Emitter& e = list[i];
			if (i == selected || !e.enabled) continue;
			drawEmitter(dl, shown(e), false, hot.index == i, (anySolo && !e.solo) || !connected(e));
		}
		if (hasSelection(list) && list[selected].enabled) {
			const Emitter& e = list[selected];
			drawEmitter(dl, shown(e), true, false, (anySolo && !e.solo) || !connected(e));
		}
		if (!anyVisible) {
			const char* hint = "Mayús+A: añadir emisor";
			const ImVec2 ts = ImGui::CalcTextSize(hint);
			const ImVec2 at(imageMin.x + (viewSize.x - ts.x) * 0.5f, imageMin.y + (viewSize.y - ts.y) * 0.5f);
			dl->AddText(ImVec2(at.x + 1, at.y + 1), IM_COL32(0, 0, 0, 160), hint);
			dl->AddText(at, IM_COL32(255, 255, 255, 200), hint);
		}
		dl->PopClipRect();
	}
	return changed;
}

//--------------------------------------------------------------
void EmitterEditor::startGrab(std::vector<Emitter>& list) {
	if (!hasSelection(list) || !list[selected].enabled) return;
	grabbing = true;
	dragStart = list[selected];
	dragTotal = glm::vec2(0.0f);
}

// Mueve el emisor d (en la composición) desde como estaba al empezar, sin salirse de la imagen. Con los bordes
// unidos puede pasar por la costura: sale por un lado y entra por el otro.
void EmitterEditor::moveBy(Emitter& e, const Emitter& start, const glm::vec2& d) const {
	glm::vec2 c = clampDelta(start, d);
	if (vmap.wrapX) c.x = d.x;
	e.a = start.a + c;
	e.b = start.type == Emitter::Line ? start.b + c : e.a;
	if (vmap.wrapX) wrapCenter(e);
}

bool EmitterEditor::addMenuItems(std::vector<Emitter>& list, glm::vec2 pos, float aspect) {
	bool changed = false;
	ImGui::TextDisabled("Emisor");
	for (const auto& k : emitterAddKinds()) {
		if (ImGui::MenuItem(k.label)) changed |= add(list, k.mode, k.shape, pos, aspect, defaultAngle);
		if (ImGui::BeginItemTooltip()) {
			ImGui::TextUnformatted(k.help);
			ImGui::EndTooltip();
		}
	}
	return changed;
}

bool EmitterEditor::add(std::vector<Emitter>& list, int mode, int shape, glm::vec2 pos, float aspect, float angle) {
	Emitter e = makeEmitterOfMode(mode, shape, pos, angle, aspect, nextSeed(list));
	e.name = nextName(list, emitterModeBaseName(mode));
	list.push_back(e);
	selected = int(list.size()) - 1;
	++picks;
	renaming = -1;
	return true;
}

bool EmitterEditor::duplicateSelected(std::vector<Emitter>& list) {
	if (!hasSelection(list)) return false;
	if (!duplicate(list, list[selected].seed)) return false;
	++picks; // la copia queda elegida (desde el visor o la lista; desde los nodos lo decide el editor de nodos)
	return true;
}

bool EmitterEditor::deleteSelected(std::vector<Emitter>& list) {
	if (!hasSelection(list)) return false;
	return remove(list, list[selected].seed);
}

void EmitterEditor::select(const std::vector<Emitter>& list, uint32_t seed) {
	for (int i = 0; i < int(list.size()); ++i) {
		if (list[i].seed == seed && i != selected) {
			selected = i;
			grabbing = false;
			drag = Drag::None;
			renaming = -1;
		}
	}
}

bool EmitterEditor::remove(std::vector<Emitter>& list, uint32_t seed) {
	for (int i = 0; i < int(list.size()); ++i) {
		if (list[i].seed != seed) continue;
		list.erase(list.begin() + i);
		if (selected == i) selected = -1;
		else if (selected > i) --selected;
		grabbing = false;
		drag = Drag::None;
		renaming = -1;
		return true;
	}
	return false;
}

uint32_t EmitterEditor::duplicate(std::vector<Emitter>& list, uint32_t seed) {
	for (const auto& src : list) {
		if (src.seed != seed) continue;
		Emitter e = src;
		e.name = copyName(list, e.name);
		e.seed = nextSeed(list);
		e.enabled = true;
		list.push_back(e);
		selected = int(list.size()) - 1;
		renaming = -1;
		return e.seed;
	}
	return 0;
}

uint32_t EmitterEditor::paste(std::vector<Emitter>& list, Emitter e) {
	const bool seedUsed = std::any_of(list.begin(), list.end(), [&](const Emitter& x) { return x.seed == e.seed; });
	if (seedUsed || e.seed == 0) e.seed = nextSeed(list);
	if (nameUsed(list, e.name)) e.name = copyName(list, e.name);
	list.push_back(e);
	selected = int(list.size()) - 1;
	renaming = -1;
	return e.seed;
}

const Emitter& EmitterEditor::shown(const Emitter& e) const {
	const Emitter* now = drive ? drive->emitter(e.seed) : nullptr;
	return now ? *now : e;
}

bool EmitterEditor::connected(const Emitter& e) const {
	return !drive || drive->isActive(e.seed);
}

bool EmitterEditor::driven(const Emitter& e, const char* key) const {
	return drive && drive->emitterIsDriven(e.seed, key);
}

bool EmitterEditor::hideSelected(std::vector<Emitter>& list) {
	if (!hasSelection(list) || !list[selected].enabled) return false;
	list[selected].enabled = false;
	selected = -1;
	return true;
}

bool EmitterEditor::revealAll(std::vector<Emitter>& list) {
	bool changed = false;
	for (auto& e : list) {
		if (!e.enabled) {
			e.enabled = true;
			changed = true;
		}
	}
	return changed;
}

void EmitterEditor::reset(const std::vector<Emitter>& list) {
	if (!hasSelection(list)) selected = -1;
	grabbing = false;
	drag = Drag::None;
	renaming = -1;
}

//--------------------------------------------------------------
bool angleDial(const char* label, float& degrees, const char* helpText) {
	ImGui::PushID(label);
	ImGuiIO& io = ImGui::GetIO();
	const float h = ImGui::GetFrameHeight();
	const float r = h * 0.95f;
	const ImVec2 p = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("dial", ImVec2(r * 2.0f, r * 2.0f));
	const bool active = ImGui::IsItemActive(), hot = ImGui::IsItemHovered();
	const glm::vec2 c(p.x + r, p.y + r);
	bool changed = false;
	if (active) {
		const float dx = io.MousePos.x - c.x, dy = c.y - io.MousePos.y;
		if (dx * dx + dy * dy > 9.0f) {
			float a = glm::degrees(std::atan2(dy, dx));
			if (io.KeyCtrl) a = std::round(a / 15.0f) * 15.0f;
			a = limitAngle(nearestAngle(a, degrees)); // dando vueltas al dial se suman vueltas
			if (a != degrees) {
				degrees = a;
				changed = true;
			}
		}
	}
	if (hot || active) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	tooltip("Arrastra para girar (Ctrl: pasos de 15°)");

	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddCircleFilled(iv(c), r, ImGui::GetColorU32(active ? ImGuiCol_FrameBgActive : hot ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg));
	for (int k = 0; k < 4; ++k) {
		const glm::vec2 d = screenDir(k * 90.0f);
		dl->AddLine(iv(c + d * (r - 4.0f)), iv(c + d * r), ImGui::GetColorU32(ImGuiCol_TextDisabled), 1.0f);
	}
	const glm::vec2 d = screenDir(degrees);
	const ImU32 needle = ImGui::GetColorU32(ImGuiCol_SliderGrabActive);
	dl->AddLine(iv(c), iv(c + d * (r - 3.0f)), needle, 2.0f);
	dl->AddCircleFilled(iv(c + d * (r - 3.0f)), 3.0f, needle);
	dl->AddCircleFilled(iv(c), 2.0f, needle);

	// Casilla numérica al lado, centrada en altura con el dial.
	ImGui::SameLine();
	const float y = ImGui::GetCursorPosY() + r - h * 0.5f;
	ImGui::SetCursorPosY(y);
	// Vueltas y grados, como la Rotación de After Effects («1x +90°»).
	float v = degrees;
	if (angleTurnsInput(label, v)) {
		degrees = v;
		changed = true;
	}
	if (helpText) {
		// A la altura de la casilla, no del dial.
		ImGui::SameLine();
		ImGui::SetCursorPosY(y + ImGui::GetStyle().FramePadding.y);
		ImGui::TextDisabled("(?)");
		if (ImGui::BeginItemTooltip()) {
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
			ImGui::TextUnformatted(helpText);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}
	ImGui::PopID();
	return changed;
}

//--------------------------------------------------------------
bool EmitterEditor::listPanel(std::vector<Emitter>& list, float aspect) {
	bool changed = false;
	if (!hasSelection(list)) selected = -1;
	if (renaming >= int(list.size())) renaming = -1;

	// Lista de emisores, como el Outliner: nombre (doble clic para renombrar), ojo y solo.
	const float row = ImGui::GetFrameHeight();
	const float rowH = row + ImGui::GetStyle().CellPadding.y * 2.0f;
	const int rows = std::clamp(int(list.size()), 3, 8);
	const ImGuiTableFlags flags = ImGuiTableFlags_BordersOuter | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
	if (ImGui::BeginTable("lista_emisores", 3, flags, ImVec2(0.0f, rowH * (rows + 1) + 6.0f))) {
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Emisor", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Ver", ImGuiTableColumnFlags_WidthFixed, row);
		ImGui::TableSetupColumn("Solo", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableHeadersRow();
		for (int i = 0; i < int(list.size()); ++i) {
			Emitter& e = list[i];
			ImGui::PushID(int(e.seed));
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::AlignTextToFramePadding();
			if (renaming == i) {
				if (renameFocus) {
					ImGui::SetKeyboardFocusHere();
					renameFocus = false;
				}
				ImGui::SetNextItemWidth(-FLT_MIN);
				const std::string before = e.name;
				ImGui::InputText("##nombre", &e.name, ImGuiInputTextFlags_AutoSelectAll);
				changed |= e.name != before;
				if (ImGui::IsItemDeactivated()) {
					if (e.name.empty()) e.name = before.empty() ? "Emisor" : before;
					renaming = -1;
				}
			} else {
				if (!e.enabled) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
				const std::string note = connected(e) ? (listNote ? listNote(e) : std::string()) : std::string("  (sin conectar)");
				const std::string label = std::string(e.type == Emitter::Line ? "/  " : "o  ") + e.name + note;
				if (ImGui::Selectable(label.c_str(), selected == i, ImGuiSelectableFlags_AllowDoubleClick)) {
					selected = i;
					++picks;
					grabbing = false;
					if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
						renaming = i;
						renameFocus = true;
					}
				}
				if (!e.enabled) ImGui::PopStyleColor();
				tooltip(connected(e) ? "Clic: seleccionar · Doble clic: cambiar el nombre"
				                  : "No va a ningún Fluido: no suelta líquido. Elige su Fluido en sus propiedades "
				                    "(o conecta su nodo a Fluido › Emisores en el panel Nodos).");
			}
			ImGui::TableSetColumnIndex(1);
			if (eyeToggle("##ver", e.enabled)) {
				changed = true;
				if (!e.enabled && selected == i) grabbing = false;
			}
			ImGui::TableSetColumnIndex(2);
			changed |= ImGui::Checkbox("##solo", &e.solo);
			tooltip("Solo: si hay alguno marcado, solo sueltan líquido los marcados");
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	const float gap = ImGui::GetStyle().ItemSpacing.x;
	const float bw = std::max((ImGui::GetContentRegionAvail().x - gap * 2.0f) / 3.0f, 10.0f);
	if (ImGui::Button("+ Añadir", ImVec2(bw, 0))) ImGui::OpenPopup("anadir_emisor");
	tooltip("Añadir un emisor en el centro: Gotas, Chorro continuo, Disparos o Disparo único (en el visor: Mayús+A)");
	if (ImGui::BeginPopup("anadir_emisor")) {
		changed |= addMenuItems(list, { 0.5f, 0.5f }, aspect);
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!hasSelection(list));
	if (ImGui::Button("Duplicar", ImVec2(bw, 0))) changed |= duplicateSelected(list);
	tooltip("Duplicar el emisor seleccionado (en el visor: Mayús+D)");
	ImGui::SameLine();
	if (ImGui::Button("Borrar", ImVec2(bw, 0))) changed |= deleteSelected(list);
	tooltip("Borrar el emisor seleccionado (en el visor: X o Supr)");
	ImGui::EndDisabled();
	if (list.empty()) ImGui::TextDisabled("No hay emisores. Pon el ratón en el visor y pulsa Mayús+A.");
	return changed;
}

bool EmitterEditor::selectedPanel(std::vector<Emitter>& list, float aspect) {
	if (!hasSelection(list)) return false;
	return emitterProperties(list[selected], aspect);
}

//--------------------------------------------------------------
bool EmitterEditor::emitterProperties(Emitter& e, float aspect) {
	bool changed = false;
	ImGui::PushItemWidth(-ImGui::GetFontSize() * 11.0f);

	const std::string before = e.name;
	ImGui::InputText("Nombre", &e.name);
	changed |= e.name != before;
	if (ImGui::IsItemDeactivated() && e.name.empty()) {
		e.name = "Emisor";
		changed = true;
	}

	// Tipo: cómo suelta el líquido. Cambiarlo conserva posición, color, keyframes y cables.
	{
		const auto& order = emitterModeOrder();
		const int current = int(std::find(order.begin(), order.end(), e.mode) - order.begin());
		if (ImGui::BeginCombo("Tipo", emitterModeLabel(e.mode))) {
			for (int i = 0; i < int(order.size()); ++i) {
				if (ImGui::Selectable(emitterModeLabel(order[i]), i == current) && order[i] != e.mode) {
					setEmitterMode(e, order[i]);
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		help("Gotas: gotas sueltas sin parar.\n"
			"Chorro continuo: sale seguido, como una manguera; eliges cuándo empieza y cuánto dura.\n"
			"Disparos: un chorro rápido cada cierto tiempo (Separación), que avanza como un cometa.\n"
			"Disparo único: un solo golpe de líquido, en su Momento, con su Fuerza y su Duración.\n"
			"Cometa: una bola que se mueve (keyframes de posición, un oscilador o Recorrido) y deja una estela "
			"según lo rápido que va.\n"
			"Cambiar el tipo conserva la posición, el color, los keyframes y los cables.");
	}
	if (fluidPicker) changed |= fluidPicker(e);

	const int mode = e.mode;
	const bool drops = mode == Emitter::Drops;
	const bool comet = mode == Emitter::Comet;
	if (!comet) {
		int type = e.type;
		const char* types[] = { "Punto", "Línea" };
		if (ImGui::Combo("Forma", &type, types, 2) && type != e.type) {
			if (type == Emitter::Line) {
				const Emitter line = makeEmitter(Emitter::Line, e.a, e.angle, aspect, e.seed);
				e.a = line.a;
				e.b = line.b;
			} else {
				e.a = (e.a + e.b) * 0.5f;
				e.b = e.a;
			}
			e.type = type;
			changed = true;
		}
		help("Punto: el líquido sale de un sitio.\nLínea: sale repartido a lo largo de un segmento "
			"(el chorro continuo, por toda la línea a la vez, como una cortina).");
	}

	// Lo que mueve un nodo se ve en morado con el valor de este momento (now) y no se edita a mano.
	const Emitter& now = shown(e);
	const ImGuiSliderFlags keep = ImGuiSliderFlags_AlwaysClamp; // sin salirse del rango
	// Deslizador con su rombo de keyframe a la izquierda.
	const auto slider = [&](const char* key, float liveValue, const char* label, float* v, float min, float max, const char* fmt,
		ImGuiSliderFlags flags) {
		animBegin(emitterPath(e.seed, key));
		const bool c = paramSlider(driven(e, key), liveValue, label, v, min, max, fmt, flags);
		animEnd();
		return c;
	};
	// La posición se anima con X e Y juntas (el centro del emisor; en Línea, mueve los dos extremos).
	const std::vector<std::string> posPaths { emitterPath(e.seed, "x"), emitterPath(e.seed, "y") };
	const bool posDriven = driven(e, "x") || driven(e, "y");
	if (e.type == Emitter::Line) {
		if (posDriven) {
			glm::vec2 a = now.a, b = now.b;
			animBegin(posPaths);
			beginDriven();
			ImGui::DragFloat2("Inicio", &a.x, 0.002f, 0.0f, 1.0f, "%.3f", keep);
			endDriven();
			animEnd();
			animBegin(posPaths);
			beginDriven();
			ImGui::DragFloat2("Final", &b.x, 0.002f, 0.0f, 1.0f, "%.3f", keep);
			endDriven();
			animEnd();
		} else {
			animBegin(posPaths);
			changed |= ImGui::DragFloat2("Inicio", &e.a.x, 0.002f, 0.0f, 1.0f, "%.3f", keep);
			animEnd();
			help("Extremo de la línea (X, Y). 0,0 = abajo a la izquierda; 1,1 = arriba a la derecha. También se arrastra en el visor.\n"
				"El rombo anima la posición del centro de la línea.");
			animBegin(posPaths);
			changed |= ImGui::DragFloat2("Final", &e.b.x, 0.002f, 0.0f, 1.0f, "%.3f", keep);
			animEnd();
			help("El otro extremo de la línea.");
		}
	} else if (posDriven) {
		// X e Y por separado: la que mueve un nodo, en morado; la otra se sigue editando a mano.
		const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
		const float w = (ImGui::CalcItemWidth() - spacing) * 0.5f;
		animBegin(posPaths);
		ImGui::PushID("posicion");
		for (int i = 0; i < 2; ++i) {
			if (i) ImGui::SameLine(0.0f, spacing);
			ImGui::SetNextItemWidth(w);
			const char* id = i ? "##y" : "##x";
			if (driven(e, i ? "y" : "x")) {
				float v = now.a[i];
				beginDriven();
				ImGui::DragFloat(id, &v, 0.002f, 0.0f, 1.0f, "%.3f", keep);
				endDriven();
			} else if (ImGui::DragFloat(id, &e.a[i], 0.002f, 0.0f, 1.0f, "%.3f", keep)) {
				e.b[i] = e.a[i];
				changed = true;
			}
		}
		ImGui::SameLine(0.0f, spacing);
		ImGui::TextUnformatted("Posición");
		ImGui::PopID();
		animEnd();
	} else {
		animBegin(posPaths);
		if (ImGui::DragFloat2("Posición", &e.a.x, 0.002f, 0.0f, 1.0f, "%.3f", keep)) {
			e.b = e.a;
			changed = true;
		}
		animEnd();
		help(comet
			? "X, Y de la bola dentro de la imagen. 0,0 = abajo a la izquierda; 1,1 = arriba a la derecha.\n"
			  "Para que se mueva: con el ratón en el visor, I pone un keyframe de posición; cambia de fotograma, mueve la "
			  "bola (G o arrastrando) y pulsa I otra vez. F9 en la línea de tiempo suaviza la llegada y la salida: "
			  "frena la bola y la estela se afina. También sirve un Oscilador en Posición X / Y, o el Recorrido.\n"
			  "La línea de puntos del visor es su trayectoria: un punto por fotograma (más separados = más rápido)."
			: "X, Y dentro de la imagen. 0,0 = abajo a la izquierda; 1,1 = arriba a la derecha. También se arrastra en el visor (o G).\n"
			  "Con el ratón en el visor, I pone un keyframe de posición al emisor seleccionado.");
	}

	const char* dirHelp = comet
		? "Hacia dónde va y viene la bola con el Recorrido: 0° derecha, 90° arriba, 180° izquierda, 270° abajo. "
		  "Sin Recorrido no se usa."
		: "Hacia dónde salen las gotas: 0° derecha, 90° arriba, 180° izquierda, 270° abajo. "
		  "En el visor, arrastra la punta de la flecha (Ctrl: pasos de 15°).";
	animBegin(emitterPath(e.seed, "angle"), ImGui::GetFrameHeight() * 1.9f);
	if (driven(e, "angle")) {
		float a = now.angle;
		beginDriven();
		angleDial("Dirección", a, dirHelp);
		endDriven();
	} else {
		changed |= angleDial("Dirección", e.angle, dirHelp);
	}
	animEnd();
	// Los nombres cambian con el tipo (los mismos que en Nodos y en la línea de tiempo).
	const auto label = [&](const char* key) {
		static std::string text;
		text = emitterParamLabel(e, key, false);
		return text.c_str();
	};
	if (comet) {
		ImGui::SeparatorText("Bola");
		changed |= slider("dropSize", now.dropSize, "Tamaño", &e.dropSize, 0.3f, 12.0f, "%.2f", keep);
		help("Tamaño de la bola. Es el círculo que se ve en el visor.");
		changed |= slider("ballAmount", now.ballAmount, "Intensidad", &e.ballAmount, 0.0f, 3.0f, "%.2f", keep);
		help("Lo que brilla la bola. 0 = la bola no se ve: solo su estela.");
		changed |= slider("drag", now.drag, "Arrastre", &e.drag, 0.0f, 1.0f, "%.2f", keep);
		help("Cuánto se lleva la bola el líquido que toca: al pasar deja remolinos detrás. "
			"0 = lo atraviesa sin moverlo; 1 = lo arrastra entero. Quieta, frena el líquido como un objeto.");
		ImGui::SeparatorText("Estela");
		changed |= slider("trailAmount", now.trailAmount, "Estela", &e.trailAmount, 0.0f, 3.0f, "%.2f", keep);
		help("Cuánta tinta deja la bola al moverse. Cuanto más rápido va, más estela (y más ancha). 0 = sin estela.");
		changed |= slider("trailWidth", now.trailWidth, "Ancho", &e.trailWidth, 0.05f, 2.0f, "%.2f", keep);
		help("Ancho de la estela: 1 = tan ancha como la bola. A poca velocidad sale la mitad de ancha.");
		changed |= slider("trailMinSpeed", now.trailMinSpeed, "Velocidad mínima", &e.trailMinSpeed, 0.0f, 2.0f, "%.2f", keep);
		help("Más despacio que esto, la bola no deja estela.\n"
			"Velocidades en altos de imagen por segundo: 1 = cruza la imagen de arriba abajo en un segundo.");
		changed |= slider("trailMaxSpeed", now.trailMaxSpeed, "Velocidad máxima", &e.trailMaxSpeed, 0.05f, 5.0f, "%.2f",
			ImGuiSliderFlags_Logarithmic | keep);
		help("A esta velocidad (o más), la estela sale con toda su fuerza y su ancho, y con «Según velocidad» el color "
			"llega al Color rápido. Entre la mínima y la máxima, va creciendo.");
	}
	if (!comet) {
		changed |= slider("spread", now.spread, "Apertura", &e.spread, 0.0f, 360.0f, "%.0f°", keep);
		help(mode == Emitter::Stream
			? "Cuánto se mueve la boca del chorro de lado a lado, como una manguera que se agita. 0° = recto."
			: "Ancho del chorro. 0° = todas en la misma dirección; 360° = en cualquier dirección.");
		if (now.burstRays > 0) {
			ImGui::TextDisabled("Explosión: %d rayos a la vez (nodo Explosión).", now.burstRays);
		}
		changed |= slider("push", now.push, label("push"), &e.push, 0.0f, kPushReference, "%.0f", ImGuiSliderFlags_None);
		help(mode == Emitter::Single ? "Fuerza del disparo: lo rápido y lejos que sale. Es la longitud de la flecha en el visor."
			: drops ? "Fuerza con la que salen las gotas. Es la longitud de la flecha en el visor."
			        : "Velocidad con la que sale el líquido. Es la longitud de la flecha en el visor.");
	}

	if (comet) {
		// Bola y Estela, arriba.
	} else if (mode == Emitter::Stream) {
		changed |= slider("rate", now.rate, label("rate"), &e.rate, 0.1f, 30.0f, "%.2f", ImGuiSliderFlags_Logarithmic | keep);
		help("Cuánto líquido sale cada segundo. 1 = normal; más alto = un chorro más cargado y brillante.");
		changed |= slider("dropSize", now.dropSize, label("dropSize"), &e.dropSize, 0.3f, 12.0f, "%.2f", keep);
		help("Grosor del chorro. Es el círculo que se ve alrededor del emisor punto.");
		ImGui::SeparatorText("Tiempo");
		changed |= slider("shotStart", now.shotStart, label("shotStart"), &e.shotStart, 0.0f, 120.0f, "%.1f s", ImGuiSliderFlags_None);
		help("Segundo de la línea de tiempo en el que empieza a salir el chorro. 0 = desde el principio.");
		changed |= slider("streamLength", now.streamLength, "Duración", &e.streamLength, 0.0f, 120.0f,
			e.streamLength <= 0.0f ? "sin fin" : "%.1f s", ImGuiSliderFlags_None);
		help("Cuántos segundos está saliendo el chorro, sin parar. 0 = sin fin.");
	} else if (mode == Emitter::Shots) {
		changed |= slider("dropSize", now.dropSize, label("dropSize"), &e.dropSize, 0.3f, 12.0f, "%.2f", keep);
		help("Grosor de cada disparo. Es el círculo que se ve alrededor del emisor punto.");
		changed |= slider("sizeVariation", now.sizeVariation, label("sizeVariation"), &e.sizeVariation, 0.0f, 1.0f, "%.2f", keep);
		help("0 = todos los disparos iguales; 1 = unos mucho más gruesos que otros.");
		ImGui::SeparatorText("Tiempo");
		changed |= slider("shotStart", now.shotStart, label("shotStart"), &e.shotStart, 0.0f, 120.0f, "%.1f s", ImGuiSliderFlags_None);
		help("Segundo de la línea de tiempo en el que sale el primer disparo. 0 = enseguida.");
		changed |= slider("interval", now.interval, "Separación", &e.interval, 0.05f, 20.0f, "%.2f s", ImGuiSliderFlags_Logarithmic | keep);
		help("Segundos entre un disparo y el siguiente. 0,5 = dos disparos por segundo.");
		changed |= slider("irregularity", now.irregularity, "Irregularidad", &e.irregularity, 0.0f, 1.0f, "%.2f", keep);
		help("0 = un disparo cada Separación exacta, como un metrónomo.\n"
			"1 = cada espera es al azar, entre la mitad y vez y media de la Separación.");
		changed |= ImGui::SliderInt("Número de disparos", &e.shotCount, 0, 50, e.shotCount == 0 ? "sin fin" : "%d", keep);
		help("Cuántos disparos lanza en total. 0 = sin fin.\nPara uno solo, usa el tipo «Disparo único».");
		changed |= slider("shotLength", now.shotLength, "Duración", &e.shotLength, 0.05f, 2.0f, "%.2f s", keep);
		help("Cuánto dura cada disparo. Más largo = cometa más larga y más líquido.");
	} else if (mode == Emitter::Single) {
		changed |= slider("dropSize", now.dropSize, label("dropSize"), &e.dropSize, 0.3f, 12.0f, "%.2f", keep);
		help("Grosor del disparo. Es el círculo que se ve alrededor del emisor punto.");
		ImGui::SeparatorText("Tiempo");
		changed |= slider("shotStart", now.shotStart, label("shotStart"), &e.shotStart, 0.0f, 120.0f, "%.1f s", ImGuiSliderFlags_None);
		help("Segundo de la línea de tiempo en el que sale el disparo. 0 = nada más empezar.");
		changed |= slider("shotLength", now.shotLength, "Duración", &e.shotLength, 0.05f, 2.0f, "%.2f s", keep);
		help("Cuánto dura el disparo. Más largo = más cantidad de líquido y una cometa más larga.");
	} else {
		changed |= slider("rate", now.rate, label("rate"), &e.rate, 0.1f, 30.0f, "%.1f", ImGuiSliderFlags_Logarithmic | keep);
		help("Cuántas gotas suelta el emisor cada segundo.");
		changed |= slider("dropSize", now.dropSize, label("dropSize"), &e.dropSize, 0.3f, 12.0f, "%.2f", keep);
		help("Es el círculo que se ve alrededor del emisor punto.");
		changed |= slider("sizeVariation", now.sizeVariation, label("sizeVariation"), &e.sizeVariation, 0.0f, 1.0f, "%.2f", keep);
		help("0 = todas las gotas iguales; 1 = unas mucho más grandes que otras.");
	}

	ImGui::SeparatorText("Lugar");
	if (emitterParamUsed(e, "scatter")) {
		changed |= slider("scatter", now.scatter, "Zona", &e.scatter, 0.0f, 1.0f, "%.2f", keep);
		help("De dónde sale cada gota o disparo. 0 = del emisor; 1 = de cualquier sitio de la imagen "
			"(con el emisor en el centro). Es el óvalo fino del visor.");
	}
	changed |= slider("wanderAmount", now.wanderAmount, "Recorrido", &e.wanderAmount, 0.0f, 1.0f, "%.2f", keep);
	help(comet ? "La bola va y viene sola en la Dirección (la línea fina del visor), sin keyframes. Va más rápido por el "
	             "centro que en los extremos, así que la estela sale en el centro. 0 = quieta (se mueve solo con keyframes "
	             "o nodos)."
		: e.type == Emitter::Line
		? (mode == Emitter::Stream
			? "0 = el chorro sale por toda la línea. Más alto = la boca se estrecha y va y viene de punta a punta."
			: "0 = gotas por toda la línea. Más alto = salen de un punto que va y viene de punta a punta.")
		: "Cuánto se balancea el punto de lado a lado (la línea fina del visor).");
	changed |= slider("wanderSpeed", now.wanderSpeed, "Vel. recorrido", &e.wanderSpeed, 0.0f, 5.0f, "%.2f", keep);
	help("Lo rápido que va y viene el recorrido.");
	ImGui::SeparatorText("Color");
	animBegin(emitterPath(e.seed, "color"));
	if (driven(e, "color")) {
		ofFloatColor c = now.color;
		beginDriven();
		colorEdit("Color", c);
		endDriven();
	} else {
		changed |= colorEdit("Color", e.color);
	}
	animEnd();
	help(comet ? "Color de la bola y de su estela, en todos los estilos: el estilo del Fluido solo cambia la textura."
		: "Color del líquido que suelta este emisor, en todos los estilos: el estilo del Fluido solo cambia la textura "
		  "(metal, miel, tinta...), nunca el color.\n"
		  "Con «Al azar» o «Rueda» cambia el tono, pero se mantienen la saturación y el brillo de este color.");
	// «Según velocidad» solo tiene sentido en la Cometa; en los demás tipos se ve (y funciona) como Fijo.
	const char* colorModes[] = { "Fijo", "Al azar", "Rueda", "Según velocidad" };
	int colorMode = !comet && e.colorMode == Emitter::SpeedColor ? int(Emitter::FixedColor) : e.colorMode;
	if (ImGui::Combo("Modo de color", &colorMode, colorModes, comet ? 4 : 3) && colorMode != e.colorMode) {
		e.colorMode = colorMode;
		changed = true;
	}
	help(comet
		? "Fijo: siempre este color.\nAl azar: un tono al azar (el mismo toda la animación).\n"
		  "Rueda: el tono va girando (Paso de color = grados por segundo).\n"
		  "Según velocidad: despacio, este color; a la Velocidad máxima, el Color rápido."
		: mode == Emitter::Stream
		? "Fijo: siempre este color.\nAl azar: un tono al azar cada vez que empieza el chorro.\n"
		  "Rueda: el tono va girando mientras sale el chorro (Paso de color = grados por segundo)."
		: "Fijo: siempre este color.\nAl azar: un tono nuevo en cada gota o disparo.\n"
		  "Rueda: el tono avanza un paso cada vez, dando la vuelta a la rueda de color.");
	if (e.colorMode == Emitter::WheelColor) {
		changed |= slider("hueStep", now.hueStep, "Paso de color", &e.hueStep, 0.0f, 360.0f, "%.0f°", keep);
		help(mode == Emitter::Stream || comet
			? "Grados que gira el tono cada segundo. 30° = un arcoíris lento; 360° = una vuelta entera por segundo."
			: "Cuánto gira el tono cada vez. 137° reparte bien los colores; 10° hace un degradado lento.");
	}
	if (emitterParamUsed(e, "color2")) {
		animBegin(emitterPath(e.seed, "color2"));
		if (driven(e, "color2")) {
			ofFloatColor c = now.color2;
			beginDriven();
			colorEdit("Color rápido", c);
			endDriven();
		} else {
			changed |= colorEdit("Color rápido", e.color2);
		}
		animEnd();
		help("El color de la bola y de la estela cuando va a la Velocidad máxima (o más). Entre medias, la mezcla de los dos.");
	}

	ImGui::PopItemWidth();
	return changed;
}

}
