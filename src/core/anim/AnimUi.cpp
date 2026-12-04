#include "AnimUi.h"

#include <algorithm>

namespace gv {

namespace {

AnimUiState state;

// La fila que se está dibujando (entre animBegin y animEnd).
struct Row {
	std::vector<std::string> paths;
	ImVec2 start { 0.0f, 0.0f };
	int colors = 0;
};
Row row;

bool anyAnimated(const std::vector<std::string>& paths) {
	for (const auto& p : paths) {
		if (state.anim->animated(p)) return true;
	}
	return false;
}

bool anyKeyed(const std::vector<std::string>& paths) {
	for (const auto& p : paths) {
		if (state.anim->hasKey(p, state.frame)) return true;
	}
	return false;
}

// "Fluido / Resplandor / Intensidad" para los mensajes.
std::string describe(const std::vector<std::string>& paths) {
	const std::string& p = paths.front();
	const std::string what = paths.size() > 1 ? std::string("Posición") : state.host->label(p);
	return state.host->group(p) + " / " + what;
}

void addKeys(const std::vector<std::string>& paths) {
	bool any = false;
	for (const auto& p : paths) {
		NodeValue v;
		if (!state.host->read(p, v)) continue;
		state.anim->setKey(p, state.frame, v);
		any = true;
	}
	if (!any) return;
	state.changed = true;
	state.message = "Keyframe en el fotograma " + std::to_string(state.frame) + ": " + describe(paths);
}

void removeKeys(const std::vector<std::string>& paths) {
	bool any = false;
	for (const auto& p : paths) any |= state.anim->removeKey(p, state.frame);
	if (!any) return;
	state.changed = true;
	state.message = "Keyframe quitado del fotograma " + std::to_string(state.frame) + ": " + describe(paths);
}

void clearAnimation(const std::vector<std::string>& paths) {
	bool any = false;
	for (const auto& p : paths) any |= state.anim->removeTrack(p);
	if (!any) return;
	state.changed = true;
	state.message = "Animación borrada: " + describe(paths) + " (se queda con el valor de este fotograma)";
}

ImVec4 lighter(ImVec4 c, float k) {
	return ImVec4(std::min(c.x + k, 1.0f), std::min(c.y + k, 1.0f), std::min(c.z + k, 1.0f), c.w);
}

void diamondPath(ImDrawList* dl, ImVec2 c, float r) {
	dl->PathLineTo(ImVec2(c.x, c.y - r));
	dl->PathLineTo(ImVec2(c.x + r, c.y));
	dl->PathLineTo(ImVec2(c.x, c.y + r));
	dl->PathLineTo(ImVec2(c.x - r, c.y));
}

// Media forma de un keyframe. shape: 0 rombo, 1 redondo, 2 cuadrado. right: mitad derecha (salida).
// Los puntos van en el sentido de las agujas del reloj (lo que pide PathFillConvex para el suavizado de bordes).
void halfPath(ImDrawList* dl, ImVec2 c, float r, int shape, bool right) {
	const float s = right ? 1.0f : -1.0f;
	std::vector<ImVec2> pts;
	if (shape == 1) {
		const float pi = 3.14159265f;
		const float rr = r * 0.82f;
		if (right) dl->PathArcTo(c, rr, -pi * 0.5f, pi * 0.5f, 10);
		else dl->PathArcTo(c, rr, pi * 0.5f, pi * 1.5f, 10);
		return;
	}
	if (shape == 2) {
		const float q = r * 0.72f;
		pts = { ImVec2(c.x, c.y - q), ImVec2(c.x + s * q, c.y - q), ImVec2(c.x + s * q, c.y + q), ImVec2(c.x, c.y + q) };
	} else {
		pts = { ImVec2(c.x, c.y - r), ImVec2(c.x + s * r, c.y), ImVec2(c.x, c.y + r) };
	}
	// Mitad derecha: de arriba abajo; izquierda: de abajo arriba.
	if (!right) std::reverse(pts.begin(), pts.end());
	for (const auto& p : pts) dl->PathLineTo(p);
}

}

void animUiFrame(Animation* anim, AnimHost* host, int frame) {
	state.anim = anim && host ? anim : nullptr;
	state.host = host;
	state.frame = frame;
}

AnimUiState& animUi() {
	return state;
}

float animGutter() {
	return std::floor(ImGui::GetFrameHeight() * 0.95f);
}

ImVec4 animatedColor() {
	return ImVec4(0.24f, 0.42f, 0.21f, 1.0f);
}

ImVec4 keyedColor() {
	return ImVec4(0.55f, 0.48f, 0.13f, 1.0f);
}

void animBegin(const std::string& path, float height) {
	animBegin(std::vector<std::string> { path }, height);
}

void animBegin(const std::vector<std::string>& paths, float height) {
	row.paths = paths;
	row.start = ImGui::GetCursorScreenPos();
	row.colors = 0;
	if (!state.anim || paths.empty()) return;

	const bool animated = anyAnimated(paths);
	const bool keyed = anyKeyed(paths);
	const float g = animGutter();
	const float h = height > 0.0f ? height : ImGui::GetFrameHeight();

	// El rombo, en el hueco a la izquierda del control.
	ImGui::PushID(paths.front().c_str());
	ImGui::SetCursorScreenPos(ImVec2(row.start.x - g, row.start.y));
	if (ImGui::InvisibleButton("##rombo", ImVec2(g, h))) {
		if (keyed) removeKeys(paths);
		else addKeys(paths);
	}
	const bool hot = ImGui::IsItemHovered();
	const std::string n = std::to_string(state.frame);
	if (ImGui::BeginItemTooltip()) {
		if (keyed) {
			ImGui::Text("Keyframe en el fotograma %s.\nClic (o Alt+I): quitarlo.", n.c_str());
		} else if (animated) {
			ImGui::Text("Animado. Clic (o I): keyframe en el fotograma %s.", n.c_str());
		} else {
			ImGui::Text("Sin animar. Clic (o I): keyframe en el fotograma %s.", n.c_str());
		}
		ImGui::TextDisabled("Clic derecho: más opciones");
		ImGui::EndTooltip();
	}
	if (ImGui::BeginPopupContextItem("menu_animacion")) {
		ImGui::TextDisabled("%s", describe(paths).c_str());
		ImGui::Separator();
		if (ImGui::MenuItem(keyed ? "Actualizar keyframe" : "Añadir keyframe", "I")) addKeys(paths);
		if (ImGui::MenuItem("Quitar keyframe", "Alt+I", false, keyed)) removeKeys(paths);
		if (ImGui::MenuItem("Borrar animación", "Mayús+Alt+I", false, animated)) clearAnimation(paths);
		ImGui::EndPopup();
	}
	ImGui::PopID();

	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 c(std::floor(row.start.x - g * 0.5f), std::floor(row.start.y + h * 0.5f));
	const float r = std::floor(ImGui::GetFontSize() * 0.38f);
	if (keyed) {
		diamondPath(dl, c, r);
		dl->PathFillConvex(ImGui::GetColorU32(hot ? ImVec4(1.0f, 0.93f, 0.5f, 1.0f) : ImVec4(0.95f, 0.82f, 0.28f, 1.0f)));
		diamondPath(dl, c, r);
		dl->PathStroke(IM_COL32(20, 20, 20, 200), ImDrawFlags_Closed, 1.0f);
	} else if (animated) {
		diamondPath(dl, c, r - 0.5f);
		dl->PathStroke(ImGui::GetColorU32(hot ? ImVec4(0.75f, 1.0f, 0.65f, 1.0f) : ImVec4(0.5f, 0.82f, 0.42f, 1.0f)), ImDrawFlags_Closed, 1.5f);
	} else if (hot) {
		diamondPath(dl, c, r - 0.5f);
		dl->PathStroke(ImGui::GetColorU32(ImGuiCol_Text), ImDrawFlags_Closed, 1.2f);
	} else {
		dl->AddCircleFilled(c, 1.8f, ImGui::GetColorU32(ImGuiCol_TextDisabled));
	}

	// El control sigue en la misma línea, justo donde empezaba (el rombo ocupa el hueco entero).
	ImGui::SameLine(0.0f, 0.0f);
	if (keyed || animated) {
		const ImVec4 base = keyed ? keyedColor() : animatedColor();
		ImGui::PushStyleColor(ImGuiCol_FrameBg, base);
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, lighter(base, 0.07f));
		ImGui::PushStyleColor(ImGuiCol_FrameBgActive, lighter(base, 0.12f));
		row.colors = 3;
	}
}

void animEnd() {
	if (row.colors) ImGui::PopStyleColor(row.colors);
	row.colors = 0;
	if (!state.anim || row.paths.empty()) return;

	// Atajos con el ratón sobre la fila, como en Blender.
	const ImGuiIO& io = ImGui::GetIO();
	if (io.WantTextInput || !ImGui::IsWindowHovered()) return;
	const float bottom = std::max(ImGui::GetItemRectMax().y, ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y);
	const ImVec2 min(row.start.x - animGutter(), row.start.y);
	const ImVec2 max(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), bottom);
	if (!ImGui::IsMouseHoveringRect(min, max, false)) return;
	if (ImGui::IsKeyChordPressed(ImGuiKey_I)) addKeys(row.paths);
	else if (ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_I)) removeKeys(row.paths);
	else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_I)) clearAnimation(row.paths);
}

void drawKeyShape(ImDrawList* dl, ImVec2 c, float r, bool easeIn, bool easeOut, bool hold, ImU32 fill, ImU32 outline) {
	const int in = easeIn ? 1 : 0;
	const int out = hold ? 2 : easeOut ? 1 : 0;
	halfPath(dl, c, r, in, false);
	dl->PathFillConvex(fill);
	halfPath(dl, c, r, out, true);
	dl->PathFillConvex(fill);
	halfPath(dl, c, r, in, false);
	dl->PathStroke(outline, ImDrawFlags_None, 1.0f);
	halfPath(dl, c, r, out, true);
	dl->PathStroke(outline, ImDrawFlags_None, 1.0f);
}

}
