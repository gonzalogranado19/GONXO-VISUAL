#include "NodeEditor.h"
#include "core/Ui.h"
#include "core/anim/AnimUi.h"
#include "imgui_stdlib.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <functional>

namespace gv {

namespace {

const ImU32 kSelected = IM_COL32(255, 160, 50, 255); // naranja, como en Blender

ImVec2 add(const ImVec2& a, const ImVec2& b) {
	return ImVec2(a.x + b.x, a.y + b.y);
}

float dist(const ImVec2& a, const ImVec2& b) {
	return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
}

bool inside(const ImVec2& p, const ImVec2& mn, const ImVec2& mx) {
	return p.x >= mn.x && p.y >= mn.y && p.x <= mx.x && p.y <= mx.y;
}

bool overlaps(const ImVec2& amin, const ImVec2& amax, const ImVec2& bmin, const ImVec2& bmax) {
	return amin.x <= bmax.x && amax.x >= bmin.x && amin.y <= bmax.y && amax.y >= bmin.y;
}

ImU32 socketColor(SocketKind k, int alpha = 255) {
	switch (k) {
	case SocketKind::Color: return IM_COL32(199, 199, 41, alpha);
	case SocketKind::Image: return IM_COL32(99, 199, 99, alpha);
	case SocketKind::Emitter: return IM_COL32(0, 214, 163, alpha);
	default: return IM_COL32(161, 161, 161, alpha);
	}
}

// Colores de cabecera por categoría, parecidos a los de Blender.
ImU32 headerColor(const std::string& category) {
	if (category == "Entrada") return IM_COL32(131, 49, 74, 255);
	if (category == "Control") return IM_COL32(104, 64, 150, 255);
	if (category == "Conversor") return IM_COL32(36, 98, 131, 255);
	if (category == "Color") return IM_COL32(110, 104, 34, 255);
	if (category == "Generador") return IM_COL32(29, 114, 94, 255);
	if (category == "Composición") return IM_COL32(48, 96, 52, 255); // verde de las imágenes, como en Blender
	if (category == "Opciones de salida") return IM_COL32(99, 24, 36, 255);
	return IM_COL32(80, 80, 80, 255);
}

ImU32 toU32(const NodeValue& v) {
	const auto c = [](float x) { return int(std::clamp(x, 0.0f, 1.0f) * 255.0f + 0.5f); };
	return IM_COL32(c(v.x), c(v.y), c(v.z), 255);
}

ImVec2 bezier(const ImVec2& p0, const ImVec2& p1, const ImVec2& p2, const ImVec2& p3, float t) {
	const float u = 1.0f - t;
	const float a = u * u * u, b = 3.0f * u * u * t, c = 3.0f * u * t * t, d = t * t * t;
	return ImVec2(a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y);
}

float side(const ImVec2& a, const ImVec2& b, const ImVec2& c) {
	return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool segmentsCross(const ImVec2& a, const ImVec2& b, const ImVec2& c, const ImVec2& d) {
	const float d1 = side(c, d, a), d2 = side(c, d, b), d3 = side(a, b, c), d4 = side(a, b, d);
	return ((d1 > 0.0f) != (d2 > 0.0f)) && ((d3 > 0.0f) != (d4 > 0.0f));
}

// Triángulo de las secciones y de la cabecera: hacia abajo = abierto.
void arrow(ImDrawList* dl, const ImVec2& c, float s, bool down, ImU32 col) {
	if (down) dl->AddTriangleFilled(ImVec2(c.x - s, c.y - s * 0.5f), ImVec2(c.x + s, c.y - s * 0.5f), ImVec2(c.x, c.y + s * 0.6f), col);
	else dl->AddTriangleFilled(ImVec2(c.x - s * 0.5f, c.y - s), ImVec2(c.x - s * 0.5f, c.y + s), ImVec2(c.x + s * 0.6f, c.y), col);
}

std::string number(float v) {
	char buf[32];
	std::snprintf(buf, sizeof(buf), std::abs(v) >= 100.0f ? "%.0f" : "%.2f", v);
	return buf;
}

// Minúsculas y sin tildes, para el buscador ("matematicas" encuentra «Matemáticas»).
std::string fold(const std::string& s) {
	std::string out;
	for (size_t i = 0; i < s.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (c == 0xC3 && i + 1 < s.size()) {
			const unsigned char d = static_cast<unsigned char>(s[++i]);
			switch (d) {
			case 0xA1: case 0x81: out += 'a'; break;
			case 0xA9: case 0x89: out += 'e'; break;
			case 0xAD: case 0x8D: out += 'i'; break;
			case 0xB3: case 0x93: out += 'o'; break;
			case 0xBA: case 0x9A: case 0xBC: case 0x9C: out += 'u'; break;
			case 0xB1: case 0x91: out += 'n'; break;
			default: break;
			}
		} else {
			out += char(std::tolower(c));
		}
	}
	return out;
}

}

//--------------------------------------------------------------
ImVec2 NodeEditor::toScreen(const glm::vec2& p) const {
	return ImVec2(origin.x + (p.x + pan.x) * zoom, origin.y + (p.y + pan.y) * zoom);
}

glm::vec2 NodeEditor::toGraph(const ImVec2& s) const {
	return { (s.x - origin.x) / zoom - pan.x, (s.y - origin.y) / zoom - pan.y };
}

void NodeEditor::syncOrder(const NodeGraph& g) {
	order.erase(std::remove_if(order.begin(), order.end(), [&](int id) { return !g.find(id); }), order.end());
	for (const auto& n : g.nodes) {
		if (std::find(order.begin(), order.end(), n.id) == order.end()) order.push_back(n.id);
	}
	for (auto it = selected.begin(); it != selected.end();) it = g.find(*it) ? std::next(it) : selected.erase(it);
}

void NodeEditor::bringToFront(int id) {
	const auto it = std::find(order.begin(), order.end(), id);
	if (it == order.end()) return;
	order.erase(it);
	order.push_back(id);
}

bool NodeEditor::sectionOpen(int id, const std::string& section) const {
	return openSections.count(std::to_string(id) + "/" + section) > 0;
}

void NodeEditor::reset(bool frame) {
	mode = Mode::None;
	moveStart.clear();
	knife.clear();
	if (frame) {
		// Al abrir otra composición o proyecto. Al deshacer se conserva la selección (lo borrado sale solo de ella).
		selected.clear();
		active = 0;
		needFrame = true;
		frameMinZoom = 0.7f; // al abrir: que se pueda leer aunque no quepa todo
	}
}

int NodeEditor::activeNode() const {
	if (active && selected.count(active)) return active;
	return selected.size() == 1 ? *selected.begin() : 0;
}

void NodeEditor::selectOnly(int id) {
	selected = { id };
	active = id;
	bringToFront(id);
}

void NodeEditor::clearSelection() {
	selected.clear();
	active = 0;
}

std::string NodeEditor::takeMessage() {
	std::string m;
	m.swap(message);
	return m;
}

//--------------------------------------------------------------
// Disposición: qué filas tiene cada nodo (salidas, opciones, secciones y entradas) y dónde va cada conector.

void NodeEditor::buildLayouts(const NodeGraph& g, const NodeRegistry& reg, NodeHost& host) {
	layouts.clear();
	for (const auto& n : g.nodes) {
		Layout L;
		const NodeType* t = reg.find(n.type);
		L.widthU = t ? t->width : 170.0f;
		if (t && !n.collapsed) {
			for (int i = 0; i < int(t->outputs.size()); ++i) L.rows.push_back({ Row::Output, i, "", false });
			for (int i = 0; i < int(t->options.size()); ++i) L.rows.push_back({ Row::Option, i, "", false });
			std::string section;
			for (int i = 0; i < int(t->inputs.size()); ++i) {
				const SocketDef& s = t->inputs[i];
				const bool linked = !s.field && g.hasLinkInto(n.id, s.key);
				const bool visible = linked || (host.inputVisible(n, s) && (!t->inputVisible || t->inputVisible(n, s)));
				if (!visible) continue;
				const std::string own = host.section(n, s);
				if (own != section) {
					section = own;
					if (!section.empty()) L.rows.push_back({ Row::Section, i, section, false });
				}
				// Sección plegada: solo se ven las entradas con cable.
				if (!section.empty() && !sectionOpen(n.id, section) && !linked) continue;
				L.rows.push_back({ Row::Input, i, section, linked });
			}
		}
		L.heightU = headerU + (L.rows.empty() ? 0.0f : padU * 2.0f + rowU * float(L.rows.size()));
		layouts[n.id] = L;
	}
}

void NodeEditor::placeLayouts(const NodeGraph& g, const NodeRegistry& reg) {
	sockets.clear();
	for (const auto& n : g.nodes) {
		Layout& L = layouts[n.id];
		L.min = toScreen(n.pos);
		L.max = ImVec2(L.min.x + L.widthU * zoom, L.min.y + L.heightU * zoom);
		const NodeType* t = reg.find(n.type);
		if (!t) continue;
		if (n.collapsed) {
			// Nodo plegado: los conectores en el centro de la cabecera.
			const float cy = L.min.y + headerU * zoom * 0.5f;
			for (const auto& s : t->outputs) sockets.push_back({ n.id, s.key, true, s.kind, false, ImVec2(L.max.x, cy) });
			for (const auto& s : t->inputs) {
				if (!s.field && g.hasLinkInto(n.id, s.key)) sockets.push_back({ n.id, s.key, false, s.kind, s.multi, ImVec2(L.min.x, cy) });
			}
			continue;
		}
		float y = L.min.y + (headerU + padU) * zoom;
		for (const Row& row : L.rows) {
			const float cy = y + rowU * zoom * 0.5f;
			if (row.kind == Row::Output) {
				const SocketDef& s = t->outputs[row.index];
				sockets.push_back({ n.id, s.key, true, s.kind, false, ImVec2(L.max.x, cy) });
			} else if (row.kind == Row::Input) {
				const SocketDef& s = t->inputs[row.index];
				if (!s.field) sockets.push_back({ n.id, s.key, false, s.kind, s.multi, ImVec2(L.min.x, cy) });
			}
			y += rowU * zoom;
		}
	}
}

void NodeEditor::frameAll(const NodeGraph& g, float minZoom) {
	if (g.nodes.empty()) {
		zoom = 1.0f;
		pan = glm::vec2(canvasSize.x, canvasSize.y) * 0.5f;
		return;
	}
	glm::vec2 lo(FLT_MAX), hi(-FLT_MAX);
	for (const auto& n : g.nodes) {
		const Layout& L = layouts[n.id];
		lo = glm::min(lo, n.pos);
		hi = glm::max(hi, n.pos + glm::vec2(L.widthU, L.heightU));
	}
	const float margin = 40.0f;
	const glm::vec2 size = glm::max(hi - lo, glm::vec2(1.0f));
	zoom = std::clamp(std::min((canvasSize.x - 2.0f * margin) / size.x, (canvasSize.y - 2.0f * margin) / size.y), minZoom, 1.0f);
	pan = glm::vec2(canvasSize.x, canvasSize.y) * 0.5f / zoom - (lo + hi) * 0.5f;
	// Si no cabe a lo alto, se ve la parte de arriba (donde están Fluido y Salida) en vez del centro.
	if (size.y * zoom > canvasSize.y - 2.0f * margin) pan.y = margin / zoom - lo.y;
}

const NodeEditor::SocketRef* NodeEditor::findSocket(int node, const std::string& key, bool output) const {
	for (const auto& s : sockets) {
		if (s.node == node && s.output == output && s.key == key) return &s;
	}
	return nullptr;
}

const NodeEditor::SocketRef* NodeEditor::hitSocket(const ImVec2& m) const {
	const SocketRef* best = nullptr;
	float bestD = std::max(7.0f, 8.0f * zoom);
	for (const auto& s : sockets) {
		const float d = dist(m, s.pos);
		if (d < bestD) {
			bestD = d;
			best = &s;
		}
	}
	return best;
}

int NodeEditor::hitNode(const ImVec2& m) const {
	for (auto it = order.rbegin(); it != order.rend(); ++it) {
		const auto L = layouts.find(*it);
		if (L != layouts.end() && inside(m, L->second.min, L->second.max)) return *it;
	}
	return 0;
}

// ¿Se puede tirar un cable entre estos dos conectores? (salida con entrada, tipos compatibles, sin bucles)
bool NodeEditor::canConnect(const NodeGraph& g, const SocketRef& a, const SocketRef& b) const {
	if (a.output == b.output || a.node == b.node) return false;
	const SocketRef& out = a.output ? a : b;
	const SocketRef& in = a.output ? b : a;
	return socketsCompatible(out.kind, in.kind) && !g.reaches(in.node, out.node);
}

//--------------------------------------------------------------
void NodeEditor::drawGrid(ImDrawList* dl) const {
	const ImVec2 end = add(origin, canvasSize);
	float step = 24.0f;
	while (step * zoom < 10.0f) step *= 5.0f;
	const float s = step * zoom;
	const auto first = [&](float originPx, float panU) {
		// Primer múltiplo de la cuadrícula visible.
		const float g0 = std::floor(-panU / step) * step;
		return originPx + (g0 + panU) * zoom;
	};
	int k = int(std::floor(-pan.x / step));
	for (float x = first(origin.x, pan.x); x < end.x; x += s, ++k) {
		dl->AddLine(ImVec2(x, origin.y), ImVec2(x, end.y), k % 5 == 0 ? IM_COL32(255, 255, 255, 20) : IM_COL32(255, 255, 255, 8));
	}
	k = int(std::floor(-pan.y / step));
	for (float y = first(origin.y, pan.y); y < end.y; y += s, ++k) {
		dl->AddLine(ImVec2(origin.x, y), ImVec2(end.x, y), k % 5 == 0 ? IM_COL32(255, 255, 255, 20) : IM_COL32(255, 255, 255, 8));
	}
}

void NodeEditor::drawLink(ImDrawList* dl, const ImVec2& a, const ImVec2& b, ImU32 col, float thickness) const {
	const float dx = std::max(std::abs(b.x - a.x) * 0.5f, 30.0f * zoom);
	dl->AddBezierCubic(a, ImVec2(a.x + dx, a.y), ImVec2(b.x - dx, b.y), b, IM_COL32(0, 0, 0, 90), thickness + 2.0f);
	dl->AddBezierCubic(a, ImVec2(a.x + dx, a.y), ImVec2(b.x - dx, b.y), b, col, thickness);
}

void NodeEditor::drawSocket(ImDrawList* dl, const SocketRef& s) const {
	const float r = std::max(2.5f, 4.5f * zoom);
	const ImU32 col = socketColor(s.kind);
	const ImU32 rim = IM_COL32(18, 18, 18, 255);
	if (s.multi) {
		// Admite varios cables: cápsula alargada, como en Blender.
		const ImVec2 a(s.pos.x - r, s.pos.y - r * 1.9f), b(s.pos.x + r, s.pos.y + r * 1.9f);
		dl->AddRectFilled(ImVec2(a.x - 1.2f, a.y - 1.2f), ImVec2(b.x + 1.2f, b.y + 1.2f), rim, r + 1.2f);
		dl->AddRectFilled(a, b, col, r);
	} else {
		dl->AddCircleFilled(s.pos, r + 1.2f, rim);
		dl->AddCircleFilled(s.pos, r, col);
	}
}

bool NodeEditor::drawNode(Node& n, const NodeType* t, NodeHost& host, NodeEval& ev, ImDrawList* dl, ImDrawListSplitter& sp, int z, bool blocked) {
	const Layout& L = layouts[n.id];
	if (!overlaps(L.min, L.max, origin, add(origin, canvasSize))) return false; // fuera de la vista
	bool changed = false;
	ImFont* font = ImGui::GetFont();
	const float fs = ImGui::GetFontSize();
	const float hh = headerU * zoom, rowH = rowU * zoom, pad = padU * zoom, padX = 9.0f * zoom;
	const float frameH = ImGui::GetFrameHeight();
	const float r = 5.0f * zoom;
	const bool sel = selected.count(n.id) > 0;
	const ImU32 textCol = ImGui::GetColorU32(ImGuiCol_Text);
	const ImU32 dimCol = ImGui::GetColorU32(ImGuiCol_TextDisabled);

	// Fondo del nodo (canal de detrás).
	sp.SetCurrentChannel(dl, 1 + 2 * z);
	dl->AddRectFilled(ImVec2(L.min.x + 3.0f * zoom, L.min.y + 4.0f * zoom), ImVec2(L.max.x + 3.0f * zoom, L.max.y + 4.0f * zoom), IM_COL32(0, 0, 0, 70), r);
	dl->AddRectFilled(L.min, L.max, n.muted ? IM_COL32(54, 44, 44, 235) : IM_COL32(48, 48, 48, 242), r);
	ImU32 head = t ? headerColor(t->category) : IM_COL32(110, 30, 30, 255);
	if (n.muted) head = IM_COL32(88, 52, 52, 255);
	dl->AddRectFilled(L.min, ImVec2(L.max.x, L.min.y + hh), head, r, n.collapsed ? ImDrawFlags_RoundCornersAll : ImDrawFlags_RoundCornersTop);
	dl->AddRect(L.min, L.max, sel ? kSelected : IM_COL32(14, 14, 14, 255), r, 0, sel ? 2.0f : 1.0f);

	// Contenido (canal de delante).
	sp.SetCurrentChannel(dl, 2 + 2 * z);
	ImGui::PushID(n.id);
	const std::string tipBefore = tip; // un nodo tapado no enseña sus explicaciones
	if (blocked) {
		// Otro nodo tapa a este, o se está arrastrando algo: los controles no responden (sin cambiar su aspecto).
		ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.0f);
		ImGui::BeginDisabled();
	}
	const auto setValue = [&](const SocketDef& s, const NodeValue& v) {
		if (!host.setValue(n, s, v)) n.values[s.key] = v;
		changed = true;
	};

	// Cabecera: flecha para plegar (como H) y nombre.
	ImGui::SetCursorScreenPos(L.min);
	if (ImGui::InvisibleButton("##plegar", ImVec2(hh, hh))) {
		n.collapsed = !n.collapsed;
		changed = true;
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) tip = n.collapsed ? "Desplegar el nodo (H)" : "Plegar el nodo (H)";
	arrow(dl, ImVec2(L.min.x + hh * 0.5f, L.min.y + hh * 0.5f), fs * 0.28f, !n.collapsed, IM_COL32(230, 230, 230, 200));
	std::string title = t ? host.title(n, *t) : "Nodo desconocido (" + n.type + ")";
	if (n.muted) title += "  (silenciado)";
	const ImVec4 clip(L.min.x, L.min.y, L.max.x - 4.0f * zoom, L.min.y + hh);
	dl->AddText(font, fs, ImVec2(L.min.x + hh, L.min.y + (hh - fs) * 0.5f), n.muted ? IM_COL32(200, 170, 170, 255) : IM_COL32(238, 238, 238, 255),
		title.c_str(), nullptr, 0.0f, &clip);

	if (t && !n.collapsed) {
		float y = L.min.y + hh + pad;
		const float innerW = L.max.x - L.min.x - 2.0f * padX;
		for (const Row& row : L.rows) {
			const float cy = y + rowH * 0.5f;
			const float wy = y + (rowH - frameH) * 0.5f; // altura de los controles
			const float ty = cy - fs * 0.5f;             // altura del texto
			switch (row.kind) {
			case Row::Output: {
				const SocketDef& s = t->outputs[row.index];
				const ImVec2 ts = ImGui::CalcTextSize(s.label.c_str());
				dl->AddText(font, fs, ImVec2(L.max.x - padX - ts.x, ty), textCol, s.label.c_str());
				// Valor de este momento, para ver qué hace el nodo.
				if (t->eval && s.kind == SocketKind::Float) {
					dl->AddText(font, fs, ImVec2(L.min.x + padX, ty), dimCol, number(ev.output(n, row.index).x).c_str());
				} else if (t->eval && s.kind == SocketKind::Color) {
					const float q = fs * 0.8f;
					dl->AddRectFilled(ImVec2(L.min.x + padX, cy - q * 0.5f), ImVec2(L.min.x + padX + q * 1.6f, cy + q * 0.5f), toU32(ev.output(n, row.index)), 2.0f * zoom);
				}
				break;
			}
			case Row::Option: {
				const OptionDef& o = t->options[row.index];
				ImGui::PushID(o.key.c_str());
				ImGui::SetCursorScreenPos(ImVec2(L.min.x + padX, wy));
				int v = n.option(o);
				if (host.getOption(n, o, v) && !o.items.empty()) v = std::clamp(v, 0, int(o.items.size()) - 1);
				const auto setOption = [&](int value) {
					if (!host.setOption(n, o, value)) n.options[o.key] = value;
					changed = true;
				};
				if (o.items.empty()) {
					bool b = v != 0;
					if (ImGui::Checkbox(o.label.c_str(), &b)) setOption(b ? 1 : 0);
					if (!o.help.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) tip = o.help;
				} else {
					ImGui::SetNextItemWidth(innerW);
					if (ImGui::BeginCombo("##opcion", o.items[v].c_str())) {
						for (int i = 0; i < int(o.items.size()); ++i) {
							if (ImGui::Selectable(o.items[i].c_str(), i == v) && i != v) setOption(i);
						}
						ImGui::EndCombo();
					} else if (!o.help.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
						tip = o.label + ". " + o.help;
					}
				}
				ImGui::PopID();
				break;
			}
			case Row::Section: {
				ImGui::PushID(row.section.c_str());
				ImGui::SetCursorScreenPos(ImVec2(L.min.x + 1.0f, y));
				const std::string key = std::to_string(n.id) + "/" + row.section;
				const bool open = openSections.count(key) > 0;
				// Arrastrando un cable por encima de una sección plegada: se abre sola para poder soltarlo dentro.
				if (!open && mode == Mode::Link && linkFrom.output && hoverTop == n.id
					&& inside(ImGui::GetIO().MousePos, ImVec2(L.min.x, y), ImVec2(L.max.x, y + rowH))) {
					openSections.insert(key);
					autoOpened.push_back(key);
				}
				if (ImGui::InvisibleButton("##seccion", ImVec2(std::max(L.max.x - L.min.x - 2.0f, 1.0f), rowH))) {
					if (open) openSections.erase(key);
					else openSections.insert(key);
				}
				if (ImGui::IsItemHovered()) dl->AddRectFilled(ImVec2(L.min.x + 1.0f, y), ImVec2(L.max.x - 1.0f, y + rowH), IM_COL32(255, 255, 255, 14));
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) tip = open ? "Plegar la sección" : "Desplegar la sección";
				dl->AddLine(ImVec2(L.min.x + 4.0f * zoom, y), ImVec2(L.max.x - 4.0f * zoom, y), IM_COL32(255, 255, 255, 24));
				arrow(dl, ImVec2(L.min.x + padX + fs * 0.3f, cy), fs * 0.26f, open, IM_COL32(200, 200, 200, 200));
				dl->AddText(font, fs, ImVec2(L.min.x + padX + fs * 0.9f, ty), IM_COL32(205, 205, 205, 255), row.section.c_str());
				ImGui::PopID();
				break;
			}
			case Row::Input: {
				const SocketDef& s = t->inputs[row.index];
				const std::string label = host.label(n, s);
				ImGui::PushID(s.key.c_str());
				if (row.linked) {
					// Con cable: el nombre y el valor que llega en este momento.
					dl->AddText(font, fs, ImVec2(L.min.x + padX, ty), textCol, label.c_str());
					if (s.kind == SocketKind::Float) {
						const std::string v = number(ev.input(n, s).x);
						const ImVec2 ts = ImGui::CalcTextSize(v.c_str());
						dl->AddText(font, fs, ImVec2(L.max.x - padX - ts.x, ty), dimCol, v.c_str());
					} else if (s.kind == SocketKind::Color) {
						const float q = fs * 0.8f;
						dl->AddRectFilled(ImVec2(L.max.x - padX - q * 1.6f, cy - q * 0.5f), ImVec2(L.max.x - padX, cy + q * 0.5f), toU32(ev.input(n, s)), 2.0f * zoom);
					}
				} else if (s.kind == SocketKind::Color || s.kind == SocketKind::Float) {
					// Animado: verde; con keyframe en este fotograma: amarillo (como en Blender y en Propiedades).
					const int anim = host.animState(n, s);
					if (anim > 0) {
						const ImVec4 base = anim == 2 ? keyedColor() : animatedColor();
						ImGui::PushStyleColor(ImGuiCol_FrameBg, base);
						ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(base.x + 0.07f, base.y + 0.07f, base.z + 0.07f, 1.0f));
						ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(base.x + 0.12f, base.y + 0.12f, base.z + 0.12f, 1.0f));
					}
					bool edited = false;
					NodeValue value = ev.own(n, s);
					if (s.kind == SocketKind::Color) {
						dl->AddText(font, fs, ImVec2(L.min.x + padX, ty), textCol, label.c_str());
						float c[3] = { value.x, value.y, value.z };
						ImGui::SetCursorScreenPos(ImVec2(L.max.x - padX - frameH * 1.6f, wy));
						if (ImGui::ColorEdit3("##color", c, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
							value = { c[0], c[1], c[2] };
							edited = true;
						}
					} else {
						float f = value.x;
						ImGui::SetCursorScreenPos(ImVec2(L.min.x + padX, wy));
						ImGui::SetNextItemWidth(innerW);
						const std::string fmt = label + "  " + s.format;
						if (s.angle) {
							// Ángulo con vueltas («1x +90°», como After Effects): sin tope, cada 360° es una vuelta.
							std::string shown = label + "  " + angleText(f);
							for (size_t p = shown.find('%'); p != std::string::npos; p = shown.find('%', p + 2)) shown.insert(p, "%");
							edited = ImGui::DragFloat("##valor", &f, 1.0f, 0.0f, 0.0f, shown.c_str());
							if (edited) f = limitAngle(f);
						} else if (s.free) {
							edited = ImGui::DragFloat("##valor", &f, 0.01f + std::abs(f) * 0.005f, 0.0f, 0.0f, fmt.c_str());
						} else {
							ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;
							if (s.log) flags |= ImGuiSliderFlags_Logarithmic;
							edited = ImGui::SliderFloat("##valor", &f, s.min, s.max, fmt.c_str(), flags);
						}
						value = NodeValue(f);
					}
					if (anim > 0) ImGui::PopStyleColor(3);
					if (ImGui::IsItemHovered()) {
						hoverNode = n.id;
						hoverInput = s.key;
					}
					if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
						tip = s.help;
						if (anim >= 0) tip += std::string(tip.empty() ? "" : "\n\n") + "I: keyframe en este fotograma · Alt+I: quitarlo";
					}
					if (edited) setValue(s, value);
				} else {
					// Imagen o Emisor: solo se conectan con un cable.
					dl->AddText(font, fs, ImVec2(L.min.x + padX, ty), textCol, label.c_str());
				}
				ImGui::PopID();
				break;
			}
			}
			y += rowH;
		}
	}
	if (blocked) {
		ImGui::EndDisabled();
		ImGui::PopStyleVar();
		tip = tipBefore;
	}
	ImGui::PopID();

	// Conectores encima de todo el nodo.
	for (const auto& s : sockets) {
		if (s.node == n.id) drawSocket(dl, s);
	}
	return changed;
}

//--------------------------------------------------------------
bool NodeEditor::draw(NodeGraph& g, const NodeRegistry& reg, NodeHost& host, const EvalContext& ctx) {
	bool changed = pendingChange;
	pendingChange = false;
	ImGuiIO& io = ImGui::GetIO();

	// Medidas a zoom 1, antes de escalar la letra.
	const float frameU = ImGui::GetFrameHeight();
	rowU = frameU + 4.0f;
	headerU = frameU + 4.0f;
	padU = 5.0f;
	syncOrder(g);

	ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(29, 29, 29, 255));
	ImGui::BeginChild("lienzo_nodos", ImVec2(0, 0), ImGuiChildFlags_None,
		ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove);
	ImGui::PopStyleColor();
	origin = ImGui::GetCursorScreenPos();
	canvasSize = ImGui::GetContentRegionAvail();
	canvasSize.x = std::max(canvasSize.x, 1.0f);
	canvasSize.y = std::max(canvasSize.y, 1.0f);
	const bool winHovered = ImGui::IsWindowHovered();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 mouse = io.MousePos;

	buildLayouts(g, reg, host);
	if (needFrame && canvasSize.x > 60.0f && canvasSize.y > 60.0f) {
		frameAll(g, frameMinZoom);
		needFrame = false;
	}
	placeLayouts(g, reg);
	drawGrid(dl);

	// Recordatorio de los atajos, abajo a la izquierda (como la barra de estado de Blender), debajo de los nodos.
	const char* hint = "Mayús+A añadir  ·  arrastra un conector para unir  ·  Ctrl+clic der. corta  ·  Ctrl+C / Ctrl+V copia y pega  ·  rueda zoom  ·  botón central mueve  ·  Inicio encuadra";
	dl->AddText(ImVec2(origin.x + 8.0f, origin.y + canvasSize.y - ImGui::GetFontSize() - 6.0f), IM_COL32(160, 160, 160, 150), hint);

	// Fondo del lienzo: recoge los clics que no caen en un control de un nodo.
	ImGui::SetCursorScreenPos(origin);
	ImGui::SetNextItemAllowOverlap();
	ImGui::InvisibleButton("##fondo_nodos", canvasSize,
		ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	const bool bgActivated = ImGui::IsItemActivated();

	// G (mover) en curso: los nodos siguen al ratón. Clic o Intro confirma; clic derecho o Esc cancela.
	bool clickUsed = false;
	if (mode == Mode::Grab) {
		// Con el ratón fuera de la ventana no hay posición: los nodos se quedan quietos (si no, saldrían a una
		// posición no válida que se guardaría en el proyecto).
		const bool mouseOk = ImGui::IsMousePosValid(&mouse);
		if (!ImGui::IsMousePosValid(&grabMouse) && mouseOk) grabMouse = mouse;
		if (mouseOk && ImGui::IsMousePosValid(&grabMouse)) {
			const glm::vec2 d((mouse.x - grabMouse.x) / zoom, (mouse.y - grabMouse.y) / zoom);
			for (const auto& kv : moveStart) {
				Node* n = g.find(kv.first);
				if (n && n->pos != kv.second + d) {
					n->pos = kv.second + d;
					changed = true;
				}
			}
		}
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)
			|| ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
			mode = Mode::None;
			clickUsed = true;
		} else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
			for (const auto& kv : moveStart) {
				if (Node* n = g.find(kv.first)) n->pos = kv.second;
			}
			mode = Mode::None;
			clickUsed = true;
			changed = true;
		}
		if (mode == Mode::None) placeLayouts(g, reg);
	}

	// Nodos y cables, a la escala del zoom.
	const int top = hitNode(mouse);
	hoverTop = top;
	hoverNode = 0;
	hoverInput.clear();
	NodeEval ev(g, reg, ctx, &host);
	{
		const ImGuiStyle& st = ImGui::GetStyle();
		const ImVec2 fp = st.FramePadding, is = st.ItemSpacing, iis = st.ItemInnerSpacing;
		const float grab = st.GrabMinSize, fr = st.FrameRounding, gr = st.GrabRounding;
		ImGui::PushFont(nullptr, std::max(4.0f, std::round(st.FontSizeBase * zoom * 2.0f) * 0.5f));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fp.x * zoom, fp.y * zoom));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(is.x * zoom, is.y * zoom));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(iis.x * zoom, iis.y * zoom));
		ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, std::max(grab * zoom, 4.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, fr * zoom);
		ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, gr * zoom);

		const int count = int(order.size());
		ImDrawListSplitter splitter;
		splitter.Split(dl, 2 + 2 * count);

		// Cables, detrás de los nodos.
		splitter.SetCurrentChannel(dl, 0);
		const float th = std::clamp(zoom, 0.6f, 1.5f);
		for (const auto& l : g.links) {
			const SocketRef* a = findSocket(l.fromNode, l.fromSocket, true);
			const SocketRef* b = findSocket(l.toNode, l.toSocket, false);
			if (!a || !b) continue;
			const Node* na = g.find(l.fromNode);
			const Node* nb = g.find(l.toNode);
			const bool muted = (na && na->muted) || (nb && nb->muted);
			const bool hot = selected.count(l.fromNode) || selected.count(l.toNode);
			ImU32 col = socketColor(a->kind, 210);
			if (!socketsCompatible(a->kind, b->kind)) col = IM_COL32(230, 60, 60, 230);
			else if (muted) col = IM_COL32(170, 70, 70, 200);
			drawLink(dl, a->pos, b->pos, col, (hot ? 3.0f : 2.0f) * th);
		}

		for (int z = 0; z < count; ++z) {
			Node* n = g.find(order[z]);
			if (!n) continue;
			const Layout& L = layouts[n->id];
			const bool blocked = mode != Mode::None || (top != n->id && inside(mouse, L.min, L.max));
			changed |= drawNode(*n, reg.find(n->type), host, ev, dl, splitter, z, blocked);
		}

		// Encima de todo: cable en curso, rectángulo de selección y cuchillo.
		splitter.SetCurrentChannel(dl, 1 + 2 * count);
		if (mode == Mode::Link) {
			const SocketRef* target = hitSocket(mouse);
			const bool ok = target && canConnect(g, linkFrom, *target);
			const ImVec2 end = ok ? target->pos : mouse;
			if (linkFrom.output) drawLink(dl, linkFrom.pos, end, socketColor(linkFrom.kind), 2.0f * th);
			else drawLink(dl, end, linkFrom.pos, socketColor(linkFrom.kind), 2.0f * th);
			if (ok) dl->AddCircle(target->pos, std::max(6.0f, 8.0f * zoom), IM_COL32(255, 255, 255, 220), 0, 1.5f);
		} else if (mode == Mode::Box) {
			const ImVec2 a(std::min(pressPos.x, mouse.x), std::min(pressPos.y, mouse.y));
			const ImVec2 b(std::max(pressPos.x, mouse.x), std::max(pressPos.y, mouse.y));
			dl->AddRectFilled(a, b, IM_COL32(255, 160, 50, 28));
			dl->AddRect(a, b, IM_COL32(255, 160, 50, 200));
		} else if (mode == Mode::Knife && !knife.empty()) {
			std::vector<ImVec2> pts = knife;
			pts.push_back(mouse);
			dl->AddPolyline(pts.data(), int(pts.size()), IM_COL32(255, 90, 90, 230), ImDrawFlags_None, 1.5f);
		}
		splitter.Merge(dl);

		ImGui::PopStyleVar(6);
		ImGui::PopFont();
	}

	// Clics en el fondo o en un nodo (fuera de sus controles).
	if (bgActivated && !clickUsed && mode == Mode::None) {
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
			changed |= pressLeft(g, host, mouse);
		} else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
			pressPos = mouse;
			if (io.KeyCtrl) {
				mode = Mode::Knife;
				knife = { mouse };
			} else {
				mode = Mode::RightClick;
			}
		} else if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
			mode = Mode::Pan;
		}
	}

	switch (mode) {
	case Mode::Move:
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			if (!moved && dist(mouse, pressPos) > 3.0f) moved = true;
			if (moved) {
				const glm::vec2 d((mouse.x - pressPos.x) / zoom, (mouse.y - pressPos.y) / zoom);
				for (const auto& kv : moveStart) {
					Node* n = g.find(kv.first);
					if (n && n->pos != kv.second + d) {
						n->pos = kv.second + d;
						changed = true;
					}
				}
			}
		} else {
			// Clic sin arrastrar sobre un nodo ya seleccionado: se queda solo ese.
			if (!moved && !io.KeyShift) select(clickNode, g, host);
			mode = Mode::None;
		}
		break;
	case Mode::Box:
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			if (dist(mouse, pressPos) < 4.0f) {
				if (!boxAdd) selected.clear();
			} else {
				if (!boxAdd) selected.clear();
				const ImVec2 a(std::min(pressPos.x, mouse.x), std::min(pressPos.y, mouse.y));
				const ImVec2 b(std::max(pressPos.x, mouse.x), std::max(pressPos.y, mouse.y));
				for (const auto& kv : layouts) {
					if (overlaps(kv.second.min, kv.second.max, a, b)) selected.insert(kv.first);
				}
			}
			mode = Mode::None;
		}
		break;
	case Mode::Link:
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			changed |= finishLink(g, mouse);
			mode = Mode::None;
			// Las secciones que se abrieron solas se vuelven a plegar (la entrada conectada sigue a la vista).
			for (const auto& k : autoOpened) openSections.erase(k);
			autoOpened.clear();
		}
		break;
	case Mode::Knife:
		if (ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
			if (dist(mouse, knife.back()) > 4.0f) knife.push_back(mouse);
		} else {
			knife.push_back(mouse);
			changed |= cutLinks(g);
			knife.clear();
			mode = Mode::None;
		}
		break;
	case Mode::Pan:
		if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
			pan.x += io.MouseDelta.x / zoom;
			pan.y += io.MouseDelta.y / zoom;
		} else {
			mode = Mode::None;
		}
		break;
	case Mode::RightClick:
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
			if (dist(mouse, pressPos) < 5.0f) openAdd = true;
			mode = Mode::None;
		}
		break;
	default:
		break;
	}

	// Rueda: zoom hacia donde está el ratón.
	if (winHovered && io.MouseWheel != 0.0f) {
		const glm::vec2 before = toGraph(mouse);
		zoom = std::clamp(zoom * std::pow(1.12f, io.MouseWheel), 0.25f, 2.0f);
		pan += toGraph(mouse) - before;
	}

	// Atajos de Blender con el ratón sobre el lienzo.
	if (winHovered && !io.WantTextInput && !ImGui::IsAnyItemActive() && mode == Mode::None) {
		const bool keyAdd = ImGui::IsKeyChordPressed(ImGuiKey_I);
		const bool keyRemove = ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_I);
		if ((keyAdd || keyRemove) && hoverNode) {
			// I / Alt+I con el ratón sobre un valor: keyframe en este fotograma, como en Blender.
			Node* n = g.find(hoverNode);
			const NodeType* t = n ? reg.find(n->type) : nullptr;
			const int i = t ? t->inputIndex(hoverInput) : -1;
			if (i >= 0) {
				if (host.animState(*n, t->inputs[i]) < 0) message = "Este valor no se puede animar con keyframes";
				else changed |= host.keyframe(*n, t->inputs[i], keyAdd);
			}
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_A)) {
			openAdd = true;
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_A)) {
			for (const auto& n : g.nodes) selected.insert(n.id);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_A)) {
			selected.clear();
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_G)) {
			startGrab(g);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_D)) {
			changed |= duplicateSelected(g, reg, host);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) {
			copySelected(g, reg, host);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) {
			changed |= paste(g, host, toGraph(mouse)); // donde está el ratón
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_X) || ImGui::IsKeyChordPressed(ImGuiKey_Delete)) {
			changed |= deleteSelected(g, host);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_M)) {
			changed |= toggleMute(g, reg);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_H)) {
			changed |= toggleCollapse(g);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_Home)) {
			needFrame = true;
			frameMinZoom = 0.25f;
		}
	}

	// Explicación del control bajo el ratón (a tamaño normal aunque haya zoom).
	if (!tip.empty()) {
		if (ImGui::BeginTooltip()) {
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
			ImGui::TextUnformatted(tip.c_str());
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
		tip.clear();
	}

	// Menú Añadir (Mayús+A o clic derecho), con buscador.
	if (openAdd) {
		ImGui::OpenPopup("nodos_anadir");
		openAdd = false;
		search.clear();
		searchFocus = true;
	}
	if (ImGui::BeginPopup("nodos_anadir")) {
		ImGui::TextDisabled("Añadir");
		ImGui::Separator();
		if (searchFocus) {
			ImGui::SetKeyboardFocusHere();
			searchFocus = false;
		}
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13.0f);
		const bool enter = ImGui::InputTextWithHint("##buscar", "Buscar...", &search, ImGuiInputTextFlags_EnterReturnsTrue);
		// Sin ratón sobre la ventana (Intro con el ratón fuera), en el centro del lienzo.
		const ImVec2 at = ImGui::IsMousePosValid() ? io.MousePos : ImVec2(origin.x + canvasSize.x * 0.5f, origin.y + canvasSize.y * 0.5f);
		const int id = addMenu(g, reg, host, toGraph(at), search, enter);
		if (id) {
			// El nodo nuevo aparece bajo el ratón y lo sigue hasta hacer clic, como en Blender.
			if (Node* n = g.find(id)) {
				const NodeType* t = reg.find(n->type);
				n->pos = toGraph(at) - glm::vec2((t ? t->width : 150.0f) * 0.5f, headerU * 0.5f);
			}
			syncOrder(g);
			select(id, g, host);
			startGrab(g);
			changed = true;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	ImGui::EndChild();
	return changed;
}

//--------------------------------------------------------------
bool NodeEditor::pressLeft(NodeGraph& g, NodeHost& host, const ImVec2& m) {
	ImGuiIO& io = ImGui::GetIO();
	if (const SocketRef* s = hitSocket(m)) {
		if (s->output) {
			linkFrom = *s;
			mode = Mode::Link;
			return false;
		}
		// Entrada con cable: se suelta y se sigue arrastrando desde su salida, como en Blender.
		const auto into = g.linksInto(s->node, s->key);
		if (!into.empty()) {
			const Link l = *into.back();
			const SocketRef* from = findSocket(l.fromNode, l.fromSocket, true);
			for (auto it = g.links.begin(); it != g.links.end(); ++it) {
				if (it->fromNode == l.fromNode && it->fromSocket == l.fromSocket && it->toNode == l.toNode && it->toSocket == l.toSocket) {
					g.links.erase(it);
					break;
				}
			}
			if (from) {
				linkFrom = *from;
				mode = Mode::Link;
			}
			return true;
		}
		linkFrom = *s;
		mode = Mode::Link;
		return false;
	}
	const int hit = hitNode(m);
	if (hit) {
		bringToFront(hit);
		if (io.KeyShift && selected.count(hit)) {
			selected.erase(hit); // Mayús+clic sobre uno seleccionado: se quita de la selección
			if (active == hit) active = 0;
			return false;
		}
		if (io.KeyShift) selected.insert(hit);
		else if (!selected.count(hit)) selected = { hit };
		active = hit;
		if (Node* n = g.find(hit)) host.onSelect(*n);
		clickNode = hit;
		pressPos = m;
		moved = false;
		moveStart.clear();
		for (int id : selected) {
			if (Node* n = g.find(id)) moveStart[id] = n->pos;
		}
		mode = Mode::Move;
		return false;
	}
	pressPos = m;
	boxAdd = io.KeyShift;
	mode = Mode::Box;
	return false;
}

bool NodeEditor::finishLink(NodeGraph& g, const ImVec2& m) {
	const SocketRef* t = hitSocket(m);
	if (!t || t->output == linkFrom.output || t->node == linkFrom.node) return false;
	const SocketRef out = linkFrom.output ? linkFrom : *t;
	const SocketRef in = linkFrom.output ? *t : linkFrom;
	if (!socketsCompatible(out.kind, in.kind)) {
		message = "Esos dos conectores no se pueden unir (son de tipos distintos)";
		return false;
	}
	if (g.reaches(in.node, out.node)) {
		message = "Ese cable haría un bucle (un nodo que se mueve a sí mismo)";
		return false;
	}
	if (g.hasLink(out.node, out.key, in.node, in.key)) return false;
	if (!in.multi) {
		g.links.erase(std::remove_if(g.links.begin(), g.links.end(),
			[&](const Link& l) { return l.toNode == in.node && l.toSocket == in.key; }), g.links.end());
	}
	g.links.push_back({ out.node, out.key, in.node, in.key });
	return true;
}

bool NodeEditor::cutLinks(NodeGraph& g) {
	if (knife.size() < 2) return false;
	std::vector<Link> keep;
	bool cut = false;
	for (const auto& l : g.links) {
		const SocketRef* a = findSocket(l.fromNode, l.fromSocket, true);
		const SocketRef* b = findSocket(l.toNode, l.toSocket, false);
		bool hit = false;
		if (a && b) {
			const float dx = std::max(std::abs(b->pos.x - a->pos.x) * 0.5f, 30.0f * zoom);
			const ImVec2 p1(a->pos.x + dx, a->pos.y), p2(b->pos.x - dx, b->pos.y);
			ImVec2 prev = a->pos;
			for (int i = 1; i <= 24 && !hit; ++i) {
				const ImVec2 cur = bezier(a->pos, p1, p2, b->pos, float(i) / 24.0f);
				for (size_t k = 1; k < knife.size() && !hit; ++k) hit = segmentsCross(prev, cur, knife[k - 1], knife[k]);
				prev = cur;
			}
		}
		if (hit) cut = true;
		else keep.push_back(l);
	}
	g.links = keep;
	return cut;
}

int NodeEditor::addMenu(NodeGraph& g, const NodeRegistry& reg, NodeHost& host, glm::vec2 pos, const std::string& filter, bool enter) {
	struct Entry {
		std::string category, label, help;
		std::function<int(NodeGraph&, glm::vec2)> create;
	};
	std::vector<Entry> entries;
	for (const auto& t : reg.all()) {
		if (!t.addable || (t.unique && g.findType(t.key))) continue;
		const std::string key = t.key;
		entries.push_back({ t.category, t.label, t.help, [key](NodeGraph& gg, glm::vec2 p) { return gg.add(key, p).id; } });
	}
	for (const auto& e : host.addEntries()) entries.push_back({ e.category, e.label, e.help, e.create });

	int created = 0;
	if (filter.empty()) {
		for (const auto& cat : nodeCategories()) {
			const bool any = std::any_of(entries.begin(), entries.end(), [&](const Entry& e) { return e.category == cat; });
			if (!any || !ImGui::BeginMenu(cat.c_str())) continue;
			for (const auto& e : entries) {
				if (e.category != cat) continue;
				if (ImGui::MenuItem(e.label.c_str())) created = e.create(g, pos);
				if (!e.help.empty()) {
					if (ImGui::BeginItemTooltip()) {
						ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
						ImGui::TextUnformatted(e.help.c_str());
						ImGui::PopTextWrapPos();
						ImGui::EndTooltip();
					}
				}
			}
			ImGui::EndMenu();
		}
	} else {
		const std::string f = fold(filter);
		int shown = 0;
		for (const auto& e : entries) {
			if (fold(e.label).find(f) == std::string::npos && fold(e.category).find(f) == std::string::npos) continue;
			const std::string item = e.label + "##" + e.category;
			const std::string where = "   " + e.category; // un hueco para que no se pegue al nombre
			if (ImGui::MenuItem(item.c_str(), where.c_str()) || (enter && shown == 0 && !created)) created = e.create(g, pos);
			++shown;
		}
		if (!shown) ImGui::TextDisabled("Ningún nodo se llama así");
	}
	return created;
}

void NodeEditor::menuBar(NodeGraph& g, const NodeRegistry& reg, NodeHost& host) {
	if (ImGui::BeginMenu("Añadir")) {
		const glm::vec2 center = toGraph(ImVec2(origin.x + canvasSize.x * 0.5f, origin.y + canvasSize.y * 0.5f));
		const int id = addMenu(g, reg, host, center, std::string(), false);
		if (id) {
			if (Node* n = g.find(id)) {
				const NodeType* t = reg.find(n->type);
				n->pos = center - glm::vec2((t ? t->width : 150.0f) * 0.5f, 40.0f);
			}
			syncOrder(g);
			select(id, g, host);
			pendingChange = true;
		}
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Nodo")) {
		const bool sel = !selected.empty();
		if (ImGui::MenuItem("Duplicar", "Mayús+D", false, sel)) pendingChange |= duplicateSelected(g, reg, host);
		if (ImGui::MenuItem("Copiar", "Ctrl+C", false, sel)) copySelected(g, reg, host);
		if (ImGui::BeginItemTooltip()) {
			ImGui::TextUnformatted("Copia los nodos seleccionados (con sus emisores, Fluidos y keyframes) para pegarlos\n"
				"en esta composición o en otra: ábrela en el panel Proyecto y pulsa Ctrl+V sobre el panel Nodos.");
			ImGui::EndTooltip();
		}
		if (ImGui::MenuItem("Pegar", "Ctrl+V", false, !clip.nodes.empty())) {
			pendingChange |= paste(g, host, toGraph(ImVec2(origin.x + canvasSize.x * 0.5f, origin.y + canvasSize.y * 0.5f)));
		}
		if (ImGui::MenuItem("Borrar", "X", false, sel)) pendingChange |= deleteSelected(g, host);
		ImGui::Separator();
		if (ImGui::MenuItem("Silenciar", "M", false, sel)) pendingChange |= toggleMute(g, reg);
		if (ImGui::BeginItemTooltip()) {
			ImGui::TextUnformatted("Un nodo silenciado deja de actuar: lo que conecta vuelve a su valor propio.");
			ImGui::EndTooltip();
		}
		if (ImGui::MenuItem("Plegar", "H", false, sel)) pendingChange |= toggleCollapse(g);
		ImGui::Separator();
		if (ImGui::MenuItem("Seleccionar todo", "A")) {
			for (const auto& n : g.nodes) selected.insert(n.id);
		}
		if (ImGui::MenuItem("No seleccionar nada", "Alt+A")) selected.clear();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Vista")) {
		if (ImGui::MenuItem("Encuadrar todo", "Inicio")) {
			needFrame = true;
			frameMinZoom = 0.25f;
		}
		ImGui::EndMenu();
	}
}

//--------------------------------------------------------------
void NodeEditor::select(int id, NodeGraph& g, NodeHost& host) {
	selected = { id };
	active = id;
	bringToFront(id);
	if (Node* n = g.find(id)) host.onSelect(*n);
}

void NodeEditor::startGrab(NodeGraph& g) {
	moveStart.clear();
	for (int id : selected) {
		if (Node* n = g.find(id)) moveStart[id] = n->pos;
	}
	if (moveStart.empty()) return;
	grabMouse = ImGui::GetIO().MousePos;
	mode = Mode::Grab;
}

bool NodeEditor::deleteSelected(NodeGraph& g, NodeHost& host) {
	bool changed = false, blocked = false;
	const std::vector<int> ids(selected.begin(), selected.end());
	for (int id : ids) {
		const Node* n = g.find(id);
		if (!n) continue;
		if (!host.canDelete(*n)) {
			blocked = true;
			continue;
		}
		const Node copy = *n;
		host.onDelete(copy);
		g.remove(id);
		selected.erase(id);
		changed = true;
	}
	if (blocked) message = "La Salida y el último Fluido no se pueden borrar: una composición siempre tiene uno de cada";
	return changed;
}

bool NodeEditor::duplicateSelected(NodeGraph& g, const NodeRegistry& reg, NodeHost& host) {
	std::vector<int> sources;
	for (const auto& n : g.nodes) {
		if (!selected.count(n.id)) continue;
		const NodeType* t = reg.find(n.type);
		if (t && !t->unique && host.canDuplicate(n)) sources.push_back(n.id);
	}
	if (sources.empty()) {
		if (!selected.empty()) message = "La Salida no se puede duplicar";
		return false;
	}
	std::map<int, int> copies;
	for (int id : sources) {
		Node copy = *g.find(id);
		copy.id = g.nextId++;
		copy.pos += glm::vec2(30.0f, 30.0f);
		g.nodes.push_back(copy);
		copies[id] = copy.id;
		host.onDuplicated(g, id, copy.id);
	}
	// Los cables entre los nodos duplicados también se duplican (como en Blender).
	const std::vector<Link> existing = g.links;
	for (const auto& l : existing) {
		const auto a = copies.find(l.fromNode), b = copies.find(l.toNode);
		if (a != copies.end() && b != copies.end()) g.links.push_back({ a->second, l.fromSocket, b->second, l.toSocket });
	}
	selected.clear();
	syncOrder(g);
	for (const auto& kv : copies) {
		selected.insert(kv.second);
		bringToFront(kv.second);
	}
	const auto a = copies.find(active);
	active = a != copies.end() ? a->second : copies.rbegin()->second; // la copia del activo
	startGrab(g);
	return true;
}

// Ctrl+C, como en Blender: los nodos seleccionados y los cables entre ellos. Lo que vive fuera del nodo (el
// emisor de un nodo Emisor, los ajustes de un Fluido) lo guarda el anfitrión. La Salida no se copia.
bool NodeEditor::copySelected(const NodeGraph& g, const NodeRegistry& reg, const NodeHost& host) {
	Clipboard c;
	std::set<int> ids;
	bool skipped = false;
	for (const auto& n : g.nodes) {
		if (!selected.count(n.id)) continue;
		const NodeType* t = reg.find(n.type);
		if (!t || t->unique || !host.canDuplicate(n)) {
			skipped = true;
			continue;
		}
		c.nodes.push_back(n);
		c.extras.push_back(host.copyExtra(n));
		ids.insert(n.id);
	}
	if (c.nodes.empty()) {
		message = skipped ? "La Salida no se puede copiar" : "Selecciona los nodos que quieres copiar";
		return false;
	}
	for (const auto& l : g.links) {
		if (ids.count(l.fromNode) && ids.count(l.toNode)) c.links.push_back(l);
	}
	glm::vec2 lo = c.nodes.front().pos, hi = lo;
	for (const auto& n : c.nodes) {
		lo = glm::min(lo, n.pos);
		hi = glm::max(hi, n.pos);
	}
	c.center = (lo + hi) * 0.5f;
	const size_t count = c.nodes.size();
	clip = std::move(c);
	message = (count == 1 ? std::string("1 nodo copiado") : std::to_string(count) + " nodos copiados") +
		". Para pegarlo en otra composición: ábrela (panel Proyecto) y pulsa Ctrl+V con el ratón sobre el panel Nodos.";
	return true;
}

// Ctrl+V: los nodos copiados, centrados en «at», con sus cables y seleccionados. Se puede pegar varias veces.
bool NodeEditor::paste(NodeGraph& g, NodeHost& host, glm::vec2 at) {
	if (clip.nodes.empty()) {
		message = "No hay nodos copiados: selecciónalos y pulsa Ctrl+C";
		return false;
	}
	std::map<int, int> ids; // id copiado -> id nuevo
	std::vector<int> created;
	for (const auto& src : clip.nodes) {
		Node n = src;
		n.id = g.nextId++;
		n.pos = src.pos - clip.center + at;
		g.nodes.push_back(n);
		ids[src.id] = n.id;
		created.push_back(n.id);
	}
	for (const auto& l : clip.links) g.links.push_back({ ids[l.fromNode], l.fromSocket, ids[l.toNode], l.toSocket });
	host.onPasted(g, created, clip.extras);

	selected.clear();
	syncOrder(g);
	size_t count = 0;
	for (int id : created) {
		if (!g.find(id)) continue; // el anfitrión no ha podido pegarlo
		selected.insert(id);
		bringToFront(id);
		active = id;
		++count;
	}
	if (!count) {
		message = "No se ha podido pegar nada";
		return true;
	}
	if (message.empty()) message = count == 1 ? std::string("1 nodo pegado") : std::to_string(count) + " nodos pegados";
	return true;
}

bool NodeEditor::toggleMute(NodeGraph& g, const NodeRegistry& reg) {
	bool changed = false;
	for (int id : selected) {
		Node* n = g.find(id);
		const NodeType* t = n ? reg.find(n->type) : nullptr;
		if (!n || (t && t->category == "Opciones de salida")) continue; // la Salida no se silencia
		n->muted = !n->muted;
		changed = true;
	}
	return changed;
}

bool NodeEditor::toggleCollapse(NodeGraph& g) {
	bool changed = false;
	for (int id : selected) {
		if (Node* n = g.find(id)) {
			n->collapsed = !n->collapsed;
			changed = true;
		}
	}
	return changed;
}

}
