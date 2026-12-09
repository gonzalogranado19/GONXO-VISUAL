#include "PenPath.h"
#include "core/nodes/CoreNodes.h"
#include "modules/fluid/EmitterEditor.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

constexpr int kFloatsPerPoint = 7; // x, y, asa de entrada (x, y), asa de salida (x, y), esquina
constexpr float kDataVersion = 1.0f;

glm::vec2 bezier(const glm::vec2& p0, const glm::vec2& p1, const glm::vec2& p2, const glm::vec2& p3, float t) {
	const float r = 1.0f - t;
	return p0 * (r * r * r) + p1 * (3.0f * r * r * t) + p2 * (3.0f * r * t * t) + p3 * (t * t * t);
}

glm::vec2 bezierDerivative(const glm::vec2& p0, const glm::vec2& p1, const glm::vec2& p2, const glm::vec2& p3, float t) {
	const float r = 1.0f - t;
	return (p1 - p0) * (3.0f * r * r) + (p2 - p1) * (6.0f * r * t) + (p3 - p2) * (3.0f * t * t);
}

float wrap360(float a) {
	a = std::fmod(a, 360.0f);
	return a < 0.0f ? a + 360.0f : a;
}

OptionDef checkbox(const std::string& key, const std::string& label, bool def, const std::string& help) {
	OptionDef o;
	o.key = key;
	o.label = label;
	o.def = def ? 1 : 0;
	o.help = help;
	return o;
}

// Distancia en pantalla de un punto a un segmento, y en qué parte del segmento cae (0..1).
float segmentDistance(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b, float& along) {
	const glm::vec2 ab = b - a;
	const float len2 = glm::dot(ab, ab);
	along = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
	return glm::length(p - (a + ab * along));
}

// En coordenadas de la imagen con su forma de verdad (x por el aspecto), para medir y girar.
glm::vec2 toMetric(const glm::vec2& v, float aspect) {
	return { v.x * aspect, v.y };
}
glm::vec2 fromMetric(const glm::vec2& v, float aspect) {
	return { v.x / std::max(aspect, 0.01f), v.y };
}

}

//--------------------------------------------------------------
int PenPath::segments() const {
	const int n = int(points.size());
	if (n < 2) return 0;
	return closed ? n : n - 1;
}

glm::vec2 PenPath::point(int segment, float t) const {
	const int n = int(points.size());
	const PenPoint& a = points[segment % n];
	const PenPoint& b = points[(segment + 1) % n];
	return bezier(a.p, a.p + a.out, b.p + b.in, b.p, t);
}

glm::vec2 PenPath::derivative(int segment, float t) const {
	const int n = int(points.size());
	const PenPoint& a = points[segment % n];
	const PenPoint& b = points[(segment + 1) % n];
	return bezierDerivative(a.p, a.p + a.out, b.p + b.in, b.p, t);
}

void PenPath::split(int segment, float t) {
	const int n = int(points.size());
	if (segment < 0 || segment >= segments()) return;
	PenPoint& a = points[segment];
	PenPoint& b = points[(segment + 1) % n];
	const glm::vec2 p0 = a.p, p1 = a.p + a.out, p2 = b.p + b.in, p3 = b.p;
	// De Casteljau: la misma curva partida en dos.
	const glm::vec2 p01 = glm::mix(p0, p1, t), p12 = glm::mix(p1, p2, t), p23 = glm::mix(p2, p3, t);
	const glm::vec2 p012 = glm::mix(p01, p12, t), p123 = glm::mix(p12, p23, t);
	const glm::vec2 m = glm::mix(p012, p123, t);
	a.out = p01 - p0;
	b.in = p23 - p3;
	PenPoint q;
	q.p = m;
	q.in = p012 - m;
	q.out = p123 - m;
	q.corner = false;
	points.insert(points.begin() + segment + 1, q);
}

void PenPath::autoHandles(int index) {
	const int n = int(points.size());
	if (index < 0 || index >= n) return;
	PenPoint& q = points[index];
	const bool hasPrev = index > 0 || (closed && n > 2);
	const bool hasNext = index + 1 < n || (closed && n > 2);
	const glm::vec2 prev = hasPrev ? points[(index + n - 1) % n].p : q.p;
	const glm::vec2 next = hasNext ? points[(index + 1) % n].p : q.p;
	if (hasPrev && hasNext) {
		q.out = (next - prev) / 6.0f; // como una curva Catmull-Rom: pasa suave por el punto
		q.in = -q.out;
	} else if (hasNext) {
		q.out = (next - q.p) / 3.0f;
		q.in = -q.out;
	} else if (hasPrev) {
		q.in = (prev - q.p) / 3.0f;
		q.out = -q.in;
	} else {
		q.in = q.out = glm::vec2(0.0f);
	}
	q.corner = false;
}

PenPath readPenPath(const Node& n) {
	PenPath path;
	path.closed = n.option("closed", 0) != 0;
	const auto& d = n.data;
	if (d.size() < 2 || d[0] != kDataVersion) return path;
	if (std::isfinite(d[1]) && d[1] > 0.01f) path.aspect = d[1];
	for (size_t i = 2; i + kFloatsPerPoint <= d.size(); i += kFloatsPerPoint) {
		PenPoint q;
		q.p = { d[i], d[i + 1] };
		q.in = { d[i + 2], d[i + 3] };
		q.out = { d[i + 4], d[i + 5] };
		q.corner = d[i + 6] != 0.0f;
		const bool ok = std::isfinite(q.p.x) && std::isfinite(q.p.y) && std::isfinite(q.in.x) && std::isfinite(q.in.y)
			&& std::isfinite(q.out.x) && std::isfinite(q.out.y);
		if (ok) path.points.push_back(q);
	}
	if (path.points.size() < 3) path.closed = false;
	return path;
}

void writePenPath(Node& n, const PenPath& path) {
	n.data.clear();
	n.data.reserve(2 + path.points.size() * kFloatsPerPoint);
	n.data.push_back(kDataVersion);
	n.data.push_back(path.aspect);
	for (const auto& q : path.points) {
		n.data.insert(n.data.end(), { q.p.x, q.p.y, q.in.x, q.in.y, q.out.x, q.out.y, q.corner ? 1.0f : 0.0f });
	}
	n.options["closed"] = path.closed && path.points.size() >= 3 ? 1 : 0;
}

PenSample samplePenPath(const PenPath& path, float progress, bool uniform) {
	PenSample s;
	if (path.points.empty()) return s;
	s.valid = true;
	const int segs = path.segments();
	if (segs == 0) {
		s.pos = path.points.front().p;
		return s;
	}
	if (!std::isfinite(progress)) progress = 0.0f;
	progress = path.closed ? progress - std::floor(progress) : std::clamp(progress, 0.0f, 1.0f);
	const float aspect = path.aspect;

	int seg = 0;
	float t = 0.0f;
	bool found = false;
	if (uniform) {
		// Largo de cada trocito (32 por tramo), medido con la forma de verdad de la imagen.
		constexpr int kSteps = 32;
		std::vector<float> acc;
		acc.reserve(size_t(segs) * kSteps + 1);
		acc.push_back(0.0f);
		for (int i = 0; i < segs; ++i) {
			glm::vec2 prev = path.point(i, 0.0f);
			for (int j = 1; j <= kSteps; ++j) {
				const glm::vec2 q = path.point(i, float(j) / kSteps);
				acc.push_back(acc.back() + glm::length(toMetric(q - prev, aspect)));
				prev = q;
			}
		}
		const float total = acc.back();
		if (total > 1e-6f) {
			const float target = progress * total;
			const auto it = std::upper_bound(acc.begin(), acc.end(), target);
			const int k = std::clamp(int(it - acc.begin()) - 1, 0, segs * kSteps - 1);
			const float len = acc[k + 1] - acc[k];
			const float f = len > 0.0f ? std::clamp((target - acc[k]) / len, 0.0f, 1.0f) : 0.0f;
			seg = k / kSteps;
			t = (float(k % kSteps) + f) / kSteps;
			found = true;
		}
	}
	if (!found) {
		const float u = progress * float(segs);
		seg = std::clamp(int(std::floor(u)), 0, segs - 1);
		t = std::clamp(u - float(seg), 0.0f, 1.0f);
	}
	s.pos = path.point(seg, t);
	glm::vec2 d = toMetric(path.derivative(seg, t), aspect);
	if (glm::length(d) < 1e-6f) d = toMetric(path.point(seg, std::min(t + 0.02f, 1.0f)) - path.point(seg, std::max(t - 0.02f, 0.0f)), aspect);
	if (glm::length(d) > 1e-7f) s.angle = wrap360(glm::degrees(std::atan2(d.y, d.x)));
	return s;
}

std::vector<glm::vec2> penPathPolyline(const PenPath& path, int perSegment) {
	std::vector<glm::vec2> out;
	const int segs = path.segments();
	if (segs == 0) return out;
	perSegment = std::max(perSegment, 2);
	for (int i = 0; i < segs; ++i) {
		for (int j = 0; j < perSegment; ++j) out.push_back(path.point(i, float(j) / perSegment));
	}
	out.push_back(path.point(segs - 1, 1.0f));
	return out;
}

//--------------------------------------------------------------
std::vector<NodeType> animationNodeTypes() {
	std::vector<NodeType> list;
	NodeType t;
	t.key = "penPath";
	t.label = "Recorrido pluma";
	t.category = "Animación";
	t.width = 175.0f;
	t.addable = false; // lo añade la entrada del host: sale con dos keyframes de Progreso
	t.help = "Un trazo que dibujas en el visor y un punto que lo recorre, como la Pluma y el trazado de movimiento de "
		"After Effects. Conecta Posición X y Posición Y a las de un Emisor (y Dirección a su Dirección, para que apunte "
		"hacia donde va). Con el nodo seleccionado, clic en el visor añade puntos; arrastrando, curvas.";
	t.inputs = { numberSocket("progress", "Progreso", 0.0f, 0.0f, 100.0f, "%.1f %%",
		"Por dónde va: 0 % al principio del trazo y 100 % al final. Sale con dos keyframes (0 % al principio del área de "
		"trabajo y 100 % al final): muévelos en la línea de tiempo o cambia su curva en el Editor de gráficas para que "
		"acelere o frene. Con «Cerrado», un Oscilador en Sierra lo hace dar vueltas sin parar.") };
	t.options = {
		checkbox("closed", "Cerrado", false,
			"Une el último punto con el primero (también: clic en el primer punto en el visor). Pasado el 100 % vuelve a "
			"empezar."),
		checkbox("uniform", "Velocidad constante", true,
			"Activada: recorre todo el trazo a la misma velocidad. Desactivada: tarda lo mismo en cada tramo entre dos "
			"puntos (más deprisa en los tramos largos)."),
	};
	SocketDef x = outputSocket("x", "Posición X", SocketKind::Float);
	x.help = "De izquierda (0) a derecha (1): conéctala a la Posición X de un Emisor.";
	SocketDef y = outputSocket("y", "Posición Y", SocketKind::Float);
	y.help = "De abajo (0) a arriba (1): conéctala a la Posición Y de un Emisor.";
	SocketDef a = outputSocket("angle", "Dirección", SocketKind::Float);
	a.help = "Hacia dónde va, en grados (0° derecha, 90° arriba): conéctala a la Dirección de un Emisor para que suelte el "
		"líquido hacia delante. Para que lo suelte hacia atrás, pásala por un Matemáticas (+180).";
	a.format = "%.0f°";
	t.outputs = { x, y, a };
	t.eval = [](const EvalContext&, const Node& n, const std::vector<NodeValue>& in, std::vector<NodeValue>& out) {
		const PenSample s = samplePenPath(readPenPath(n), in[0].x / 100.0f, n.option("uniform", 1) != 0);
		out[0] = NodeValue(s.pos.x);
		out[1] = NodeValue(s.pos.y);
		out[2] = NodeValue(s.angle);
	};
	list.push_back(t);
	return list;
}

//--------------------------------------------------------------
namespace {

// Dónde se ve cada parte del trazo en la pantalla.
struct ScreenPath {
	std::vector<glm::vec2> p, in, out;
	std::vector<char> seen, seenIn, seenOut;
};

ScreenPath toScreen(const PenPath& path, const ViewMap& map) {
	ScreenPath s;
	const size_t n = path.points.size();
	s.p.resize(n);
	s.in.resize(n);
	s.out.resize(n);
	s.seen.assign(n, 0);
	s.seenIn.assign(n, 0);
	s.seenOut.assign(n, 0);
	for (size_t i = 0; i < n; ++i) {
		const PenPoint& q = path.points[i];
		s.seen[i] = map.toScreen(q.p, s.p[i]) ? 1 : 0;
		s.seenIn[i] = map.toScreen(q.p + q.in, s.in[i]) ? 1 : 0;
		s.seenOut[i] = map.toScreen(q.p + q.out, s.out[i]) ? 1 : 0;
	}
	return s;
}

bool hasHandle(const glm::vec2& h) {
	return glm::length(h) > 1e-6f;
}

}

bool PenPathEditor::update(Node& n, const ViewMap& map, float aspect, const ImVec2& imageMin, const ImVec2& imageSize,
	bool hovered) {
	if (n.id != node) {
		node = n.id;
		selected = -1;
		drag = Drag::None;
	}
	PenPath path = readPenPath(n);
	const int count = int(path.points.size());
	if (selected >= count) selected = count - 1;
	bool changed = false;

	ImGuiIO& io = ImGui::GetIO();
	const glm::vec2 mouse(io.MousePos.x, io.MousePos.y);
	glm::vec2 mouseFlat(0.0f);
	// Sin ratón sobre la ventana no hay posición (los puntos no se mueven a un sitio no válido).
	const bool mouseIn = ImGui::IsMousePosValid() && map.toFlat(mouse, mouseFlat);

	// Lienzo invisible sobre la imagen: se queda con los clics (antes que los emisores).
	ImGui::SetCursorScreenPos(imageMin);
	ImGui::InvisibleButton("trazo_pluma", ImVec2(std::max(imageSize.x, 1.0f), std::max(imageSize.y, 1.0f)));
	const bool activated = ImGui::IsItemActivated();
	const bool active = ImGui::IsItemActive();

	// Qué hay bajo el ratón: un asa del punto seleccionado, un punto o la curva.
	const ScreenPath sp = toScreen(path, map);
	Drag hitHandle = Drag::None;
	int hitPoint = -1, nearSeg = -1;
	float nearT = 0.0f;
	if (selected >= 0) {
		const PenPoint& q = path.points[selected];
		if (hasHandle(q.out) && sp.seenOut[selected] && glm::length(sp.out[selected] - mouse) <= 6.0f) hitHandle = Drag::Out;
		else if (hasHandle(q.in) && sp.seenIn[selected] && glm::length(sp.in[selected] - mouse) <= 6.0f) hitHandle = Drag::In;
	}
	{
		float best = 8.0f;
		for (int i = 0; i < count; ++i) {
			if (!sp.seen[i]) continue;
			const float d = glm::length(sp.p[i] - mouse);
			if (d <= best) {
				best = d;
				hitPoint = i;
			}
		}
	}
	if (hitHandle == Drag::None && hitPoint < 0) {
		float best = 5.0f;
		constexpr int kSteps = 32;
		for (int i = 0; i < path.segments(); ++i) {
			glm::vec2 prev;
			bool prevSeen = map.toScreen(path.point(i, 0.0f), prev);
			for (int j = 1; j <= kSteps; ++j) {
				glm::vec2 cur;
				const bool curSeen = map.toScreen(path.point(i, float(j) / kSteps), cur);
				if (prevSeen && curSeen && glm::length(cur - prev) < 200.0f) {
					float along = 0.0f;
					const float d = segmentDistance(mouse, prev, cur, along);
					if (d <= best) {
						best = d;
						nearSeg = i;
						nearT = (float(j - 1) + along) / kSteps;
					}
				}
				prev = cur;
				prevSeen = curSeen;
			}
		}
	}

	if (activated && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		const auto startDrag = [&](Drag d) {
			drag = d;
			start = path;
			startMouse = mouseFlat;
			startScreen = ImVec2(mouse.x, mouse.y);
		};
		if (hitHandle != Drag::None) {
			startDrag(hitHandle);
		} else if (hitPoint >= 0) {
			if (io.KeyAlt) {
				// Alt+clic, como con la Pluma: esquina (sin asas) o suave.
				PenPoint& q = path.points[hitPoint];
				if (q.corner || (!hasHandle(q.in) && !hasHandle(q.out))) {
					path.autoHandles(hitPoint);
					message = "Punto suave";
				} else {
					q.corner = true;
					q.in = q.out = glm::vec2(0.0f);
					message = "Punto en esquina";
				}
				selected = hitPoint;
				changed = true;
			} else if (hitPoint == 0 && !path.closed && count >= 3 && selected == count - 1) {
				// Clic en el primer punto desde el último: se cierra, como en After Effects.
				path.closed = true;
				selected = 0;
				changed = true;
				message = "Trazo cerrado";
			} else {
				selected = hitPoint;
				startDrag(Drag::Point);
			}
		} else if (nearSeg >= 0) {
			path.split(nearSeg, nearT);
			selected = nearSeg + 1;
			changed = true;
			message = "Punto añadido en la curva";
			startDrag(Drag::Point);
		} else if (mouseIn && !path.closed) {
			// Punto nuevo al final del trazo (o al principio, si está seleccionado el primero).
			PenPoint q;
			q.p = mouseFlat;
			q.corner = true;
			if (selected == 0 && count > 1) {
				path.points.insert(path.points.begin(), q);
				selected = 0;
			} else {
				path.points.push_back(q);
				selected = int(path.points.size()) - 1;
			}
			changed = true;
			startDrag(Drag::NewPoint);
		} else if (mouseIn) {
			message = "El trazo está cerrado: haz clic cerca de la curva para añadir un punto, o desactiva «Cerrado»";
		}
	}

	if (drag != Drag::None) {
		if (!active || !ImGui::IsMouseDown(ImGuiMouseButton_Left) || selected < 0 || selected >= int(start.points.size())) {
			drag = Drag::None;
		} else if (mouseIn) {
			PenPath next = start;
			PenPoint& q = next.points[selected];
			const glm::vec2 delta = mouseFlat - startMouse;
			const auto mirror = [&](const glm::vec2& h, const glm::vec2& other) {
				// La otra asa sigue en línea, con su largo.
				const glm::vec2 hm = toMetric(h, aspect);
				const float lo = glm::length(toMetric(other, aspect));
				if (glm::length(hm) < 1e-7f) return other;
				if (lo < 1e-7f) return -h;
				return fromMetric(-glm::normalize(hm) * lo, aspect);
			};
			switch (drag) {
			case Drag::Point:
				q.p = start.points[selected].p + delta;
				break;
			case Drag::In:
			case Drag::Out: {
				const glm::vec2 h = mouseFlat - q.p;
				if (io.KeyAlt) q.corner = true;
				if (drag == Drag::Out) {
					q.out = h;
					if (!q.corner) q.in = mirror(h, q.in);
				} else {
					q.in = h;
					if (!q.corner) q.out = mirror(h, q.out);
				}
				break;
			}
			case Drag::NewPoint: {
				const float px = std::hypot(mouse.x - startScreen.x, mouse.y - startScreen.y);
				if (px > 3.0f) {
					// Arrastrar al poner el punto: asas simétricas, curva suave (como la Pluma).
					q.out = delta;
					q.in = -delta;
					q.corner = false;
				}
				break;
			}
			default:
				break;
			}
			const PenPoint& before = path.points[selected];
			if (q.p != before.p || q.in != before.in || q.out != before.out || q.corner != before.corner) {
				path = next;
				changed = true;
			}
		}
	}

	// Teclas con el ratón sobre el visor.
	if (hovered && drag == Drag::None && !io.WantTextInput) {
		if ((ImGui::IsKeyChordPressed(ImGuiKey_X) || ImGui::IsKeyChordPressed(ImGuiKey_Delete)) && selected >= 0 && selected < count) {
			path.points.erase(path.points.begin() + selected);
			if (path.points.size() < 3) path.closed = false;
			selected = std::min(selected, int(path.points.size()) - 1);
			changed = true;
			message = "Punto borrado del trazo";
		} else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
			exitRequested = true;
		}
	}

	// Cursor: mano sobre lo que se puede arrastrar, cruz para la pluma.
	if (hovered && drag == Drag::None) {
		if (hitHandle != Drag::None || hitPoint >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		else if (nearSeg >= 0 || !path.closed) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	}

	if (changed) {
		path.aspect = aspect;
		writePenPath(n, path);
	}
	return changed;
}

void PenPathEditor::draw(const Node& n, const ViewMap& map, const ImVec2& clipMin, const ImVec2& clipMax,
	const PenSample& marker) const {
	const PenPath path = readPenPath(n);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->PushClipRect(clipMin, clipMax, true);
	const ImU32 line = IM_COL32(90, 200, 255, 235), shadow = IM_COL32(0, 0, 0, 130);
	for (const auto& run : mapPolyline(map, penPathPolyline(path))) {
		dl->AddPolyline(run.data(), int(run.size()), shadow, ImDrawFlags_None, 3.5f);
		dl->AddPolyline(run.data(), int(run.size()), line, ImDrawFlags_None, 1.6f);
	}
	const ScreenPath sp = toScreen(path, map);
	// Asas del punto seleccionado (y de sus vecinos, que también dan forma a sus tramos).
	const int count = int(path.points.size());
	const auto drawHandles = [&](int i, bool strong) {
		if (i < 0 || i >= count || !sp.seen[i]) return;
		const PenPoint& q = path.points[i];
		const ImVec2 c(sp.p[i].x, sp.p[i].y);
		const ImU32 col = strong ? IM_COL32(255, 255, 255, 230) : IM_COL32(200, 220, 235, 140);
		const auto one = [&](const glm::vec2& h, char seen, const glm::vec2& s) {
			if (!hasHandle(h) || !seen) return;
			dl->AddLine(c, ImVec2(s.x, s.y), col, 1.0f);
			dl->AddCircleFilled(ImVec2(s.x, s.y), strong ? 4.0f : 3.0f, shadow);
			dl->AddCircleFilled(ImVec2(s.x, s.y), strong ? 3.0f : 2.2f, col);
		};
		one(q.in, sp.seenIn[i], sp.in[i]);
		one(q.out, sp.seenOut[i], sp.out[i]);
	};
	if (selected >= 0 && selected < count) {
		const int prev = selected > 0 ? selected - 1 : (path.closed ? count - 1 : -1);
		const int next = selected + 1 < count ? selected + 1 : (path.closed ? 0 : -1);
		drawHandles(prev, false);
		drawHandles(next, false);
		drawHandles(selected, true);
	}
	for (int i = 0; i < count; ++i) {
		if (!sp.seen[i]) continue;
		const ImVec2 c(sp.p[i].x, sp.p[i].y);
		const float r = i == 0 ? 5.0f : 4.0f; // el primero, algo más grande: ahí empieza
		dl->AddRectFilled(ImVec2(c.x - r - 1.0f, c.y - r - 1.0f), ImVec2(c.x + r + 1.0f, c.y + r + 1.0f), shadow);
		if (i == selected) dl->AddRectFilled(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), IM_COL32(255, 255, 255, 255));
		else dl->AddRect(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), line, 0.0f, 0, 1.5f);
	}
	// Dónde va ahora, con una flecha hacia donde se mueve.
	glm::vec2 m;
	if (marker.valid && map.toScreen(marker.pos, m)) {
		const ImVec2 c(m.x, m.y);
		dl->AddCircleFilled(c, 6.5f, shadow);
		dl->AddCircleFilled(c, 5.0f, IM_COL32(255, 205, 60, 255));
		if (count >= 2) {
			const float a = glm::radians(marker.angle);
			const ImVec2 tip(c.x + std::cos(a) * 16.0f, c.y - std::sin(a) * 16.0f);
			dl->AddLine(c, tip, IM_COL32(255, 205, 60, 255), 2.0f);
		}
	}
	// Ayuda en la esquina de la imagen.
	const char* hint = count == 0
		? "Recorrido pluma: haz clic en la imagen para poner el primer punto (arrastra para curvar) · Esc termina"
		: "Recorrido pluma: clic añade un punto (arrastra: curva) · clic en la curva: punto en medio · arrastra puntos y asas "
		  "(Alt: por separado) · Alt+clic: esquina / suave · clic en el primero: cerrar · X borra el punto · Esc termina";
	const float wrap = std::max(clipMax.x - clipMin.x - 16.0f, 100.0f);
	const ImVec2 pos(clipMin.x + 8.0f, clipMax.y - ImGui::CalcTextSize(hint, nullptr, false, wrap).y - 8.0f);
	dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 200), hint, nullptr, wrap);
	dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), pos, IM_COL32(150, 220, 255, 255), hint, nullptr, wrap);
	dl->PopClipRect();
}

}
