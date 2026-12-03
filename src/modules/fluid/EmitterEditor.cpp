#include "EmitterEditor.h"

#include <algorithm>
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

uint32_t nextSeed(const FluidParams& f) {
	uint32_t s = 0;
	for (const auto& e : f.emitters) s = std::max(s, e.seed);
	return s + 1;
}

bool nameUsed(const FluidParams& f, const std::string& name) {
	for (const auto& e : f.emitters) {
		if (e.name == name) return true;
	}
	return false;
}

// "Emisor N" con el primer número libre.
std::string nextName(const FluidParams& f) {
	for (int n = 1;; ++n) {
		const std::string name = "Emisor " + std::to_string(n);
		if (!nameUsed(f, name)) return name;
	}
}

// Nombre para una copia, como Blender: "Emisor 1" -> "Emisor 1.001".
std::string copyName(const FluidParams& f, std::string base) {
	const size_t dot = base.rfind('.');
	if (dot != std::string::npos && base.size() - dot == 4
		&& std::all_of(base.begin() + dot + 1, base.end(), [](char c) { return c >= '0' && c <= '9'; })) {
		base = base.substr(0, dot);
	}
	for (int n = 1;; ++n) {
		char suffix[8];
		std::snprintf(suffix, sizeof(suffix), ".%03d", n % 1000);
		if (!nameUsed(f, base + suffix) || n >= 999) return base + suffix;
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
EmitterEditor::Hit EmitterEditor::hitTest(const FluidParams& f, const glm::vec2& m) const {
	auto test = [&](int i) {
		const Emitter& e = f.emitters[i];
		if (!e.enabled) return Drag::None;
		if (glm::distance(m, arrowTip(e)) < 9.0f) return Drag::Arrow;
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
	if (hasSelection(f)) {
		const Drag d = test(selected);
		if (d != Drag::None) return { selected, d };
	}
	for (int i = int(f.emitters.size()) - 1; i >= 0; --i) {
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
bool EmitterEditor::viewer(FluidParams& f, const ImVec2& imageMin, const ImVec2& imageSize, bool hovered, bool showOverlays) {
	viewMin = { imageMin.x, imageMin.y };
	viewSize = { std::max(imageSize.x, 1.0f), std::max(imageSize.y, 1.0f) };
	const float aspect = viewSize.x / viewSize.y;
	if (!hasSelection(f)) {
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
		Emitter& e = f.emitters[selected];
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
		const Hit h = showOverlays ? hitTest(f, mouse) : Hit {};
		selected = h.index;
		drag = h.part;
		if (h.index >= 0) {
			dragStart = f.emitters[h.index];
			dragMouse = mouseNorm;
		}
	}
	if (active && drag != Drag::None && hasSelection(f) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
		Emitter& e = f.emitters[selected];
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
			glm::vec2 v = mouse - center(e);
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
			startGrab(f, mouseNorm);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_D)) {
			if (duplicateSelected(f)) {
				changed = true;
				startGrab(f, mouseNorm);
			}
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_X) || ImGui::IsKeyChordPressed(ImGuiKey_Delete)) {
			changed |= deleteSelected(f);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_H)) {
			changed |= hideSelected(f);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_H)) {
			changed |= revealAll(f);
		}
	}
	if (ImGui::BeginPopup("anadir_emisor")) {
		ImGui::TextDisabled("Añadir");
		ImGui::Separator();
		changed |= addMenuItems(f, addPos, aspect);
		ImGui::EndPopup();
	}

	// Gizmos (ocultos con «Overlays»). Nunca salen en la exportación: se dibujan solo en la interfaz.
	Hit hot;
	if (showOverlays && canvasHovered && !active && !grabbing) {
		hot = hitTest(f, mouse);
		if (hot.index >= 0) ImGui::SetMouseCursor(hot.part == Drag::Arrow ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_ResizeAll);
	}
	if (showOverlays) {
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 imageMax(imageMin.x + viewSize.x, imageMin.y + viewSize.y);
		dl->PushClipRect(imageMin, imageMax, true);
		bool anySolo = false, anyVisible = false;
		for (const auto& e : f.emitters) {
			anySolo |= e.enabled && e.solo;
			anyVisible |= e.enabled;
		}
		for (int i = 0; i < int(f.emitters.size()); ++i) {
			const Emitter& e = f.emitters[i];
			if (i == selected || !e.enabled) continue;
			drawEmitter(dl, e, false, hot.index == i, anySolo && !e.solo);
		}
		if (hasSelection(f) && f.emitters[selected].enabled) {
			const Emitter& e = f.emitters[selected];
			drawEmitter(dl, e, true, false, anySolo && !e.solo);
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
void EmitterEditor::startGrab(FluidParams& f, const glm::vec2& mouseNorm) {
	if (!hasSelection(f) || !f.emitters[selected].enabled) return;
	grabbing = true;
	dragStart = f.emitters[selected];
	dragMouse = mouseNorm;
}

bool EmitterEditor::addMenuItems(FluidParams& f, glm::vec2 pos, float aspect) {
	bool changed = false;
	if (ImGui::MenuItem("Emisor punto")) changed |= add(f, Emitter::Point, pos, aspect);
	if (ImGui::MenuItem("Emisor línea")) changed |= add(f, Emitter::Line, pos, aspect);
	return changed;
}

bool EmitterEditor::add(FluidParams& f, int type, glm::vec2 pos, float aspect) {
	Emitter e = makeEmitter(type, pos, f.gravityAngle, aspect, nextSeed(f));
	e.name = nextName(f);
	f.emitters.push_back(e);
	selected = int(f.emitters.size()) - 1;
	renaming = -1;
	return true;
}

bool EmitterEditor::duplicateSelected(FluidParams& f) {
	if (!hasSelection(f)) return false;
	Emitter e = f.emitters[selected];
	e.name = copyName(f, e.name);
	e.seed = nextSeed(f);
	e.enabled = true;
	f.emitters.push_back(e);
	selected = int(f.emitters.size()) - 1;
	renaming = -1;
	return true;
}

bool EmitterEditor::deleteSelected(FluidParams& f) {
	if (!hasSelection(f)) return false;
	f.emitters.erase(f.emitters.begin() + selected);
	selected = -1;
	renaming = -1;
	return true;
}

bool EmitterEditor::hideSelected(FluidParams& f) {
	if (!hasSelection(f) || !f.emitters[selected].enabled) return false;
	f.emitters[selected].enabled = false;
	selected = -1;
	return true;
}

bool EmitterEditor::revealAll(FluidParams& f) {
	bool changed = false;
	for (auto& e : f.emitters) {
		if (!e.enabled) {
			e.enabled = true;
			changed = true;
		}
	}
	return changed;
}

void EmitterEditor::reset(const FluidParams& f) {
	if (!hasSelection(f)) selected = -1;
	grabbing = false;
	drag = Drag::None;
	renaming = -1;
}

}
