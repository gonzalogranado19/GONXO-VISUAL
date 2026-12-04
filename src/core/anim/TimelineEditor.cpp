#include "TimelineEditor.h"
#include "AnimUi.h"
#include "core/Ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gv {

namespace {

const char* kSettingsTitle = "Ajustes de la línea de tiempo";

ImU32 rgba(float r, float g, float b, float a = 1.0f) {
	return ImGui::GetColorU32(ImVec4(r, g, b, a));
}

// Azul del cabezal, como en Blender.
ImU32 playheadColor() {
	return rgba(0.29f, 0.56f, 0.95f);
}

// "emitter.3.rate" -> "emitter.3"; "fluid.glow" -> "fluid".
std::string groupOf(const std::string& path) {
	const size_t dot = path.rfind('.');
	return dot == std::string::npos ? path : path.substr(0, dot);
}

// Paso entre los números de la regla: el más pequeño que deja sitio para el texto.
int rulerStep(double pxPerFrame, float minPx) {
	static const int steps[] = { 1, 2, 5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000, 25000, 50000, 100000 };
	for (int s : steps) {
		if (s * pxPerFrame >= minPx) return s;
	}
	return 250000;
}

void setDuration(Timeline& t, int frames) {
	const bool endAtLast = t.workEnd == t.lastFrame();
	t.duration = std::clamp(frames, 1, 1000000);
	if (endAtLast) t.workEnd = t.lastFrame(); // el área de trabajo sigue llegando hasta el final
	t.clampAll();
}

// Botones de la cabecera, como los de After Effects: |<  <|  >  |>  >|
enum Icon { First, Prev, Play, Pause, Next, Last };

bool iconButton(const char* id, Icon icon, const char* tip) {
	const float h = ImGui::GetFrameHeight();
	const bool pressed = ImGui::Button(id, ImVec2(std::floor(h * 1.3f), h));
	const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
	const ImVec2 c(std::floor((mn.x + mx.x) * 0.5f), std::floor((mn.y + mx.y) * 0.5f));
	const float s = std::floor(h * 0.25f);
	const float tw = s * 1.5f;      // ancho del triángulo
	const float w = tw + 3.0f;      // triángulo + barra
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImU32 ic = ImGui::GetColorU32(ImGuiCol_Text);
	const auto right = [&](float x) { dl->AddTriangleFilled(ImVec2(x, c.y - s), ImVec2(x + tw, c.y), ImVec2(x, c.y + s), ic); };
	const auto left = [&](float x) { dl->AddTriangleFilled(ImVec2(x + tw, c.y - s), ImVec2(x + tw, c.y + s), ImVec2(x, c.y), ic); };
	const auto bar = [&](float x) { dl->AddRectFilled(ImVec2(x, c.y - s), ImVec2(x + 2.0f, c.y + s + 1.0f), ic); };
	const float x0 = c.x - w * 0.5f;
	switch (icon) {
	case First: bar(x0); left(x0 + 3.0f); break;
	case Prev: left(x0); bar(x0 + tw + 1.0f); break;
	case Play: right(c.x - tw * 0.4f); break;
	case Pause:
		dl->AddRectFilled(ImVec2(c.x - s * 0.8f, c.y - s), ImVec2(c.x - s * 0.2f, c.y + s + 1.0f), ic);
		dl->AddRectFilled(ImVec2(c.x + s * 0.2f, c.y - s), ImVec2(c.x + s * 0.8f, c.y + s + 1.0f), ic);
		break;
	case Next: bar(x0); right(x0 + 3.0f); break;
	case Last: right(x0); bar(x0 + tw + 1.0f); break;
	}
	tooltip(tip);
	return pressed;
}

}

//--------------------------------------------------------------
void TimelineEditor::reset() {
	drag = Drag::None;
	selection.clear();
	dragSelection.clear();
	pxPerFrame = 0.0;
	scrollY = 0.0f;
	collapsed.clear();
}

std::string TimelineEditor::takeMessage() {
	std::string m;
	m.swap(message);
	return m;
}

void TimelineEditor::changeFps(Timeline& t, Animation& a, int fps, int& frame) {
	fps = std::clamp(fps, 1, 240);
	if (fps == t.fps) return;
	const double k = double(fps) / double(t.fps);
	const bool whole = t.workStart == 0 && t.workEnd == t.lastFrame();
	a.rescale(k);
	t.duration = std::max(1, int(std::lround(t.duration * k)));
	t.workStart = int(std::lround(t.workStart * k));
	t.workEnd = int(std::lround((t.workEnd + 1) * k)) - 1;
	if (whole) {
		t.workStart = 0;
		t.workEnd = t.duration - 1;
	}
	frame = int(std::lround(frame * k));
	t.fps = fps;
	t.clampAll();
	frame = std::clamp(frame, 0, t.lastFrame());
}

void TimelineEditor::fit(const Timeline& t) {
	const double span = std::max(t.duration, 10);
	pxPerFrame = std::max(double(areaX1 - areaX0), 50.0) / (span * 1.04);
	viewStart = -span * 0.02;
}

//--------------------------------------------------------------
std::vector<TimelineEditor::Row> TimelineEditor::buildRows(const Animation& a, const AnimHost& host) const {
	std::vector<Row> rows;
	if (a.tracks.empty()) return rows;
	std::vector<const Track*> sorted;
	for (const auto& t : a.tracks) sorted.push_back(&t);
	std::stable_sort(sorted.begin(), sorted.end(),
		[&](const Track* x, const Track* y) { return host.order(x->path) < host.order(y->path); });

	Row summary;
	summary.kind = RowKind::Summary;
	summary.label = "Resumen";
	for (const Track* t : sorted) summary.paths.push_back(t->path);
	rows.push_back(summary);

	std::string current;
	for (const Track* t : sorted) {
		const std::string g = groupOf(t->path);
		if (g != current) {
			current = g;
			Row gr;
			gr.kind = RowKind::Group;
			gr.group = g;
			gr.label = host.group(t->path);
			for (const Track* u : sorted) {
				if (groupOf(u->path) == g) gr.paths.push_back(u->path);
			}
			rows.push_back(gr);
		}
		if (collapsed.count(g)) continue;
		Row r;
		r.kind = RowKind::Track;
		r.group = g;
		r.path = t->path;
		r.label = host.label(t->path);
		r.paths = { t->path };
		rows.push_back(r);
	}
	return rows;
}

std::vector<TimelineEditor::KeyRef> TimelineEditor::keysAt(const Animation& a, const Row& r, int frame) const {
	std::vector<KeyRef> out;
	for (const auto& p : r.paths) {
		if (a.hasKey(p, frame)) out.push_back({ p, frame });
	}
	return out;
}

std::vector<int> TimelineEditor::rowFrames(const Animation& a, const Row& r) const {
	std::vector<int> out;
	for (const auto& p : r.paths) {
		if (const Track* t = a.track(p)) {
			for (const auto& k : t->keys) out.push_back(k.frame);
		}
	}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return out;
}

//--------------------------------------------------------------
// Arrastrar keyframes: se parte siempre de cómo estaban al empezar, así que ir y volver no pierde nada.
// Un keyframe que cae encima de otro lo sustituye, como en After Effects.
void TimelineEditor::moveSelection(Animation& a, int delta) {
	a = dragAnim;
	std::vector<std::pair<std::string, Keyframe>> moving;
	for (const auto& k : dragSelection) {
		const Track* t = dragAnim.track(k.first);
		const Keyframe* kf = t ? t->find(k.second) : nullptr;
		if (kf) moving.push_back({ k.first, *kf });
	}
	for (const auto& m : moving) {
		Track* t = a.track(m.first);
		const auto it = std::find_if(t->keys.begin(), t->keys.end(), [&](const Keyframe& k) { return k.frame == m.second.frame; });
		if (it != t->keys.end()) t->keys.erase(it);
	}
	selection.clear();
	for (const auto& m : moving) {
		Keyframe k = m.second;
		k.frame += delta;
		Track* t = a.track(m.first);
		if (Keyframe* old = t->find(k.frame)) {
			*old = k;
		} else {
			t->keys.push_back(k);
			t->sort();
		}
		selection.insert({ m.first, k.frame });
	}
}

bool TimelineEditor::setInterpolation(Animation& a, int mode) {
	if (selection.empty()) {
		message = "Selecciona keyframes en la línea de tiempo (clic, Mayús+clic o un rectángulo)";
		return false;
	}
	bool allHold = true;
	for (const auto& k : selection) {
		const Track* t = a.track(k.first);
		const Keyframe* kf = t ? t->find(k.second) : nullptr;
		if (kf && !kf->hold) allHold = false;
	}
	for (const auto& k : selection) {
		Track* t = a.track(k.first);
		Keyframe* kf = t ? t->find(k.second) : nullptr;
		if (!kf) continue;
		switch (mode) {
		case 0: kf->easeIn = kf->easeOut = kf->hold = false; break;
		case 1: kf->easeIn = kf->easeOut = true; kf->hold = false; break;
		case 2: kf->easeIn = true; break;
		case 3: kf->easeOut = true; kf->hold = false; break;
		case 4: kf->hold = !allHold; break;
		default: break;
		}
	}
	static const char* names[] = { "Lineal", "Suavizado (Easy Ease)", "Suavizado de entrada", "Suavizado de salida", "Mantener" };
	std::string what = names[std::clamp(mode, 0, 4)];
	if (mode == 4 && allHold) what = "Sin mantener";
	message = what + ": " + std::to_string(selection.size()) + (selection.size() == 1 ? " keyframe" : " keyframes");
	return true;
}

bool TimelineEditor::deleteSelection(Animation& a) {
	if (selection.empty()) return false;
	int n = 0;
	for (const auto& k : selection) n += a.removeKey(k.first, k.second) ? 1 : 0;
	selection.clear();
	message = std::to_string(n) + (n == 1 ? " keyframe borrado" : " keyframes borrados");
	return n > 0;
}

void TimelineEditor::selectAll(const Animation& a) {
	selection.clear();
	for (const auto& t : a.tracks) {
		for (const auto& k : t.keys) selection.insert({ t.path, k.frame });
	}
}

//--------------------------------------------------------------
void TimelineEditor::header(Timeline& t, Animation& a, Transport& tr, bool& changed) {
	if (iconButton("##primero", First, "Inicio del área de trabajo (Mayús+Izquierda o R)")) tr.frame = t.workStart;
	ImGui::SameLine(0.0f, 2.0f);
	if (iconButton("##anterior", Prev, "Fotograma anterior (Izquierda)")) tr.frame = std::max(tr.frame - 1, 0);
	ImGui::SameLine(0.0f, 2.0f);
	if (iconButton("##reproducir", tr.playing ? Pause : Play, tr.playing ? "Parar (Espacio)" : "Reproducir (Espacio)")) {
		tr.playing = !tr.playing;
	}
	ImGui::SameLine(0.0f, 2.0f);
	if (iconButton("##siguiente", Next, "Fotograma siguiente (Derecha)")) tr.frame = std::min(tr.frame + 1, t.lastFrame());
	ImGui::SameLine(0.0f, 2.0f);
	if (iconButton("##ultimo", Last, "Final del área de trabajo (Mayús+Derecha)")) tr.frame = t.workEnd;

	ImGui::SameLine();
	ImGui::SetNextItemWidth(std::floor(ImGui::GetFontSize() * 4.5f));
	int f = tr.frame;
	if (ImGui::DragInt("##fotograma", &f, 0.25f, 0, t.lastFrame(), "%d", ImGuiSliderFlags_AlwaysClamp)) {
		tr.frame = f;
		tr.playing = false;
	}
	tooltip("Fotograma actual. Arrástralo o haz doble clic para escribirlo.");
	ImGui::SameLine();
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("%.2f s  ·  %d fps", t.seconds(tr.frame), t.fps);
	if (tr.calculating) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Calculando...");
		tooltip("La simulación se recalcula desde el fotograma 0 hasta aquí (para que salga siempre igual).");
	}

	// A la derecha: área de trabajo y ajustes.
	const ImGuiStyle& st = ImGui::GetStyle();
	const float fieldW = std::floor(ImGui::GetFontSize() * 4.0f);
	const float rightW = ImGui::CalcTextSize("Inicio").x + ImGui::CalcTextSize("Fin").x + fieldW * 2.0f
		+ ImGui::CalcTextSize("Ajustes...").x + st.FramePadding.x * 2.0f + st.ItemSpacing.x * 5.0f;
	ImGui::SameLine();
	const float x = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - rightW;
	if (x > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(x);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Inicio");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(fieldW);
	int ws = t.workStart;
	if (ImGui::DragInt("##inicio", &ws, 0.25f, 0, t.workEnd, "%d", ImGuiSliderFlags_AlwaysClamp) && ws != t.workStart) {
		t.workStart = ws;
		changed = true;
	}
	tooltip("Primer fotograma del área de trabajo: lo que se reproduce y se exporta.\nB (con el ratón en la línea de tiempo): el fotograma actual.");
	ImGui::SameLine();
	ImGui::TextUnformatted("Fin");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(fieldW);
	int we = t.workEnd;
	if (ImGui::DragInt("##fin", &we, 0.25f, t.workStart, t.lastFrame(), "%d", ImGuiSliderFlags_AlwaysClamp) && we != t.workEnd) {
		t.workEnd = we;
		changed = true;
	}
	tooltip("Último fotograma del área de trabajo (incluido).\nN (con el ratón en la línea de tiempo): el fotograma actual.");
	ImGui::SameLine();
	if (ImGui::Button("Ajustes...")) settingsRequested = true;
	tooltip("Ajustes de la línea de tiempo: fps, duración, área de trabajo y bucle (Ctrl+K)");
}

//--------------------------------------------------------------
bool TimelineEditor::draw(Timeline& t, Animation& a, AnimHost& host, Transport& tr) {
	bool changed = false;
	t.clampAll();
	tr.frame = std::clamp(tr.frame, 0, t.lastFrame());
	header(t, a, tr, changed);

	// Lo seleccionado que ya no existe (deshacer, emisor borrado...) deja de estarlo.
	for (auto it = selection.begin(); it != selection.end();) {
		if (a.hasKey(it->first, it->second)) ++it;
		else it = selection.erase(it);
	}

	const ImVec2 bodyMin = ImGui::GetCursorScreenPos();
	const ImVec2 avail = ImGui::GetContentRegionAvail();
	if (avail.x < 60.0f || avail.y < 20.0f) return changed;
	const ImVec2 bodyMax(bodyMin.x + avail.x, bodyMin.y + avail.y);
	const float fs = ImGui::GetFontSize();
	const float nameW = std::floor(std::min(fs * 17.0f, avail.x * 0.4f));
	const float rulerH = ImGui::GetFrameHeight();
	const float workH = std::floor(fs * 0.75f);
	const float rowH = std::floor(ImGui::GetFrameHeight() + 2.0f);
	const float rowsY0 = bodyMin.y + rulerH + workH;
	const float gutter = animGutter();
	areaX0 = bodyMin.x + nameW;
	areaX1 = bodyMax.x - 8.0f;
	if (pxPerFrame <= 0.0) fit(t);

	const std::vector<Row> rows = buildRows(a, host);
	const float rowsH = bodyMax.y - rowsY0;
	scrollY = std::clamp(scrollY, 0.0f, std::max(float(rows.size()) * rowH - rowsH, 0.0f));
	const auto rowTop = [&](int i) { return rowsY0 + float(i) * rowH - scrollY; };

	// Lienzo invisible: recoge el ratón de todo el cuerpo del panel.
	ImGui::InvisibleButton("##linea_tiempo", avail,
		ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	const bool hovered = ImGui::IsItemHovered();
	const bool active = ImGui::IsItemActive();
	const bool activated = ImGui::IsItemActivated();
	const bool tipReady = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
	ImGuiIO& io = ImGui::GetIO();
	const ImVec2 m = io.MousePos;
	const bool inArea = m.x >= areaX0;
	const bool inRuler = m.y < bodyMin.y + rulerH;
	const bool inWork = !inRuler && m.y < rowsY0;
	const int rowIndex = m.y >= rowsY0 ? int(std::floor((m.y - rowsY0 + scrollY) / rowH)) : -1;
	const Row* hoverRow = rowIndex >= 0 && rowIndex < int(rows.size()) ? &rows[rowIndex] : nullptr;
	const float keyR = std::floor(rowH * 0.30f);

	// Keyframe bajo el ratón en la fila (el más cercano, con algo de margen).
	int hitFrame = -1;
	if (hoverRow && inArea) {
		float best = keyR + 3.0f;
		for (int f : rowFrames(a, *hoverRow)) {
			const float d = std::abs(frameToX(f) - m.x);
			if (d <= best) {
				best = d;
				hitFrame = f;
			}
		}
	}
	const float wx0 = frameToX(t.workStart), wx1 = frameToX(t.workEnd);
	const bool overStartHandle = hovered && inArea && inWork && std::abs(m.x - wx0) <= 6.0f;
	const bool overEndHandle = hovered && inArea && inWork && !overStartHandle && std::abs(m.x - wx1) <= 6.0f;
	if (overStartHandle || overEndHandle || drag == Drag::WorkStart || drag == Drag::WorkEnd) {
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
	}

	// Rueda: zoom en el tiempo hacia el ratón. Mayús+rueda (o sobre los nombres): subir y bajar. Ctrl+rueda: desplazar.
	if (hovered && io.MouseWheel != 0.0f) {
		if (io.KeyShift || !inArea) {
			scrollY -= io.MouseWheel * rowH * 3.0f;
		} else if (io.KeyCtrl) {
			viewStart -= io.MouseWheel * 80.0 / pxPerFrame;
		} else {
			const double f = xToFrame(m.x);
			pxPerFrame = std::clamp(pxPerFrame * std::pow(1.2, double(io.MouseWheel)), 0.01, 80.0);
			viewStart = f - (m.x - areaX0) / pxPerFrame;
		}
	}
	// Botón central: mover la vista.
	if (active && ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
		viewStart -= io.MouseDelta.x / pxPerFrame;
		scrollY -= io.MouseDelta.y;
	}

	// Clic izquierdo.
	if (activated && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		if (inArea && inRuler) {
			drag = Drag::Scrub;
			tr.playing = false;
		} else if (inArea && inWork) {
			if (overStartHandle) {
				drag = Drag::WorkStart;
			} else if (overEndHandle) {
				drag = Drag::WorkEnd;
			} else if (m.x > wx0 && m.x < wx1) {
				drag = Drag::WorkBar;
				dragX = m.x;
				workDragStart = t.workStart;
				workDragEnd = t.workEnd;
			} else {
				drag = Drag::Scrub;
				tr.playing = false;
			}
		} else if (inArea && m.y >= rowsY0) {
			const std::vector<KeyRef> keys = hoverRow && hitFrame >= 0 ? keysAt(a, *hoverRow, hitFrame) : std::vector<KeyRef>();
			if (!keys.empty()) {
				const bool allSelected = std::all_of(keys.begin(), keys.end(), [&](const KeyRef& k) { return selection.count(k) > 0; });
				if (io.KeyShift) {
					for (const auto& k : keys) {
						if (allSelected) selection.erase(k);
						else selection.insert(k);
					}
				} else if (!allSelected) {
					selection.clear();
					selection.insert(keys.begin(), keys.end());
				}
				drag = Drag::Keys;
				dragAnim = a;
				dragSelection = selection;
				dragDelta = 0;
				dragMoved = false;
				dragX = m.x;
			} else {
				if (!io.KeyShift) selection.clear();
				drag = Drag::Box;
				boxStart = m;
			}
		} else if (!inArea && hoverRow) {
			// Columna de nombres.
			if (hoverRow->kind == RowKind::Group) {
				if (!collapsed.erase(hoverRow->group)) collapsed.insert(hoverRow->group);
			} else if (hoverRow->kind == RowKind::Track && m.x < bodyMin.x + gutter) {
				// Rombo de la pista: keyframe en el fotograma actual.
				if (a.hasKey(hoverRow->path, tr.frame)) {
					a.removeKey(hoverRow->path, tr.frame);
					message = "Keyframe quitado del fotograma " + std::to_string(tr.frame);
				} else {
					NodeValue v;
					if (host.read(hoverRow->path, v)) {
						a.setKey(hoverRow->path, tr.frame, v);
						message = "Keyframe en el fotograma " + std::to_string(tr.frame);
					}
				}
				changed = true;
			} else {
				// Nombre: selecciona todos sus keyframes (Mayús: los añade).
				if (!io.KeyShift) selection.clear();
				for (int f : rowFrames(a, *hoverRow)) {
					for (const auto& k : keysAt(a, *hoverRow, f)) selection.insert(k);
				}
			}
		}
	}

	// Arrastres en curso.
	if (active && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		const int fr = std::clamp(int(std::lround(xToFrame(m.x))), 0, t.lastFrame());
		switch (drag) {
		case Drag::Scrub:
			tr.frame = fr;
			break;
		case Drag::WorkStart:
			if (std::min(fr, t.workEnd) != t.workStart) {
				t.workStart = std::min(fr, t.workEnd);
				changed = true;
			}
			break;
		case Drag::WorkEnd:
			if (std::max(fr, t.workStart) != t.workEnd) {
				t.workEnd = std::max(fr, t.workStart);
				changed = true;
			}
			break;
		case Drag::WorkBar: {
			int d = int(std::lround((m.x - dragX) / pxPerFrame));
			d = std::clamp(d, -workDragStart, t.lastFrame() - workDragEnd);
			if (workDragStart + d != t.workStart) {
				t.workStart = workDragStart + d;
				t.workEnd = workDragEnd + d;
				changed = true;
			}
			break;
		}
		case Drag::Keys:
			if (dragMoved || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
				int d = int(std::lround((m.x - dragX) / pxPerFrame));
				int minFrame = 1 << 30;
				for (const auto& k : dragSelection) minFrame = std::min(minFrame, k.second);
				if (!dragSelection.empty()) d = std::max(d, -minFrame);
				if (d != dragDelta) {
					dragDelta = d;
					moveSelection(a, d);
					changed = true;
				}
				dragMoved = true;
			}
			break;
		default:
			break;
		}
	}
	// Al soltar.
	if (drag != Drag::None && !active) {
		if (drag == Drag::Box) {
			const ImVec2 b0(std::min(boxStart.x, m.x), std::min(boxStart.y, m.y));
			const ImVec2 b1(std::max(boxStart.x, m.x), std::max(boxStart.y, m.y));
			for (int i = 0; i < int(rows.size()); ++i) {
				const float cy = rowTop(i) + rowH * 0.5f;
				if (cy < b0.y || cy > b1.y) continue;
				for (int f : rowFrames(a, rows[i])) {
					const float x = frameToX(f);
					if (x < b0.x || x > b1.x) continue;
					for (const auto& k : keysAt(a, rows[i], f)) selection.insert(k);
				}
			}
		} else if (drag == Drag::Keys && dragMoved && dragDelta != 0) {
			message = "Keyframes movidos " + std::to_string(dragDelta) + " fotogramas";
		}
		drag = Drag::None;
	}

	// Clic derecho sobre las filas: menú de interpolación.
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && inArea && m.y >= rowsY0) {
		if (hoverRow && hitFrame >= 0) {
			const std::vector<KeyRef> keys = keysAt(a, *hoverRow, hitFrame);
			const bool allSelected = std::all_of(keys.begin(), keys.end(), [&](const KeyRef& k) { return selection.count(k) > 0; });
			if (!allSelected) {
				selection.clear();
				selection.insert(keys.begin(), keys.end());
			}
		}
		ImGui::OpenPopup("menu_keyframes");
	}
	if (ImGui::BeginPopup("menu_keyframes")) {
		const bool any = !selection.empty();
		if (any) ImGui::TextDisabled("%d %s", int(selection.size()), selection.size() == 1 ? "keyframe" : "keyframes");
		else ImGui::TextDisabled("Ningún keyframe seleccionado");
		ImGui::Separator();
		if (ImGui::MenuItem("Lineal", nullptr, false, any)) changed |= setInterpolation(a, 0);
		if (ImGui::MenuItem("Suavizado (Easy Ease)", "F9", false, any)) changed |= setInterpolation(a, 1);
		if (ImGui::MenuItem("Suavizado de entrada", "Mayús+F9", false, any)) changed |= setInterpolation(a, 2);
		if (ImGui::MenuItem("Suavizado de salida", "Ctrl+Mayús+F9", false, any)) changed |= setInterpolation(a, 3);
		if (ImGui::MenuItem("Mantener (Hold)", "Ctrl+Alt+H", false, any)) changed |= setInterpolation(a, 4);
		ImGui::Separator();
		if (ImGui::MenuItem("Borrar", "X", false, any)) changed |= deleteSelection(a);
		if (ImGui::MenuItem("Seleccionar todo", "A")) selectAll(a);
		ImGui::EndPopup();
	}

	// Atajos con el ratón sobre la línea de tiempo.
	if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && !io.WantTextInput && drag == Drag::None) {
		if (ImGui::IsKeyChordPressed(ImGuiKey_X) || ImGui::IsKeyChordPressed(ImGuiKey_Delete)) {
			changed |= deleteSelection(a);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_F9)) {
			changed |= setInterpolation(a, 1);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_F9)) {
			changed |= setInterpolation(a, 2);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F9)) {
			changed |= setInterpolation(a, 3);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Alt | ImGuiKey_H)) {
			changed |= setInterpolation(a, 4);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_A)) {
			selectAll(a);
		} else if (ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_A)) {
			selection.clear();
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_B)) {
			t.workStart = tr.frame;
			t.workEnd = std::max(t.workEnd, tr.frame);
			changed = true;
			message = "Inicio del área de trabajo: fotograma " + std::to_string(tr.frame);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_N)) {
			t.workEnd = tr.frame;
			t.workStart = std::min(t.workStart, tr.frame);
			changed = true;
			message = "Fin del área de trabajo: fotograma " + std::to_string(tr.frame);
		} else if (ImGui::IsKeyChordPressed(ImGuiKey_Home)) {
			fit(t);
		}
	}

	// Al reproducir, la vista sigue al cabezal (pasa de página como After Effects).
	if (tr.playing && drag == Drag::None) {
		const float px = frameToX(tr.frame);
		if (px > areaX1 || px < areaX0) viewStart = tr.frame - (areaX1 - areaX0) * 0.05 / pxPerFrame;
	}

	//------------------------------------------------------------ dibujo
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->PushClipRect(bodyMin, bodyMax, true);

	// Fondo del tiempo: más oscuro fuera de la duración y un poco fuera del área de trabajo.
	dl->AddRectFilled(ImVec2(areaX0, bodyMin.y), bodyMax, rgba(0.115f, 0.115f, 0.125f));
	const float x0 = frameToX(0), xLast = frameToX(t.lastFrame());
	if (x0 > areaX0) dl->AddRectFilled(ImVec2(areaX0, rowsY0), ImVec2(x0, bodyMax.y), rgba(0.0f, 0.0f, 0.0f, 0.35f));
	if (xLast < bodyMax.x) dl->AddRectFilled(ImVec2(std::max(xLast, areaX0), rowsY0), bodyMax, rgba(0.0f, 0.0f, 0.0f, 0.35f));
	if (wx0 > x0) dl->AddRectFilled(ImVec2(std::max(x0, areaX0), rowsY0), ImVec2(std::max(wx0, areaX0), bodyMax.y), rgba(0.0f, 0.0f, 0.0f, 0.2f));
	if (wx1 < xLast) dl->AddRectFilled(ImVec2(std::max(wx1, areaX0), rowsY0), ImVec2(std::max(xLast, areaX0), bodyMax.y), rgba(0.0f, 0.0f, 0.0f, 0.2f));

	// Regla con los números de fotograma.
	dl->AddRectFilled(ImVec2(areaX0, bodyMin.y), ImVec2(bodyMax.x, bodyMin.y + rulerH), rgba(0.17f, 0.17f, 0.19f));
	const int step = rulerStep(pxPerFrame, fs * 3.5f);
	const int minor = step >= 5 ? step / 5 : (step >= 2 ? 1 : 0);
	const ImU32 tickCol = rgba(0.55f, 0.55f, 0.58f);
	if (minor > 0 && minor * pxPerFrame >= 5.0) {
		const int first = int(std::floor(xToFrame(areaX0) / minor)) * minor;
		for (int f = std::max(first, 0); frameToX(f) <= bodyMax.x; f += minor) {
			const float x = frameToX(f);
			if (x < areaX0) continue;
			dl->AddLine(ImVec2(x, bodyMin.y + rulerH * 0.75f), ImVec2(x, bodyMin.y + rulerH), tickCol);
		}
	}
	{
		const int first = int(std::floor(xToFrame(areaX0) / step)) * step;
		for (int f = std::max(first, 0); frameToX(f) <= bodyMax.x; f += step) {
			const float x = std::floor(frameToX(f));
			if (x < areaX0 - 1.0f) continue;
			dl->AddLine(ImVec2(x, bodyMin.y + rulerH * 0.45f), ImVec2(x, bodyMin.y + rulerH), tickCol);
			dl->AddLine(ImVec2(x, rowsY0), ImVec2(x, bodyMax.y), rgba(1.0f, 1.0f, 1.0f, 0.045f));
			char buf[16];
			std::snprintf(buf, sizeof(buf), "%d", f);
			dl->AddText(ImVec2(x + 3.0f, bodyMin.y + 1.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled), buf);
		}
	}

	// Barra del área de trabajo con sus asas.
	{
		const float y0 = bodyMin.y + rulerH + 2.0f, y1 = rowsY0 - 2.0f;
		dl->AddRectFilled(ImVec2(areaX0, y0 - 2.0f), ImVec2(bodyMax.x, y1 + 2.0f), rgba(0.14f, 0.14f, 0.16f));
		dl->AddRectFilled(ImVec2(wx0, y0), ImVec2(std::max(wx1, wx0 + 2.0f), y1), rgba(0.38f, 0.42f, 0.52f), 2.0f);
		const ImU32 handle = rgba(0.78f, 0.82f, 0.92f), handleHot = rgba(1.0f, 1.0f, 1.0f);
		dl->AddRectFilled(ImVec2(wx0 - 2.0f, y0 - 1.0f), ImVec2(wx0 + 3.0f, y1 + 1.0f),
			overStartHandle || drag == Drag::WorkStart ? handleHot : handle, 1.5f);
		dl->AddRectFilled(ImVec2(wx1 - 3.0f, y0 - 1.0f), ImVec2(wx1 + 2.0f, y1 + 1.0f),
			overEndHandle || drag == Drag::WorkEnd ? handleHot : handle, 1.5f);
	}

	// Filas con los keyframes.
	dl->PushClipRect(ImVec2(bodyMin.x, rowsY0), bodyMax, true);
	const ImU32 outline = rgba(0.0f, 0.0f, 0.0f, 0.85f);
	for (int i = 0; i < int(rows.size()); ++i) {
		const Row& r = rows[i];
		const float y0 = rowTop(i), y1 = y0 + rowH;
		if (y1 < rowsY0 || y0 > bodyMax.y) continue;
		if (r.kind == RowKind::Summary) dl->AddRectFilled(ImVec2(areaX0, y0), ImVec2(bodyMax.x, y1), rgba(0.2f, 0.2f, 0.24f, 0.8f));
		else if (r.kind == RowKind::Group) dl->AddRectFilled(ImVec2(areaX0, y0), ImVec2(bodyMax.x, y1), rgba(0.17f, 0.18f, 0.21f, 0.8f));
		else if (i % 2) dl->AddRectFilled(ImVec2(areaX0, y0), ImVec2(bodyMax.x, y1), rgba(1.0f, 1.0f, 1.0f, 0.025f));
		const float cy = std::floor(y0 + rowH * 0.5f);
		const float rr = r.kind == RowKind::Track ? keyR : std::floor(keyR * 0.85f);
		for (int f : rowFrames(a, r)) {
			const float x = std::floor(frameToX(f)) + 0.5f;
			if (x < areaX0 - rr || x > bodyMax.x + rr) continue;
			const std::vector<KeyRef> keys = keysAt(a, r, f);
			const bool sel = !keys.empty()
				&& std::all_of(keys.begin(), keys.end(), [&](const KeyRef& k) { return selection.count(k) > 0; });
			bool easeIn = false, easeOut = false, hold = false;
			if (r.kind == RowKind::Track) {
				if (const Keyframe* kf = a.track(r.path)->find(f)) {
					easeIn = kf->easeIn;
					easeOut = kf->easeOut;
					hold = kf->hold;
				}
			}
			const ImU32 fill = sel ? rgba(1.0f, 0.68f, 0.22f)
			                       : r.kind == RowKind::Track ? rgba(0.88f, 0.88f, 0.88f) : rgba(0.62f, 0.62f, 0.68f);
			drawKeyShape(dl, ImVec2(x, cy), rr, easeIn, easeOut, hold, fill, outline);
		}
	}
	dl->PopClipRect();

	if (rows.empty()) {
		const char* hint = "Sin animación todavía.\n"
			"En Propiedades, haz clic en el rombo que hay a la izquierda de un parámetro (o pulsa I con el ratón encima):\n"
			"se crea un keyframe en este fotograma. Ve a otro fotograma, cambia el valor y se crea otro.";
		// Ajustado al ancho de la zona de keyframes, para que se lea entero aunque el panel sea estrecho.
		const float wrap = std::max(bodyMax.x - areaX0 - 16.0f, fs * 6.0f);
		const ImVec2 ts = ImGui::CalcTextSize(hint, nullptr, false, wrap);
		const float cx = areaX0 + (bodyMax.x - areaX0 - ts.x) * 0.5f;
		dl->PushClipRect(ImVec2(areaX0, rowsY0), bodyMax, true);
		dl->AddText(ImGui::GetFont(), fs, ImVec2(std::max(cx, areaX0 + 8.0f), rowsY0 + std::max((rowsH - ts.y) * 0.4f, 6.0f)),
			ImGui::GetColorU32(ImGuiCol_TextDisabled), hint, nullptr, wrap);
		dl->PopClipRect();
	}

	// Rectángulo de selección.
	if (drag == Drag::Box) {
		dl->AddRectFilled(boxStart, m, rgba(1.0f, 1.0f, 1.0f, 0.07f));
		dl->AddRect(boxStart, m, rgba(1.0f, 1.0f, 1.0f, 0.5f));
	}

	// Columna de nombres (encima de los keyframes que se salen por la izquierda).
	dl->AddRectFilled(bodyMin, ImVec2(areaX0, bodyMax.y), rgba(0.135f, 0.135f, 0.145f));
	dl->AddLine(ImVec2(areaX0, bodyMin.y), ImVec2(areaX0, bodyMax.y), rgba(0.0f, 0.0f, 0.0f, 0.6f));
	{
		// La pista «(rueda: zoom)» solo si cabe; nunca se mete en la regla.
		const char* longTitle = "Parámetros animados  (rueda: zoom)";
		const char* title = !rows.empty() && ImGui::CalcTextSize(longTitle).x + 12.0f <= areaX0 - bodyMin.x
			? longTitle : "Parámetros animados";
		dl->PushClipRect(bodyMin, ImVec2(areaX0 - 4.0f, bodyMin.y + rulerH), true);
		dl->AddText(ImVec2(bodyMin.x + 6.0f, bodyMin.y + (rulerH - fs) * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled), title);
		dl->PopClipRect();
	}
	dl->PushClipRect(ImVec2(bodyMin.x, rowsY0), ImVec2(areaX0, bodyMax.y), true);
	const ImU32 text = ImGui::GetColorU32(ImGuiCol_Text), dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
	for (int i = 0; i < int(rows.size()); ++i) {
		const Row& r = rows[i];
		const float y0 = rowTop(i), y1 = y0 + rowH;
		if (y1 < rowsY0 || y0 > bodyMax.y) continue;
		const float ty = std::floor(y0 + (rowH - fs) * 0.5f);
		const float cy = std::floor(y0 + rowH * 0.5f);
		const bool rowHot = hoverRow == &r && !inArea && drag == Drag::None;
		if (r.kind == RowKind::Summary) {
			dl->AddRectFilled(ImVec2(bodyMin.x, y0), ImVec2(areaX0, y1), rgba(0.2f, 0.2f, 0.24f));
			dl->AddText(ImVec2(bodyMin.x + 6.0f, ty), text, r.label.c_str());
		} else if (r.kind == RowKind::Group) {
			dl->AddRectFilled(ImVec2(bodyMin.x, y0), ImVec2(areaX0, y1), rowHot ? rgba(0.22f, 0.23f, 0.27f) : rgba(0.17f, 0.18f, 0.21f));
			const bool open = !collapsed.count(r.group);
			const float s = std::floor(fs * 0.28f);
			const ImVec2 c(bodyMin.x + 6.0f + s, cy);
			if (open) dl->AddTriangleFilled(ImVec2(c.x - s, c.y - s * 0.6f), ImVec2(c.x + s, c.y - s * 0.6f), ImVec2(c.x, c.y + s * 0.8f), text);
			else dl->AddTriangleFilled(ImVec2(c.x - s * 0.6f, c.y - s), ImVec2(c.x + s * 0.8f, c.y), ImVec2(c.x - s * 0.6f, c.y + s), text);
			dl->AddText(ImVec2(bodyMin.x + 10.0f + s * 2.0f, ty), text, r.label.c_str());
		} else {
			if (rowHot) dl->AddRectFilled(ImVec2(bodyMin.x, y0), ImVec2(areaX0, y1), rgba(1.0f, 1.0f, 1.0f, 0.05f));
			// Rombo: keyframe en el fotograma actual.
			const bool keyed = a.hasKey(r.path, tr.frame);
			const bool diamondHot = rowHot && m.x < bodyMin.x + gutter;
			const ImVec2 c(std::floor(bodyMin.x + gutter * 0.5f + 2.0f), cy);
			const float dr = std::floor(fs * 0.36f);
			if (keyed) {
				drawKeyShape(dl, c, dr, false, false, false, diamondHot ? rgba(1.0f, 0.93f, 0.5f) : rgba(0.95f, 0.82f, 0.28f), outline);
			} else {
				dl->PathLineTo(ImVec2(c.x, c.y - dr + 0.5f));
				dl->PathLineTo(ImVec2(c.x + dr - 0.5f, c.y));
				dl->PathLineTo(ImVec2(c.x, c.y + dr - 0.5f));
				dl->PathLineTo(ImVec2(c.x - dr + 0.5f, c.y));
				dl->PathStroke(diamondHot ? rgba(0.75f, 1.0f, 0.65f) : rgba(0.5f, 0.82f, 0.42f), ImDrawFlags_Closed, 1.5f);
			}
			// Valor en este fotograma, a la derecha.
			NodeValue v;
			float valueX = areaX0 - 6.0f;
			if (host.read(r.path, v)) {
				if (host.isColor(r.path)) {
					const float sw = std::floor(fs * 1.4f);
					valueX -= sw;
					dl->AddRectFilled(ImVec2(valueX, y0 + 4.0f), ImVec2(valueX + sw, y1 - 4.0f),
						ImGui::GetColorU32(ImVec4(v.x, v.y, v.z, 1.0f)), 2.0f);
				} else {
					char buf[32];
					std::snprintf(buf, sizeof(buf), host.format(r.path).c_str(), v.x);
					valueX -= ImGui::CalcTextSize(buf).x;
					dl->AddText(ImVec2(valueX, ty), dim, buf);
				}
			}
			const float lx = bodyMin.x + gutter + 6.0f;
			dl->PushClipRect(ImVec2(lx, y0), ImVec2(std::max(valueX - 6.0f, lx), y1), true);
			dl->AddText(ImVec2(lx, ty), text, r.label.c_str());
			dl->PopClipRect();
		}
	}
	dl->PopClipRect();

	// Cabezal azul con el número del fotograma, como en Blender.
	{
		const float px = std::floor(frameToX(tr.frame)) + 0.5f;
		if (px >= areaX0 - 1.0f && px <= bodyMax.x + 1.0f) {
			dl->PushClipRect(ImVec2(areaX0, bodyMin.y), bodyMax, true);
			dl->AddLine(ImVec2(px, bodyMin.y), ImVec2(px, bodyMax.y), playheadColor(), 2.0f);
			char buf[16];
			std::snprintf(buf, sizeof(buf), "%d", tr.frame);
			const ImVec2 ts = ImGui::CalcTextSize(buf);
			const ImVec2 b0(std::floor(px - ts.x * 0.5f - 5.0f), bodyMin.y + 1.0f);
			const ImVec2 b1(std::floor(px + ts.x * 0.5f + 5.0f), bodyMin.y + rulerH - 1.0f);
			dl->AddRectFilled(b0, b1, playheadColor(), 3.0f);
			dl->AddText(ImVec2(b0.x + 5.0f, std::floor(b0.y + (b1.y - b0.y - ts.y) * 0.5f)), IM_COL32_WHITE, buf);
			dl->PopClipRect();
		}
	}
	dl->PopClipRect();

	// Ayudas al pasar el ratón.
	if (tipReady && drag == Drag::None) {
		if (!inArea && hoverRow && hoverRow->kind == RowKind::Track) {
			ImGui::SetTooltip("%s / %s\n%s", host.group(hoverRow->path).c_str(), hoverRow->label.c_str(),
				m.x < bodyMin.x + gutter ? "Clic: añade o quita el keyframe en este fotograma"
				                         : "Clic: selecciona sus keyframes (Mayús: añade)");
		} else if (!inArea && hoverRow && hoverRow->kind == RowKind::Group) {
			ImGui::SetTooltip("Clic: plegar o desplegar");
		} else if (inArea && inRuler) {
			ImGui::SetTooltip("Arrastra para mover el cabezal");
		} else if (inArea && inWork) {
			ImGui::SetTooltip("Área de trabajo: lo que se reproduce y se exporta.\nArrastra los extremos o la barra (B / N: inicio / fin en el fotograma actual)");
		} else if (inArea && hoverRow && hitFrame >= 0) {
			ImGui::SetTooltip("Fotograma %d\nArrastra para moverlo · Mayús+clic: añadir a la selección\n"
				"F9 suavizado · Ctrl+Alt+H mantener · X borrar · clic derecho: menú", hitFrame);
		}
	}
	return changed;
}

//--------------------------------------------------------------
bool TimelineEditor::settingsPopup(Timeline& t, Animation& a, Transport& tr) {
	bool changed = false;
	if (settingsRequested) {
		ImGui::OpenPopup(kSettingsTitle);
		settingsRequested = false;
	}
	if (!ImGui::BeginPopupModal(kSettingsTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return false;
	ImGui::PushItemWidth(std::floor(ImGui::GetFontSize() * 9.0f));

	const std::string current = std::to_string(t.fps);
	if (ImGui::BeginCombo("Fotogramas por segundo", current.c_str())) {
		for (int fps : timelineFpsPresets()) {
			if (ImGui::Selectable(std::to_string(fps).c_str(), fps == t.fps) && fps != t.fps) {
				changeFps(t, a, fps, tr.frame);
				changed = true;
				message = "Línea de tiempo a " + std::to_string(fps) + " fps (los keyframes conservan sus segundos)";
			}
		}
		ImGui::EndCombo();
	}
	help("Fotogramas de cada segundo de vídeo (25 en Europa, 30 o 60 en pantallas que lo pidan).\n"
		"Al cambiarlos, los keyframes, la duración y el área de trabajo conservan sus segundos.");

	int dur = t.duration;
	if (ImGui::InputInt("Duración (fotogramas)", &dur, 1, std::max(t.fps, 1)) && dur != t.duration) {
		setDuration(t, dur);
		changed = true;
	}
	float secs = float(t.duration) / float(std::max(t.fps, 1));
	if (ImGui::InputFloat("Duración (segundos)", &secs, 1.0f, 10.0f, "%.2f")) {
		const int frames = std::max(1, int(std::lround(secs * t.fps)));
		if (frames != t.duration) {
			setDuration(t, frames);
			changed = true;
		}
	}
	help("Los fotogramas van del 0 al último (duración - 1).");

	ImGui::SeparatorText("Área de trabajo");
	int ws = t.workStart, we = t.workEnd;
	if (ImGui::InputInt("Inicio", &ws) && ws != t.workStart) {
		t.workStart = std::clamp(ws, 0, t.workEnd);
		changed = true;
	}
	help("Primer fotograma que se reproduce y se exporta. B, con el ratón en la línea de tiempo: el fotograma actual.");
	if (ImGui::InputInt("Fin", &we) && we != t.workEnd) {
		t.workEnd = std::clamp(we, t.workStart, t.lastFrame());
		changed = true;
	}
	help("Último fotograma (incluido). N, con el ratón en la línea de tiempo: el fotograma actual.");
	const int n = t.workEnd - t.workStart + 1;
	ImGui::TextDisabled("%d fotogramas  ·  %.2f s", n, n / float(std::max(t.fps, 1)));
	if (ImGui::Button("Toda la duración")) {
		t.workStart = 0;
		t.workEnd = t.lastFrame();
		changed = true;
	}

	ImGui::Spacing();
	changed |= ImGui::Checkbox("Bucle", &t.loop);
	help("Al llegar al final del área de trabajo, vuelve al principio. Sin bucle, se para en el último fotograma.");
	ImGui::PopItemWidth();

	ImGui::Spacing();
	ImGui::Separator();
	if (ImGui::Button("Cerrar", ImVec2(std::floor(ImGui::GetFontSize() * 8.0f), 0.0f))
		|| (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive())) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	t.clampAll();
	tr.frame = std::clamp(tr.frame, 0, t.lastFrame());
	return changed;
}

}
