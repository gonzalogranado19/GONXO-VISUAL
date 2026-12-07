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

float wrap360(float a) {
	a = std::fmod(a, 360.0f);
	return a < 0.0f ? a + 360.0f : a;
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

void moveBy(Emitter& e, const Emitter& start, const glm::vec2& d) {
	const glm::vec2 c = clampDelta(start, d);
	e.a = start.a + c;
	e.b = start.type == Emitter::Line ? start.b + c : e.a;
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
// Coordenadas: el visor va de 0 a 1 con y hacia arriba; la pantalla en píxeles con y hacia abajo.

glm::vec2 EmitterEditor::toScreen(const glm::vec2& n) const {
	return { viewMin.x + n.x * viewSize.x, viewMin.y + (1.0f - n.y) * viewSize.y };
}

glm::vec2 EmitterEditor::toNorm(const glm::vec2& s) const {
	return { (s.x - viewMin.x) / viewSize.x, 1.0f - (s.y - viewMin.y) / viewSize.y };
}

glm::vec2 EmitterEditor::center(const Emitter& e) const {
	return toScreen(e.type == Emitter::Line ? (e.a + e.b) * 0.5f : e.a);
}

// Radio aproximado de una gota en el visor (las distancias de la simulación van en altos de imagen).
float EmitterEditor::dropRadius(const Emitter& e) const {
	return std::sqrt(std::max(e.dropSize, 0.01f) * kDropScale) * viewSize.y;
}

float EmitterEditor::arrowBase(const Emitter& e) const {
	return e.type == Emitter::Line ? 10.0f : dropRadius(e);
}

// Longitud en píxeles de la flecha para un empuje de kPushReference.
float EmitterEditor::arrowScale() const {
	return 0.3f * viewSize.y;
}

glm::vec2 EmitterEditor::arrowTip(const Emitter& e) const {
	return center(e) + screenDir(e.angle) * (arrowBase(e) + std::max(e.push, 0.0f) / kPushReference * arrowScale());
}

//--------------------------------------------------------------
EmitterEditor::Hit EmitterEditor::hitTest(const std::vector<Emitter>& list, const glm::vec2& m) const {
	auto test = [&](int i) {
		if (!list[i].enabled) return Drag::None;
		const Emitter& e = shown(list[i]); // donde se dibuja ahora
		// La Cometa no tiene flecha: su Dirección (la del Recorrido) se cambia en Propiedades.
		if (e.mode != Emitter::Comet && glm::distance(m, arrowTip(e)) < 9.0f) return Drag::Arrow;
		if (e.type == Emitter::Line) {
			const glm::vec2 pa = toScreen(e.a), pb = toScreen(e.b);
			if (glm::distance(m, pa) < 8.0f) return Drag::HandleA;
			if (glm::distance(m, pb) < 8.0f) return Drag::HandleB;
			if (distToSegment(m, pa, pb) < 6.0f) return Drag::Body;
		} else if (glm::distance(m, center(e)) < std::max(dropRadius(e), 10.0f)) {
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

	const glm::vec2 c = center(e);
	const glm::vec2 dir = screenDir(e.angle);
	const glm::vec2 side(-dir.y, dir.x);
	const float base = arrowBase(e);

	if (e.mode == Emitter::Comet) {
		// La bola (su tamaño) y, con Recorrido, la línea por la que va y viene. Sin flecha ni zona.
		const float r = dropRadius(e);
		dl->AddCircle(iv(c), r, kShadow, 0, th + 2.0f);
		dl->AddCircle(iv(c), r, col, 0, th);
		dl->AddCircle(iv(c), r * 0.6f, faint, 0, 1.0f);
		dot(c, 2.5f, col);
		const float w = std::clamp(e.wanderAmount, 0.0f, 1.0f) * kWanderRange * viewSize.y;
		if (w > 1.0f) {
			const glm::vec2 p = c - dir * w, q = c + dir * w;
			dl->AddLine(iv(p), iv(q), faint, 1.0f);
			dl->AddLine(iv(p - side * 4.0f), iv(p + side * 4.0f), faint, 1.0f);
			dl->AddLine(iv(q - side * 4.0f), iv(q + side * 4.0f), faint, 1.0f);
		}
		if (isSelected) {
			const glm::vec2 at = c + glm::vec2(r + 6.0f, -r - ImGui::GetFontSize());
			dl->AddText(iv(at + glm::vec2(1.0f)), IM_COL32(0, 0, 0, 160), e.name.c_str());
			dl->AddText(iv(at), col, e.name.c_str());
		}
		return;
	}

	if (e.type == Emitter::Line) {
		const glm::vec2 pa = toScreen(e.a), pb = toScreen(e.b);
		line(pa, pb, th + 0.5f, col);
		dot(pa, isSelected ? 5.5f : 4.5f, col);
		dot(pb, isSelected ? 5.5f : 4.5f, col);
	} else {
		const float r = dropRadius(e);
		dl->AddCircle(iv(c), r, kShadow, 0, th + 2.0f);
		dl->AddCircle(iv(c), r, col, 0, th);
		dot(c, 2.5f, col);
		// Recorrido: hasta dónde se balancea el punto.
		const float w = std::clamp(e.wanderAmount, 0.0f, 1.0f) * kWanderRange * viewSize.y;
		if (w > 1.0f) {
			const glm::vec2 p = c - side * w, q = c + side * w;
			dl->AddLine(iv(p), iv(q), faint, 1.0f);
			dl->AddLine(iv(p - dir * 4.0f), iv(p + dir * 4.0f), faint, 1.0f);
			dl->AddLine(iv(q - dir * 4.0f), iv(q + dir * 4.0f), faint, 1.0f);
		}
	}

	// Zona: óvalo fino con el área de donde salen las gotas o los disparos.
	// El chorro continuo no la usa: siempre sale del emisor.
	const float zone = std::clamp(e.scatter, 0.0f, 1.0f);
	if (zone > 0.001f && e.mode != Emitter::Stream) {
		dl->AddEllipse(iv(c), ImVec2(zone * 0.5f * viewSize.x, zone * 0.5f * viewSize.y), faint, 0.0f, 64, 1.0f);
	}

	// Flecha: ángulo = dirección, longitud = empuje. Las líneas finas marcan la apertura del chorro.
	const glm::vec2 tip = arrowTip(e);
	const float len = glm::length(tip - c);
	if (e.spread > 0.5f) {
		for (float s : { -0.5f, 0.5f }) {
			const glm::vec2 d = screenDir(e.angle + s * std::min(e.spread, 360.0f));
			dl->AddLine(iv(c + d * base), iv(c + d * std::max(len * 0.8f, base + 6.0f)), faint, 1.0f);
		}
	}
	line(c + dir * base, tip, th, col);
	const glm::vec2 back = tip - dir * 11.0f;
	dl->AddTriangleFilled(iv(tip + dir * 1.5f), iv(back + side * 6.5f), iv(back - side * 6.5f), kShadow);
	dl->AddTriangleFilled(iv(tip), iv(back + side * 5.0f), iv(back - side * 5.0f), col);

	if (isSelected) {
		const float r = e.type == Emitter::Line ? 8.0f : dropRadius(e);
		const glm::vec2 at = c + glm::vec2(r + 6.0f, -r - ImGui::GetFontSize());
		dl->AddText(iv(at + glm::vec2(1.0f)), IM_COL32(0, 0, 0, 160), e.name.c_str());
		dl->AddText(iv(at), col, e.name.c_str());
	}
}

//--------------------------------------------------------------
bool EmitterEditor::viewer(std::vector<Emitter>& list, const ImVec2& imageMin, const ImVec2& imageSize, bool hovered, bool showOverlays) {
	viewMin = { imageMin.x, imageMin.y };
	viewSize = { std::max(imageSize.x, 1.0f), std::max(imageSize.y, 1.0f) };
	const float aspect = viewSize.x / viewSize.y;
	if (!hasSelection(list)) {
		selected = -1;
		grabbing = false;
		drag = Drag::None;
	}
	ImGuiIO& io = ImGui::GetIO();
	const glm::vec2 mouse(io.MousePos.x, io.MousePos.y);
	const glm::vec2 mouseNorm = toNorm(mouse);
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
		moveBy(e, dragStart, mouseNorm - dragMouse);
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
		drag = h.part;
		if (h.index >= 0) {
			dragStart = list[h.index];
			dragMouse = mouseNorm;
		}
	}
	if (active && drag != Drag::None && hasSelection(list) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
		Emitter& e = list[selected];
		const Emitter before = e;
		switch (drag) {
		case Drag::Body:
			moveBy(e, dragStart, mouseNorm - dragMouse);
			break;
		case Drag::HandleA:
			e.a = clamp01(mouseNorm);
			break;
		case Drag::HandleB:
			e.b = clamp01(mouseNorm);
			break;
		case Drag::Arrow: {
			// La punta de la flecha marca dirección y empuje. Ctrl: ángulo en pasos de 15°.
			glm::vec2 v = mouse - center(shown(e));
			v.y = -v.y;
			const float len = glm::length(v);
			if (len > 2.0f) {
				float a = glm::degrees(std::atan2(v.y, v.x));
				if (io.KeyCtrl) a = std::round(a / 15.0f) * 15.0f;
				e.angle = wrap360(a);
			}
			e.push = std::clamp(std::max(len - arrowBase(e), 0.0f) / arrowScale() * kPushReference, 0.0f, 2000.0f);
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
			addPos = clamp01(mouseNorm);
			ImGui::OpenPopup("anadir_emisor");
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_G)) {
			startGrab(list, mouseNorm);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_D)) {
			if (duplicateSelected(list)) {
				changed = true;
				startGrab(list, mouseNorm);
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
void EmitterEditor::startGrab(std::vector<Emitter>& list, const glm::vec2& mouseNorm) {
	if (!hasSelection(list) || !list[selected].enabled) return;
	grabbing = true;
	dragStart = list[selected];
	dragMouse = mouseNorm;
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
	renaming = -1;
	return true;
}

bool EmitterEditor::duplicateSelected(std::vector<Emitter>& list) {
	if (!hasSelection(list)) return false;
	return duplicate(list, list[selected].seed) != 0;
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
			a = wrap360(a);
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
	float v = degrees;
	if (ImGui::DragFloat(label, &v, 1.0f, 0.0f, 360.0f, "%.0f°", ImGuiSliderFlags_WrapAround)) {
		degrees = wrap360(v);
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
bool EmitterEditor::panel(std::vector<Emitter>& list, float aspect) {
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

	if (!hasSelection(list)) {
		ImGui::Spacing();
		ImGui::TextDisabled(list.empty() ? "No hay emisores. Pon el ratón en el visor y pulsa Mayús+A."
		                                       : "Selecciona un emisor en el visor o en la lista.");
		return changed;
	}
	ImGui::Spacing();
	ImGui::SeparatorText(list[selected].name.c_str());
	changed |= emitterProperties(list[selected], aspect);
	return changed;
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
