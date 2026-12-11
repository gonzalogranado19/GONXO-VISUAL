#include "Ui.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace gv {

void help(const char* text) {
	ImGui::SameLine();
	ImGui::TextDisabled("(?)");
	if (ImGui::BeginItemTooltip()) {
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
		ImGui::TextUnformatted(text);
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
}

void tooltip(const char* text) {
	if (ImGui::BeginItemTooltip()) {
		ImGui::TextUnformatted(text);
		ImGui::EndTooltip();
	}
}

bool colorEdit(const char* label, ofFloatColor& c) {
	float v[3] = { c.r, c.g, c.b };
	if (!ImGui::ColorEdit3(label, v)) return false;
	c.set(v[0], v[1], v[2]);
	return true;
}

ImVec4 drivenColor() {
	return ImVec4(0.42f, 0.22f, 0.58f, 1.0f);
}

void beginDriven() {
	const ImVec4 c = drivenColor();
	ImGui::PushStyleColor(ImGuiCol_FrameBg, c);
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, c);
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, c);
	ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 0.9f);
	ImGui::BeginDisabled();
}

void endDriven() {
	ImGui::EndDisabled();
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(3);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("Lo mueve un nodo (tiene un cable en el panel Nodos).\nQuita el cable para editarlo a mano.");
	}
}

namespace {

// Vueltas y grados de un ángulo, redondeado a grados enteros (lo que se ve): 359,7° es «1x +0°», no «0x +360°».
// Las vueltas van hacia el cero, como en After Effects: -450° = «-1x -90°».
void splitAngle(float degrees, int& turns, float& rest) {
	if (!std::isfinite(degrees)) degrees = 0.0f;
	const float shown = std::round(degrees);
	turns = int(std::trunc(shown / 360.0f));
	rest = degrees - float(turns) * 360.0f;
	if (std::abs(rest) < 0.5f) rest = 0.0f; // sin «-0°»
}

}

std::string angleText(float degrees) {
	int turns = 0;
	float rest = 0.0f;
	splitAngle(degrees, turns, rest);
	char buf[48];
	std::snprintf(buf, sizeof(buf), "%dx %+.0f°", turns, rest);
	return buf;
}

float nearestAngle(float degrees, float from) {
	if (!std::isfinite(degrees)) return from;
	if (!std::isfinite(from)) return degrees;
	const float d = std::remainder(degrees - from, 360.0f); // de -180 a 180
	return from + d;
}

float limitAngle(float degrees) {
	if (!std::isfinite(degrees)) return 0.0f;
	return std::fmod(degrees, 360000.0f);
}

bool angleTurnsInput(const char* label, float& degrees) {
	ImGui::PushID(label);
	const ImGuiStyle& st = ImGui::GetStyle();
	const float w = ImGui::CalcItemWidth();
	const float wTurns = std::floor(std::max(w * 0.38f, ImGui::GetFontSize() * 3.0f));
	int turns = 0;
	float rest = 0.0f;
	splitAngle(degrees, turns, rest);
	bool changed = false;
	// Todo a la altura de la primera casilla (si va al lado de algo más alto, como el dial, SameLine volvería arriba).
	const float y0 = ImGui::GetCursorPosY();
	ImGui::SetNextItemWidth(wTurns);
	if (ImGui::DragInt("##vueltas", &turns, 0.05f, -1000, 1000, "%dx")) {
		degrees = limitAngle(float(turns) * 360.0f + rest);
		changed = true;
	}
	tooltip("Vueltas enteras, como en la Rotación de After Effects: 1x = una vuelta más en el mismo sentido,\n"
		"-1x = una vuelta hacia el otro lado. Arrastra o haz doble clic para escribir.");
	ImGui::SameLine(0.0f, st.ItemInnerSpacing.x);
	ImGui::SetCursorPosY(y0);
	ImGui::SetNextItemWidth(std::max(w - wTurns - st.ItemInnerSpacing.x, 1.0f));
	// Pasar de 360° (o de 0° hacia abajo) suma o resta una vuelta.
	if (ImGui::DragFloat("##grados", &rest, 1.0f, 0.0f, 0.0f, "%+.0f°")) {
		degrees = limitAngle(float(turns) * 360.0f + rest);
		changed = true;
	}
	// El nombre a la derecha, como en el resto de controles (sin lo que va detrás de "##").
	const char* end = std::strstr(label, "##");
	if (end != label) {
		ImGui::SameLine(0.0f, st.ItemInnerSpacing.x);
		ImGui::SetCursorPosY(y0 + st.FramePadding.y);
		ImGui::TextUnformatted(label, end);
	}
	ImGui::PopID();
	return changed;
}

}
