#include "Ui.h"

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

}
