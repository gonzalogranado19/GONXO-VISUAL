// Paneles Propiedades, Proyecto e Información.

#include "ofApp.h"
#include "ofAppShared.h"
#include "core/Ui.h"
#include "core/Version.h"
#include "imgui_stdlib.h"

#include <algorithm>
#include <cfloat>

using namespace gvapp;
using gv::help;
using gv::tooltip;

namespace {

// Título de una sección del Fluido: con varios Fluidos dice de cuál es. El ### mantiene la sección abierta o
// cerrada aunque cambie el nombre.
std::string fluidHeader(const char* title, const gv::Composition& c, const gv::FluidParams& f, const char* id) {
	std::string s = title;
	if (c.fluids.size() > 1) s += "  ·  " + f.name;
	return s + "###" + id;
}

}

//--------------------------------------------------------------
void ofApp::drawProperties() {
	if (panelHidden(kProps)) return;
	if (!beginPanel(kProps)) {
		ImGui::End();
		return;
	}
	bool changed = false;
	ImGui::PushItemWidth(-ImGui::GetFontSize() * 9.0f);
	if (gv::Composition* c = openedComp()) drawCompProperties(*c, changed);
	else drawGeneralProperties(changed);
	drawCommonSections(changed);
	ImGui::PopItemWidth();
	if (changed) markChanged();
	ImGui::End();
}

// Una composición de nodos: las propiedades del nodo activo (el seleccionado en el panel Nodos, o el emisor elegido
// en el visor), como el panel N de Blender, y debajo lo de toda la composición.
void ofApp::drawCompProperties(gv::Composition& c, bool& changed) {
	if (!c.fluid(activeFluid)) activeFluid = c.fluids.front().id;
	syncEmitterPick(c);

	// Cada sección deja a la izquierda el hueco de los rombos de keyframe (ver core/anim/AnimUi.h).
	const int activeId = nodeEditor.activeNode();
	const gv::Node* n = activeId ? c.graph.find(activeId) : nullptr;
	if (!n) {
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextDisabled("Selecciona un nodo (panel Nodos) o un emisor (visor) para ver aquí sus propiedades.");
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
	} else if (n->type == "fluid" && c.fluid(n->bound)) {
		activeFluid = n->bound;
		drawFluidProperties(c, changed);
	} else if (n->type == "emitter") {
		const uint32_t seed = n->bound;
		if (emitters.selectedSeed(c.emitters) != seed) emitters.select(c.emitters, seed);
		const auto e = std::find_if(c.emitters.begin(), c.emitters.end(), [&](const gv::Emitter& x) { return x.seed == seed; });
		if (e != c.emitters.end() && ImGui::CollapsingHeader((e->name + "###emisor").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
			Gutter gutter;
			changed |= emitters.selectedPanel(c.emitters, outputAspect());
		}
	} else if (gv::isOutputType(n->type)) {
		drawOutputNodeProperties(c, *n, changed);
	} else {
		drawNodeProperties(c, activeId, changed);
	}

	// Lo de toda la composición.
	if (ImGui::CollapsingHeader("Composición###composicion", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		const std::string before = c.name;
		ImGui::InputText("Nombre##composicion", &c.name);
		changed |= c.name != before;
		if (ImGui::IsItemDeactivated() && c.name.empty()) c.name = project.freeCompName();
		help("Nombre de la composición (panel Proyecto y capas de la composición general).");
		if (ImGui::Button("Nueva variación")) newVariation();
		tooltip("Cambia la semilla: las gotas y los disparos salen distintos (la animación no cambia).");
		ImGui::SameLine();
		ImGui::TextDisabled("Variación #%u", c.seed);
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextDisabled("El Fondo y el tipo de salida (normal o equirectangular) están en el nodo Salida: selecciónalo "
			"en el panel Nodos.");
		ImGui::PopTextWrapPos();
	}
	// La lista de emisores, como el Outliner (plegada: cada emisor se edita al elegirlo).
	if (ImGui::CollapsingHeader("Emisores###lista_emisores")) {
		Gutter gutter;
		changed |= emitters.listPanel(c.emitters, outputAspect());
	}
}

// Nodo Fluido: el Fluido que se edita (estilo y ajustes).
void ofApp::drawFluidProperties(gv::Composition& c, bool& changed) {
	if (ImGui::CollapsingHeader("Fluido###fluido", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		gv::FluidParams& f = *c.fluid(activeFluid);
		// Qué Fluido se edita y «+» para añadir otro (como el selector de materiales de Blender).
		const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
		const float plusW = ImGui::GetFrameHeight();
		ImGui::SetNextItemWidth(std::max(ImGui::CalcItemWidth() - plusW - spacing, 20.0f));
		if (ImGui::BeginCombo("##fluido_activo", f.name.c_str())) {
			for (const auto& x : c.fluids) {
				if (ImGui::Selectable(x.name.c_str(), x.id == activeFluid)) {
					activeFluid = x.id;
					if (const gv::Node* fn = c.graph.findBound("fluid", x.id)) nodeEditor.selectOnly(fn->id);
				}
			}
			ImGui::EndCombo();
		}
		tooltip("El Fluido que se edita aquí (se selecciona su nodo). También: clic en su nodo (panel Nodos).");
		ImGui::SameLine(0.0f, spacing);
		if (ImGui::Button("+##nuevo_fluido", ImVec2(plusW, 0.0f))) {
			// Su nodo, debajo del último Fluido.
			glm::vec2 pos(0.0f);
			bool any = false;
			for (const auto& n : c.graph.nodes) {
				if (n.type != "fluid") continue;
				pos = any ? glm::vec2(pos.x, std::max(pos.y, n.pos.y + 260.0f)) : n.pos + glm::vec2(0.0f, 260.0f);
				any = true;
			}
			nodeEditor.selectOnly(gv::addFluid(c, pos, &f)); // f deja de valer
			activeFluid = c.fluids.back().id;
			changed = true;
			setStatus(c.fluids.back().name + " añadido (copia del anterior), encima de lo que ya se veía. "
				"Elige en cada emisor a qué Fluido va.");
			return;
		}
		tooltip("Añadir otro Fluido: otra simulación con su propio estilo, viscosidad y gravedad (copia del que se edita).\n"
			"Se pone encima del anterior con un nodo Mezclar imágenes. Para borrarlo: su nodo en el panel Nodos (X).");
		ImGui::SameLine(0.0f, spacing);
		ImGui::TextUnformatted("Fluido");

		const std::string before = f.name;
		ImGui::InputText("Nombre##fluido", &f.name);
		changed |= f.name != before;
		if (ImGui::IsItemDeactivated() && f.name.empty()) f.name = c.nextFluidName();

		// Estilo: solo la textura. El color es siempre el de cada emisor.
		ImGui::SeparatorText("Estilo");
		const auto& pals = gv::fluidPalettes();
		float buttonW = ImGui::GetFontSize() * 7.0f;
		for (const auto& pal : pals) {
			buttonW = std::max(buttonW, ImGui::CalcTextSize(pal.name.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f);
		}
		for (int i = 0; i < int(pals.size()); ++i) {
			if (i % 3) ImGui::SameLine();
			const bool sel = f.palette == i;
			if (sel) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
			if (ImGui::Button(pals[i].name.c_str(), ImVec2(buttonW, 0))) {
				gv::applyStyle(f, i);
				changed = true;
			}
			if (sel) ImGui::PopStyleColor();
		}
		ImGui::TextDisabled("La textura del líquido. El color lo pone cada emisor.");
	}

	// Los parámetros con cable en el panel Nodos se ven morados, con el valor de cada momento.
	gv::FluidParams& f = *c.fluid(activeFluid);
	if (ImGui::CollapsingHeader(fluidHeader("Gravedad", c, f, "gravedad").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		changed |= gv::fluidParamWidget("gravityAngle", f, drive);
		changed |= gv::fluidParamWidget("gravity", f, drive);
		changed |= ImGui::Checkbox("Paredes cerradas", &f.closedWalls);
		help("El líquido no sale de la imagen: choca, resbala por los bordes y se desvanece poco a poco. "
			"Así el color se acumula en el marco, bueno para el ambilight.");
		changed |= ImGui::Checkbox("Unir bordes", &f.wrapX);
		help("El borde izquierdo y el derecho son el mismo: lo que sale por un lado entra por el otro, sin costura. "
			"Para la Salida equirectangular con la forma Envolver 360°, que da la vuelta entera a la esfera y junta "
			"los dos bordes detrás. Con Paredes cerradas, solo quedan las de arriba y abajo.");
	}

	if (ImGui::CollapsingHeader(fluidHeader("Movimiento", c, f, "movimiento").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		for (const char* key : { "speed", "viscosity", "curl", "fade" }) changed |= gv::fluidParamWidget(key, f, drive);
	}

	if (ImGui::CollapsingHeader(fluidHeader("Superficie", c, f, "superficie").c_str())) {
		Gutter gutter;
		if (gv::emissiveStyle(f)) {
			for (const char* key : { "inkGain", "inkRelief" }) changed |= gv::fluidParamWidget(key, f, drive);
		} else {
			for (const char* key : { "shine", "relief", "edge", "metal", "shadow" }) changed |= gv::fluidParamWidget(key, f, drive);
		}
		const char* qualities[] = { "Normal", "Alta", "Máxima", "Ultra" };
		changed |= ImGui::Combo("Calidad", &f.quality, qualities, 4);
		help("Resolución de la simulación. Cuanto más alta, remolinos más finos y más trabajo para la tarjeta gráfica.");
	}

	if (ImGui::CollapsingHeader(fluidHeader("Resplandor", c, f, "resplandor").c_str())) {
		Gutter gutter;
		for (const char* key : { "glow", "glowRadius", "glowThreshold" }) changed |= gv::fluidParamWidget(key, f, drive);
	}
}

// Nodo Salida o Salida equirectangular: el Fondo, el tipo de salida y los ajustes de la esfera.
void ofApp::drawOutputNodeProperties(gv::Composition& c, const gv::Node& n, bool& changed) {
	const bool eq = n.type == "outputEquirect";
	if (!ImGui::CollapsingHeader(eq ? "Nodo Salida equirectangular###nodo_salida" : "Nodo Salida###nodo_salida",
		ImGuiTreeNodeFlags_DefaultOpen)) {
		return;
	}
	Gutter gutter;
	changed |= gv::backgroundWidget(c, drive);
	// Salida normal o equirectangular: los dos nodos de «Opciones de salida» (panel Nodos).
	int kind = eq ? 1 : 0;
	const char* kinds[] = { "Normal", "Equirectangular" };
	if (ImGui::Combo("Salida##tipo", &kind, kinds, 2) && (kind == 1) != eq) {
		const uint32_t id = c.id;
		const bool want = kind == 1;
		later([this, id, want] {
			gv::Composition* cc = project.comp(id);
			if (!cc) return;
			const gv::Node* out = gv::findOutput(cc->graph);
			std::string msg;
			const int node = gv::switchOutput(*cc, want, out ? out->pos : glm::vec2(600.0f, 0.0f), msg);
			if (node && openComp == id) nodeEditor.selectOnly(node); // Propiedades sigue enseñando la Salida
			markChanged();
			if (!msg.empty()) setStatus(msg);
		});
	}
	help("Normal: la imagen plana, a la resolución de la Salida del proyecto.\n"
		"Equirectangular: la composición puesta en una esfera; se exporta la imagen 2:1 que usan las pantallas "
		"esféricas, los vídeos 360° y las cúpulas. En el visor, «Vista» la enseña en 3D.\n"
		"Es el nodo de la sección «Opciones de salida» del menú Añadir del panel Nodos.");
	if (eq) {
		ImGui::SeparatorText("Esfera");
		changed |= gv::sphereWidgets(c, drive);
	}
}

// Cualquier otro nodo (Oscilador, Valor, Mezclar imágenes, Explosión...): sus opciones y sus entradas, con el rombo
// de keyframe de cada valor. Lo que mueve un cable sale morado, con su valor de ahora.
void ofApp::drawNodeProperties(gv::Composition& c, int nodeId, bool& changed) {
	gv::Node* n = c.graph.find(nodeId);
	const gv::NodeType* t = n ? nodeTypes.find(n->type) : nullptr;
	if (!t) return;
	gv::CompNodeHost host(c, emitters, outputAspect(), activeFluid);
	host.frame = frame;
	std::string title = host.title(*n, *t);
	if (n->muted) title += "  (silenciado)";
	if (!ImGui::CollapsingHeader((title + "###nodo").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;
	Gutter gutter;
	ImGui::PushID(nodeId);
	if (!t->help.empty()) {
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextDisabled("%s", t->help.c_str());
		ImGui::PopTextWrapPos();
	}
	const gv::EvalContext ctx = evalContext();
	gv::NodeEval ev(c.graph, nodeTypes, ctx, &host);

	// Lo que da ahora, para ver qué hace.
	if (t->eval) {
		for (int i = 0; i < int(t->outputs.size()); ++i) {
			const gv::SocketDef& o = t->outputs[i];
			const gv::NodeValue v = ev.output(*n, i);
			if (o.kind == gv::SocketKind::Float) {
				ImGui::TextDisabled("%s ahora: %.3f", o.label.c_str(), v.x);
			} else if (o.kind == gv::SocketKind::Color) {
				ImGui::TextDisabled("%s ahora:", o.label.c_str());
				ImGui::SameLine();
				const float h = ImGui::GetTextLineHeight();
				ImGui::ColorButton("##ahora", ImVec4(v.x, v.y, v.z, 1.0f), ImGuiColorEditFlags_NoTooltip, ImVec2(h * 2.0f, h));
			}
		}
	}

	// Opciones (Forma del Oscilador, Fusión...).
	for (const auto& o : t->options) {
		int v = n->option(o);
		host.getOption(*n, o, v);
		const auto setOption = [&](int value) {
			if (!host.setOption(*n, o, value)) n->options[o.key] = value;
			changed = true;
		};
		const std::string id = o.label + "##" + o.key;
		if (o.items.empty()) {
			bool b = v != 0;
			if (ImGui::Checkbox(id.c_str(), &b)) setOption(b ? 1 : 0);
		} else {
			v = std::clamp(v, 0, int(o.items.size()) - 1);
			if (ImGui::BeginCombo(id.c_str(), o.items[v].c_str())) {
				for (int i = 0; i < int(o.items.size()); ++i) {
					if (ImGui::Selectable(o.items[i].c_str(), i == v) && i != v) setOption(i);
				}
				ImGui::EndCombo();
			}
		}
		if (!o.help.empty()) help(o.help.c_str());
	}

	// Recorrido pluma: cómo va el trazo (se dibuja en el visor mientras el nodo está seleccionado).
	if (n->type == "penPath") {
		const gv::PenPath path = gv::readPenPath(*n);
		ImGui::PushTextWrapPos(0.0f);
		if (path.points.empty()) {
			ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "Sin trazo: haz clic en el visor para poner el primer punto "
				"(arrastra para curvarlo).");
		} else {
			ImGui::TextDisabled("Trazo de %d %s%s. Se edita en el visor mientras este nodo está seleccionado.",
				int(path.points.size()), path.points.size() == 1 ? "punto" : "puntos", path.closed ? ", cerrado" : "");
		}
		ImGui::PopTextWrapPos();
		if (!path.points.empty()) {
			if (ImGui::Button("Borrar el trazo")) {
				gv::PenPath empty;
				empty.aspect = path.aspect;
				gv::writePenPath(*n, empty);
				changed = true;
			}
			tooltip("Quita todos los puntos para dibujarlo de nuevo (Ctrl+Z lo deshace).");
		}
	}

	// Entradas, por secciones.
	std::string section;
	for (const auto& s : t->inputs) {
		if ((t->inputVisible && !t->inputVisible(*n, s)) || !host.inputVisible(*n, s)) continue;
		const std::string sec = host.section(*n, s);
		if (sec != section) {
			section = sec;
			if (!sec.empty()) ImGui::SeparatorText(sec.c_str());
		}
		const std::string label = host.label(*n, s);
		const std::string id = label + "##" + s.key;
		if (s.kind == gv::SocketKind::Image || s.kind == gv::SocketKind::Emitter) {
			// Solo van con cables: qué hay conectado.
			std::string names;
			for (const gv::Link* l : c.graph.linksInto(n->id, s.key)) {
				const gv::Node* from = c.graph.find(l->fromNode);
				const gv::NodeType* ft = from ? nodeTypes.find(from->type) : nullptr;
				if (ft) names += (names.empty() ? "" : ", ") + host.title(*from, *ft);
			}
			ImGui::PushTextWrapPos(0.0f);
			ImGui::Text("%s:", label.c_str());
			ImGui::SameLine();
			ImGui::TextDisabled("%s", names.empty() ? "nada conectado (arrastra un cable en el panel Nodos)" : names.c_str());
			ImGui::PopTextWrapPos();
			if (!s.help.empty()) help(s.help.c_str());
			continue;
		}
		const std::string path = gv::inputAnimPath(*n, s);
		if (!path.empty()) gv::animBegin(path);
		const bool linked = ev.activeLink(*n, s.key) != nullptr;
		gv::NodeValue v = linked ? ev.input(*n, s) : ev.own(*n, s);
		bool edited = false;
		if (linked) gv::beginDriven();
		if (s.kind == gv::SocketKind::Color) {
			float col[3] = { v.x, v.y, v.z };
			if (ImGui::ColorEdit3(id.c_str(), col, ImGuiColorEditFlags_Float)) {
				v = { col[0], col[1], col[2] };
				edited = true;
			}
		} else {
			float f = v.x;
			if (s.angle) {
				edited = gv::angleTurnsInput(id.c_str(), f); // vueltas y grados, como After Effects
			} else if (s.free) {
				edited = ImGui::DragFloat(id.c_str(), &f, 0.01f + std::abs(f) * 0.005f, 0.0f, 0.0f, s.format.c_str());
			} else {
				ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;
				if (s.log) flags |= ImGuiSliderFlags_Logarithmic;
				edited = ImGui::SliderFloat(id.c_str(), &f, s.min, s.max, s.format.c_str(), flags);
			}
			v = gv::NodeValue(f);
		}
		if (linked) {
			gv::endDriven();
		} else if (edited) {
			if (!host.setValue(*n, s, v)) n->values[s.key] = v;
			changed = true;
		}
		if (!path.empty()) gv::animEnd();
		std::string tip = s.help;
		if (linked) tip += std::string(tip.empty() ? "" : "\n") + "Lo mueve un cable (panel Nodos).";
		if (!tip.empty()) help(tip.c_str());
	}
	ImGui::PopID();
}

gv::Node* ofApp::activePenNode(gv::Composition& c) {
	gv::Node* n = c.graph.find(nodeEditor.activeNode());
	return n && n->type == "penPath" ? n : nullptr;
}

// Elegir un emisor en el visor (o en la lista) lo hace el nodo activo, aunque ya estuviera elegido; un clic en vacío
// deja de enseñarlo. Un emisor recién añadido en el visor aún no tiene nodo: se espera a que lo tenga.
void ofApp::syncEmitterPick(gv::Composition& c) {
	if (emitters.pickCount() != seenPicks) {
		seenPicks = emitters.pickCount();
		pendingPick = emitters.selectedSeed(c.emitters);
		if (!pendingPick) {
			const gv::Node* n = c.graph.find(nodeEditor.activeNode());
			if (n && n->type == "emitter") nodeEditor.clearSelection();
			return;
		}
	}
	if (!pendingPick) return;
	if (const gv::Node* n = c.graph.findBound("emitter", pendingPick)) {
		nodeEditor.selectOnly(n->id);
		pendingPick = 0;
	} else if (std::none_of(c.emitters.begin(), c.emitters.end(), [&](const gv::Emitter& e) { return e.seed == pendingPick; })) {
		pendingPick = 0; // ya no existe
	}
}

// La composición general: la capa seleccionada y el fondo.
void ofApp::drawGeneralProperties(bool& changed) {
	gv::GeneralComp& g = project.general;
	if (ImGui::CollapsingHeader("Capa", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		gv::Layer* l = g.layer(selectedLayer);
		if (!l) {
			ImGui::TextWrapped("Selecciona una capa en la línea de tiempo. Para añadir una, arrastra una composición "
				"desde el panel Proyecto hasta la línea de tiempo o el visor.");
		} else {
			ImGui::SeparatorText(l->name.c_str());
			const uint32_t comp = l->comp;
			if (ImGui::Button("Abrir su composición")) later([this, comp] { openComposition(comp); });
			tooltip("Para cambiar sus nodos, sus emisores o sus keyframes (también: doble clic en la capa).");

			gv::animBegin(gv::layerPath(l->id, "opacity"));
			float pct = l->opacity * 100.0f;
			if (ImGui::SliderFloat("Opacidad", &pct, 0.0f, 100.0f, "%.0f %%", ImGuiSliderFlags_AlwaysClamp)) {
				l->opacity = pct / 100.0f;
				changed = true;
			}
			gv::animEnd();
			help("Cuánto se ve la capa (como la Opacidad de After Effects). El rombo la anima: fundidos de entrada y salida.");
			int blend = l->blend;
			const auto& names = gv::blendModeNames();
			if (ImGui::BeginCombo("Fusión", names[std::clamp(blend, 0, int(names.size()) - 1)].c_str())) {
				for (int i = 0; i < int(names.size()); ++i) {
					if (ImGui::Selectable(names[i].c_str(), i == blend) && i != blend) {
						l->blend = i;
						changed = true;
					}
				}
				ImGui::EndCombo();
			}
			help(gv::blendModeHelp());
			changed |= ImGui::Checkbox("Visible", &l->visible);
			ImGui::SameLine();
			changed |= ImGui::Checkbox("Solo", &l->solo);
			help("Solo: si alguna capa está en Solo, solo se ven esas (como el Solo de After Effects).");

			ImGui::SeparatorText("Tiempo");
			const gv::Composition* c = project.comp(l->comp);
			const int dur = c ? std::max(c->timeline.duration, 1) : 1;
			int start = l->start;
			if (ImGui::DragInt("Empieza en", &start, 0.25f)) {
				const int d = start - l->start;
				l->start += d;
				l->in += d;
				l->out += d;
				// Sus keyframes se mueven con ella, como al arrastrar la barra.
				const std::string prefix = gv::layerPath(l->id, "");
				for (auto& t : g.animation.tracks) {
					if (t.path.rfind(prefix, 0) != 0) continue;
					for (auto& k : t.keys) k.frame += d;
				}
				changed |= d != 0;
			}
			help("Fotograma de la composición general en el que está el fotograma 0 de su composición. "
				"Arrastrar la barra de la capa hace lo mismo.");
			int in = l->in;
			if (ImGui::DragInt("Inicio", &in, 0.25f, l->start, l->out, "%d", ImGuiSliderFlags_AlwaysClamp) && in != l->in) {
				l->in = in;
				changed = true;
			}
			help("Primer fotograma en el que se ve (recorte, como arrastrar el extremo izquierdo de la barra).");
			int out = l->out;
			const int last = l->start + dur - 1;
			if (ImGui::DragInt("Fin", &out, 0.25f, l->in, last, "%d", ImGuiSliderFlags_AlwaysClamp) && out != l->out) {
				l->out = out;
				changed = true;
			}
			help("Último fotograma en el que se ve (incluido). No puede pasar del final de su composición.");

			ImGui::SeparatorText("Orden");
			int index = 0;
			for (int i = 0; i < int(g.layers.size()); ++i) {
				if (g.layers[i].id == l->id) index = i;
			}
			const uint32_t id = l->id;
			ImGui::BeginDisabled(index == 0);
			if (ImGui::Button("Subir")) {
				std::swap(g.layers[index], g.layers[index - 1]);
				changed = true;
			}
			ImGui::EndDisabled();
			tooltip("Encima de la capa de arriba (Ctrl+] en la línea de tiempo).");
			ImGui::SameLine();
			ImGui::BeginDisabled(index + 1 >= int(g.layers.size()));
			if (ImGui::Button("Bajar")) {
				std::swap(g.layers[index], g.layers[index + 1]);
				changed = true;
			}
			ImGui::EndDisabled();
			tooltip("Debajo de la capa de abajo (Ctrl+[ en la línea de tiempo).");
			ImGui::SameLine();
			if (ImGui::Button("Borrar capa")) {
				later([this, id] {
					project.removeLayer(id);
					markChanged();
					setStatus("Capa borrada (Ctrl+Z la recupera)");
				});
			}
		}
	}
	if (ImGui::CollapsingHeader("Composición general", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		changed |= gv::colorEdit("Fondo##general", g.background);
		help("Color detrás de todas las capas. Las composiciones no ponen su propio Fondo cuando son capas: "
			"fuera del líquido se ve lo de debajo.");
		int proj = g.equirect ? 1 : 0;
		const char* projs[] = { "Plana", "Equirectangular" };
		if (ImGui::Combo("Proyección", &proj, projs, 2) && (proj == 1) != g.equirect) {
			g.equirect = proj == 1;
			changed = true;
			if (g.equirect) setStatus("Composición general equirectangular: en el visor, «Vista» cambia entre Plano, Equirectangular y Esfera.");
		}
		help("Plana: las capas tal cual, a la resolución de la Salida del proyecto.\n"
			"Equirectangular: cada capa se pone en la esfera con la forma de la Salida equirectangular de su composición "
			"(Envolver 360° si nunca la ha tenido) y se exporta la imagen 2:1.");
		if (g.equirect) {
			const auto names = gv::sphereResolutionNames();
			int res = std::clamp(g.sphereResolution, 0, int(names.size()) - 1);
			if (ImGui::BeginCombo("Resolución##general", names[res].c_str())) {
				for (int i = 0; i < int(names.size()); ++i) {
					if (ImGui::Selectable(names[i].c_str(), i == res) && i != g.sphereResolution) {
						g.sphereResolution = i;
						changed = true;
					}
				}
				ImGui::EndCombo();
			}
			help("Tamaño de la imagen equirectangular que se exporta (siempre el doble de ancha que de alta). "
				"Pregunta al técnico de la pantalla cuál usa su servidor de vídeo.");
		}
		ImGui::TextDisabled("%d %s · la primera de la lista es la de arriba", int(g.layers.size()), g.layers.size() == 1 ? "capa" : "capas");
	}
}

// Secciones de siempre: Salida, Exportar y Simulación.
void ofApp::drawCommonSections(bool& changed) {
	if (ImGui::CollapsingHeader("Salida", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		if (ImGui::BeginCombo("Preajuste", "Elegir...")) {
			for (const auto& p : kOutputPresets) {
				if (ImGui::Selectable(p.label)) {
					pendingW = p.w;
					pendingH = p.h;
				}
			}
			ImGui::EndCombo();
		}
		ImGui::InputInt("Ancho (px)", &pendingW, 0, 0);
		ImGui::InputInt("Alto (px)", &pendingH, 0, 0);
		pendingW = ofClamp(pendingW, 16, 16384);
		pendingH = ofClamp(pendingH, 16, 16384);
		const bool differs = pendingW != project.outputWidth || pendingH != project.outputHeight;
		ImGui::BeginDisabled(!differs);
		if (ImGui::Button("Aplicar resolución")) {
			project.outputWidth = pendingW;
			project.outputHeight = pendingH;
			changed = true;
			applyOutputSize();
		}
		ImGui::EndDisabled();
		help("La misma para todas las composiciones del proyecto.");
		if (equirectOutput()) {
			const glm::ivec2 eq = equirectSize();
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextDisabled("Con Salida equirectangular: esta es la composición plana; se exporta %d x %d.", eq.x, eq.y);
			ImGui::PopTextWrapPos();
		}
	}

	if (ImGui::CollapsingHeader("Exportar", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		drawExportSection();
	}

	if (ImGui::CollapsingHeader("Simulación", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		if (ImGui::Button(playing ? "Parar" : "Reproducir")) togglePlay();
		tooltip("Espacio");
		ImGui::SameLine();
		if (ImGui::Button("Ir al inicio")) {
			if (frame == timeline().workStart) resetSimulation();
			goToFrame(timeline().workStart);
		}
		tooltip("Vuelve al inicio del área de trabajo (R). Si ya está ahí, la simulación empieza de nuevo.");
	}
}

// Sección Exportar: carpeta, nombre, rango y los botones de exportar.
void ofApp::drawExportSection() {
	gv::ExportSettings& x = project.exportSettings;
	const gv::Timeline& t = timeline();
	bool changed = false;

	ImGui::TextDisabled("Exporta lo abierto: %s", openName().c_str());
	changed |= ImGui::InputTextWithHint("Carpeta", "data/renders del programa", &x.folder);
	help("Dónde se guardan las imágenes. Pulsa «Elegir...» o escribe la ruta. Si la carpeta no existe, se crea.");
	if (ImGui::Button("Elegir...")) {
		const std::string chosen = gv::chooseFolder("Carpeta para la secuencia PNG", exportFolder());
		if (!chosen.empty()) {
			x.folder = chosen;
			changed = true;
		}
	}
	tooltip("Elegir la carpeta con la ventana de Windows");
	ImGui::SameLine();
	if (ImGui::Button("Abrir carpeta")) {
		if (!gv::ensureFolder(exportFolder()) || !gv::openFolder(exportFolder())) setStatus("No se pudo abrir " + exportFolder(), true);
	}
	tooltip("Abre la carpeta en el Explorador de Windows");

	changed |= ImGui::InputText("Nombre", &x.name);
	if (ImGui::IsItemDeactivatedAfterEdit()) x.name = safeName(x.name);
	help("Los archivos salen como nombre_0000.png, nombre_0001.png... con el número de fotograma.\n"
		"Si ya hay archivos con el mismo nombre en la carpeta, se sustituyen.");

	const char* ranges[] = { "Área de trabajo", "Toda la línea de tiempo" };
	changed |= ImGui::Combo("Rango", &x.range, ranges, 2);
	help("Área de trabajo: la barra de encima de la línea de tiempo (Inicio y Fin). Toda: del fotograma 0 al último.");
	const int first = x.range == 0 ? t.workStart : 0;
	const int last = x.range == 0 ? t.workEnd : t.lastFrame();
	const int n = last - first + 1;
	const std::string name = safeName(x.name);
	const glm::ivec2 size = equirectOutput() ? equirectSize() : glm::ivec2(project.outputWidth, project.outputHeight);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextDisabled("%d imágenes · %.2f s a %d fps · %d x %d%s", n, n / float(std::max(t.fps, 1)), t.fps, size.x, size.y,
		equirectOutput() ? " (equirectangular)" : "");
	ImGui::PopTextWrapPos();
	ImGui::TextDisabled("%s_%04d.png ... %s_%04d.png", name.c_str(), first, name.c_str(), last);

	if (ImGui::Button("Exportar secuencia PNG", ImVec2(-FLT_MIN, 0))) startExport(true);
	tooltip("Calcula la simulación desde el fotograma 0 y guarda cada fotograma del rango a la resolución de salida (Ctrl+F12).");
	if (ImGui::Button("Exportar fotograma actual", ImVec2(-FLT_MIN, 0))) startExport(false);
	tooltip("Guarda solo el fotograma actual, con el nombre que tendría en la secuencia (F12).");
	if (changed) markChanged();
}

//--------------------------------------------------------------
// Panel Proyecto, como el de After Effects: las composiciones del proyecto. Doble clic abre; arrastrar una
// hasta la línea de tiempo (o el visor) de la composición general la añade como capa.
void ofApp::drawProject() {
	if (!projectDocked || panelHidden(kProject)) return; // hasta saber dónde acoplarlo (ver dockProjectPanel)
	if (!beginPanel(kProject)) {
		ImGui::End();
		return;
	}
	if (ImGui::Button("Nueva")) ImGui::OpenPopup("nueva_composicion");
	tooltip("Composición nueva, con un Fluido y sus emisores. Se abre para editarla.");
	if (ImGui::BeginPopup("nueva_composicion")) {
		if (ImGui::MenuItem("Composición nueva")) later([this] { newComposition(false); });
		if (ImGui::MenuItem("Desde el ejemplo «Tinta y disparos»")) later([this] { newComposition(true); });
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Importar...")) later([this] { importComposition(); });
	tooltip("Añade una composición guardada como archivo (.gonxocomp), por ejemplo de otro proyecto.");

	ImGui::BeginChild("composiciones", ImVec2(0, 0), ImGuiChildFlags_Borders);
	const float infoX = ImGui::GetContentRegionAvail().x;
	const auto rightInfo = [&](const std::string& text) {
		const float w = ImGui::CalcTextSize(text.c_str()).x;
		ImGui::SameLine(std::max(infoX - w, ImGui::GetCursorPosX() + 8.0f));
		ImGui::TextDisabled("%s", text.c_str());
	};

	// La composición general, arriba del todo.
	{
		ImGui::PushID("general");
		if (ImGui::Selectable("Composición general", generalOpen(), ImGuiSelectableFlags_AllowDoubleClick)) {
			projectSelected = 0;
			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) later([this] { openComposition(0); });
		}
		tooltip("Las composiciones como capas en el tiempo, como en After Effects. Doble clic: abrirla.");
		const size_t n = project.general.layers.size();
		rightInfo(ofToString(n) + (n == 1 ? " capa" : " capas"));
		ImGui::PopID();
	}
	ImGui::Separator();

	uint32_t toDelete = 0, toDuplicate = 0, toSave = 0;
	for (auto& c : project.comps) {
		const uint32_t id = c.id;
		ImGui::PushID(int(id));
		if (renamingComp == id) {
			if (renameFocus) {
				ImGui::SetKeyboardFocusHere();
				renameFocus = false;
			}
			ImGui::SetNextItemWidth(-FLT_MIN);
			const std::string before = c.name;
			ImGui::InputText("##nombre", &c.name, ImGuiInputTextFlags_AutoSelectAll);
			if (c.name != before) markChanged();
			if (ImGui::IsItemDeactivated()) {
				if (c.name.empty()) c.name = project.freeCompName();
				renamingComp = 0;
			}
		} else {
			const bool sel = openComp == id || projectSelected == id;
			if (ImGui::Selectable(c.name.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick)) {
				projectSelected = id;
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) later([this, id] { openComposition(id); });
			}
			// Arrastrar: la composición como capa.
			if (ImGui::BeginDragDropSource()) {
				ImGui::SetDragDropPayload("GV_COMP", &id, sizeof(id));
				ImGui::Text("%s", c.name.c_str());
				ImGui::TextDisabled("Suéltala en la línea de tiempo (o el visor) de la composición general");
				ImGui::EndDragDropSource();
			}
			tooltip("Doble clic: abrirla. Arrástrala a la composición general para usarla como capa. Clic derecho: menú.");
			if (ImGui::BeginPopupContextItem("menu")) {
				ImGui::TextDisabled("%s", c.name.c_str());
				ImGui::Separator();
				if (ImGui::MenuItem("Abrir")) later([this, id] { openComposition(id); });
				if (ImGui::MenuItem("Añadir a la composición general")) {
					const auto it = compFrames.find(0);
					const int at = generalOpen() ? frame : (it == compFrames.end() ? 0 : it->second);
					later([this, id, at] { addLayer(id, at); });
				}
				if (ImGui::MenuItem("Cambiar nombre")) {
					renamingComp = id;
					renameFocus = true;
				}
				if (ImGui::MenuItem("Duplicar")) toDuplicate = id;
				if (ImGui::MenuItem("Guardar como archivo...")) toSave = id;
				ImGui::Separator();
				if (ImGui::MenuItem("Borrar", nullptr, false, project.comps.size() > 1)) toDelete = id;
				if (project.comps.size() <= 1) tooltip("Un proyecto siempre tiene al menos una composición.");
				else tooltip("Borra la composición y sus capas de la composición general (Ctrl+Z la recupera).");
				ImGui::EndPopup();
			}
			const size_t nf = c.fluids.size();
			char info[64];
			std::snprintf(info, sizeof(info), "%d %s · %.1f s", int(nf), nf == 1 ? "Fluido" : "Fluidos",
				c.timeline.duration / float(std::max(c.timeline.fps, 1)));
			rightInfo(info);
		}
		ImGui::PopID();
	}
	ImGui::Spacing();
	ImGui::TextDisabled("Arrastra una composición a la composición general\npara usarla como capa.");
	ImGui::EndChild();
	ImGui::End();

	if (toDuplicate) later([this, toDuplicate] { duplicateComposition(toDuplicate); });
	if (toSave) later([this, toSave] { saveCompositionAs(toSave); });
	if (toDelete) later([this, toDelete] { deleteComposition(toDelete); });
}

//--------------------------------------------------------------
void ofApp::drawInfo() {
	if (panelHidden(kInfo)) return;
	if (!beginPanel(kInfo)) {
		ImGui::End();
		return;
	}
	if (const gv::Composition* c = openedComp()) {
		const gv::CompPlayer& p = compPlayer(c->id);
		const glm::ivec2 s = p.simSize(), d = p.dyeSize();
		ImGui::TextDisabled("%s %s  ·  %s  ·  %d %s  ·  simulación %dx%d  ·  tinta %dx%d  ·  visor %dx%d  ·  %.0f fps  ·  fotograma %d (%.2f s)",
			gv::kAppName, gv::kVersion, c->name.c_str(), int(c->fluids.size()), c->fluids.size() == 1 ? "Fluido" : "Fluidos",
			s.x, s.y, d.x, d.y, viewerSize.x, viewerSize.y, ofGetFrameRate(), frame, timeline().seconds(frame));
	} else {
		ImGui::TextDisabled("%s %s  ·  Composición general  ·  %d capas (%d se ven ahora)  ·  visor %dx%d  ·  %.0f fps  ·  fotograma %d (%.2f s)",
			gv::kAppName, gv::kVersion, int(project.general.layers.size()), int(activeLayers(project.general, frame).size()),
			viewerSize.x, viewerSize.y, ofGetFrameRate(), frame, timeline().seconds(frame));
	}
	ImGui::Separator();
	ImGui::BeginChild("mensajes");
	for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
		if (it->error) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", it->text.c_str());
		else ImGui::TextUnformatted(it->text.c_str());
	}
	ImGui::EndChild();
	ImGui::End();
}
