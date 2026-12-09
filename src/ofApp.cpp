#include "ofApp.h"
#include "ofAppShared.h"
#include "core/Ui.h"
#include "core/Version.h"
#include "core/WinFiles.h"
#include "core/anim/AnimUi.h"
#include "core/nodes/CoreNodes.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

using namespace gvapp;
using gv::help;
using gv::tooltip;

namespace {

// Panel que hay bajo el ratón (o nullptr). Sube desde la ventana bajo el ratón (puede ser una hija del panel).
const char* hoveredPanel() {
	for (ImGuiWindow* w = GImGui->HoveredWindow; w; w = w->ParentWindow) {
		for (const char* p : kPanels) {
			if (std::strcmp(w->Name, p) == 0) return p;
		}
	}
	return nullptr;
}

}

//--------------------------------------------------------------
void ofApp::setup() {
	ofLogToFile(ofToDataPath("gonxovisual.log"), false);
	ofLogNotice("GonxoVisual") << gv::kAppName << " " << gv::kVersion << " arrancando";
	ofSetVerticalSync(true);
	ofSetFrameRate(60);
	ofSetEscapeQuitsApp(false);
	ofDisableArbTex();

	gui.setup(nullptr, false, ImGuiConfigFlags_DockingEnable, true);
	ImGui::GetIO().ConfigWindowsMoveFromTitleBarOnly = true;
	// Línea entre paneles más ancha (era de 2 píxeles), para agarrarla bien y cambiar el tamaño de los paneles,
	// como el borde entre áreas de Blender. Se pinta oscura y se ilumina al pasar el ratón (ver draw).
	ImGui::GetStyle().DockingSeparatorSize = 5.0f;

	// Tipos de nodo: los de control (núcleo) y los del módulo de fluidos.
	nodeTypes.add(gv::coreNodeTypes());
	nodeTypes.add(gv::animationNodeTypes());
	nodeTypes.add(gv::fluidNodeTypes());
	emitters.setDrive(&drive);
	fluidPicker();

	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	openComp = project.comps.front().id;
	activeFluid = project.comps.front().fluids.front().id;
	frame = 0;
	applyAnimationNow();
	evaluateNodes();
	clearUndo();
	lastFrameMs = ofGetElapsedTimeMillis();
	updateTitle();
	setStatus("Listo. En el visor: Mayús+A añadir emisor · G mover · X borrar · Ctrl+Z deshacer");
	setStatus("Panel Nodos: Mayús+A añade un Oscilador, otro Fluido u otro nodo; arrastra de un conector a otro para conectarlos");
	setStatus("Panel Proyecto: arrastra una composición a la línea de tiempo de la composición general para usarla como capa");
}

//--------------------------------------------------------------
void ofApp::update() {
	const uint64_t now = ofGetElapsedTimeMillis();
	const double dt = std::min(double(now - lastFrameMs) / 1000.0, 0.25);
	lastFrameMs = now;
	if (job.active) {
		exportStep();
		return;
	}
	// Reproducción: un fotograma cada 1/fps de tiempo real. Si la tarjeta no llega, va más lenta pero
	// nunca se salta fotogramas (así se ve lo mismo que en la exportación).
	if (playing && !calculating()) {
		playClock += dt;
		const double step = 1.0 / std::max(project.fps(), 1);
		if (playClock >= step) {
			playClock = std::min(playClock - step, step);
			advanceFrame();
		}
	} else {
		playClock = 0.0;
	}
	stepSimulation(25.0);
}

//--------------------------------------------------------------
// Composiciones

gv::Composition* ofApp::openedComp() {
	return generalOpen() ? nullptr : project.comp(openComp);
}

std::string ofApp::openName() const {
	return openComp == 0 ? std::string("Composición general") : project.compName(openComp);
}

gv::Timeline& ofApp::timeline() {
	gv::Composition* c = openedComp();
	return c ? c->timeline : project.general.timeline;
}

gv::Animation& ofApp::animation() {
	gv::Composition* c = openedComp();
	return c ? c->animation : project.general.animation;
}

std::unique_ptr<gv::AnimHost> ofApp::makeAnimHost() {
	if (gv::Composition* c = openedComp()) return std::make_unique<gv::CompAnimHost>(*c);
	return std::make_unique<gv::GeneralAnimHost>(project.general);
}

void ofApp::openComposition(uint32_t id) {
	if (id != 0 && !project.comp(id)) return;
	if (id == openComp) return;
	compFrames[openComp] = frame;
	openComp = id;
	const auto it = compFrames.find(id);
	frame = it == compFrames.end() ? 0 : it->second;
	applied.clear();
	if (gv::Composition* c = openedComp()) {
		if (!c->fluid(activeFluid)) activeFluid = c->fluids.front().id;
		emitters.reset(c->emitters);
	}
	nodeEditor.reset(true);
	penEditor.reset();
	seenPicks = emitters.pickCount(); // lo elegido en la otra composición no cuenta aquí
	pendingPick = 0;
	timelineEditor.reset();
	frame = std::clamp(frame, 0, timeline().lastFrame());
	applyAnimationNow();
	setStatus("Abierta: " + openName());
}

void ofApp::runDeferred() {
	// Una acción puede pedir otra: se hacen en orden hasta que no quede ninguna.
	for (int guard = 0; !deferred.empty() && guard < 8; ++guard) {
		std::vector<std::function<void()>> now;
		now.swap(deferred);
		for (auto& action : now) action();
	}
	if (openComp != 0 && !project.comp(openComp)) openComposition(0);
}

bool ofApp::tidyProject() {
	bool changed = false;
	if (gv::Composition* c = openedComp()) {
		// Emisores añadidos o borrados en el visor: su nodo se crea o se borra en el mismo paso de deshacer
		// (los nuevos van al Fluido que se edita), y la animación de lo borrado se va con ello.
		if (!c->fluid(activeFluid)) activeFluid = c->fluids.front().id;
		changed |= gv::syncCompGraph(*c, activeFluid);
		gv::CompAnimHost host(*c);
		changed |= c->animation.removeTracks([&](const std::string& p) { return !host.exists(p); });
	}
	// Capas: dentro de su composición y con su nombre.
	gv::GeneralComp& g = project.general;
	for (auto it = g.layers.begin(); it != g.layers.end();) {
		const gv::Composition* c = project.comp(it->comp);
		if (!c) {
			const uint32_t id = it->id;
			project.removeLayer(id);
			it = g.layers.begin();
			changed = true;
			continue;
		}
		gv::Layer& l = *it;
		const gv::Layer before = l;
		const int last = l.start + std::max(c->timeline.duration, 1) - 1;
		l.in = std::clamp(l.in, l.start, last);
		l.out = std::clamp(l.out, l.in, last);
		l.name = c->name;
		changed |= l.in != before.in || l.out != before.out || l.name != before.name;
		++it;
	}
	{
		gv::GeneralAnimHost host(g);
		changed |= g.animation.removeTracks([&](const std::string& p) { return !host.exists(p); });
	}
	if (selectedLayer && !g.layer(selectedLayer)) selectedLayer = 0;
	return changed;
}

void ofApp::addLayer(uint32_t comp, int start) {
	if (!project.comp(comp)) return;
	const int f = std::max(start, 0);
	gv::Layer& l = project.addLayer(comp, f);
	selectedLayer = l.id;
	markChanged();
	setStatus("Capa «" + l.name + "» en la composición general, desde el fotograma " + ofToString(f)
		+ (generalOpen() ? "" : " (ábrela en el panel Proyecto para verla)"));
}

// Selector «Fluido» en las propiedades de cada emisor, y el Fluido junto a su nombre en la lista.
void ofApp::fluidPicker() {
	emitters.fluidPicker = [this](gv::Emitter& e) {
		gv::Composition* c = openedComp();
		if (!c) return false;
		const std::vector<uint32_t> targets = gv::emitterTargets(*c, e.seed);
		if (c->fluids.size() < 2 && targets.size() == 1) return false; // con un solo Fluido no hace falta
		std::string current = "Ninguno";
		if (targets.size() > 1) current = "Varios";
		else if (targets.size() == 1 && c->fluid(targets[0])) current = c->fluid(targets[0])->name;
		bool changed = false;
		if (ImGui::BeginCombo("Fluido", current.c_str())) {
			for (const auto& f : c->fluids) {
				const bool sel = targets.size() == 1 && targets[0] == f.id;
				if (ImGui::Selectable(f.name.c_str(), sel) && !sel) {
					changed |= gv::connectEmitterTo(*c, e.seed, f.id);
					setStatus(e.name + " suelta ahora líquido en " + f.name);
				}
			}
			ImGui::EndCombo();
		}
		help("A qué Fluido suelta líquido este emisor: con su estilo, su viscosidad y su gravedad.\n"
			"Para que suelte en varios a la vez, conecta su nodo a varios Fluidos en el panel Nodos.");
		return changed;
	};
	emitters.listNote = [this](const gv::Emitter& e) {
		gv::Composition* c = openedComp();
		if (!c || c->fluids.size() < 2) return std::string();
		const std::vector<uint32_t> targets = gv::emitterTargets(*c, e.seed);
		if (targets.size() > 1) return std::string("  · varios");
		const gv::FluidParams* f = targets.empty() ? nullptr : c->fluid(targets[0]);
		return f ? "  · " + f->name : std::string();
	};
}

//--------------------------------------------------------------
// Simulación

gv::CompPlayer& ofApp::compPlayer(uint32_t comp) {
	auto& p = compPlayers[comp];
	if (!p) p = std::make_unique<gv::CompPlayer>();
	return *p;
}

gv::CompPlayer& ofApp::layerPlayer(uint32_t layer) {
	auto& p = layerPlayers[layer];
	if (!p) p = std::make_unique<gv::CompPlayer>();
	return *p;
}

void ofApp::prunePlayers() {
	for (auto it = compPlayers.begin(); it != compPlayers.end();) {
		if (!project.comp(it->first)) it = compPlayers.erase(it);
		else ++it;
	}
	for (auto it = layerPlayers.begin(); it != layerPlayers.end();) {
		const gv::Layer* l = project.general.layer(it->first);
		// Una capa que ahora es de otra composición empieza de cero.
		if (!l) it = layerPlayers.erase(it);
		else ++it;
	}
}

void ofApp::resetPlayers() {
	for (auto& p : compPlayers) p.second->reset();
	for (auto& p : layerPlayers) p.second->reset();
}

std::vector<const gv::Layer*> ofApp::activeLayers(const gv::GeneralComp& g, int f) const {
	std::vector<const gv::Layer*> out;
	bool anySolo = false;
	for (const auto& l : g.layers) anySolo |= l.visible && l.solo;
	for (int i = int(g.layers.size()) - 1; i >= 0; --i) {
		const gv::Layer& l = g.layers[i];
		const gv::Composition* c = project.comp(l.comp);
		if (!c || !l.visible || (anySolo && !l.solo) || !l.covers(f)) continue;
		if (f - l.start < 0 || f - l.start > c->timeline.lastFrame()) continue;
		out.push_back(&l);
	}
	return out;
}

bool ofApp::stepTowards(int f) {
	const auto advance = [&](gv::CompPlayer& p, const gv::Composition& c, int target) {
		p.configure(c, project.outputWidth, project.outputHeight);
		const std::string err = p.takeError();
		if (!err.empty()) setStatus(err, true);
		if (p.frame() > target) p.reset(); // hacia atrás: desde el principio
		if (p.frame() >= target) return true;
		p.step(c, nodeTypes);
		return false;
	};
	if (const gv::Composition* c = openedComp()) return advance(compPlayer(c->id), *c, f);
	for (const gv::Layer* l : activeLayers(project.general, f)) {
		if (!advance(layerPlayer(l->id), *project.comp(l->comp), f - l->start)) return false;
	}
	return true;
}

bool ofApp::upToDate(int f) {
	if (const gv::Composition* c = openedComp()) return compPlayer(c->id).frame() == f;
	for (const gv::Layer* l : activeLayers(project.general, f)) {
		if (layerPlayer(l->id).frame() != f - l->start) return false;
	}
	return true;
}

// Lleva la simulación hasta el fotograma actual. Ir hacia atrás obliga a empezar desde el 0; si hay muchos
// fotogramas que calcular se reparten entre varias vueltas (budgetMs cada una) y el visor dice «Calculando…».
void ofApp::stepSimulation(double budgetMs) {
	const uint64_t start = ofGetElapsedTimeMicros();
	while (!stepTowards(frame)) {
		glFinish(); // medir de verdad lo que tarda la tarjeta
		if (double(ofGetElapsedTimeMicros() - start) / 1000.0 > budgetMs) break;
	}
}

void ofApp::renderFrame(ofFbo& target, gv::Compositor& comp, int f, const glm::vec4& view) {
	if (const gv::Composition* c = openedComp()) {
		// La composición abierta: lo de este fotograma ya está en drive (con lo editado ahora mismo).
		const gv::CompDrive d = f == frame && &comp == &viewCompositor ? drive : gv::compDriveAt(*c, nodeTypes, f);
		comp.renderComp(compPlayer(c->id), d, target, view, true);
		return;
	}
	// Composición general: las capas de abajo arriba, cada una con su composición en su propio tiempo.
	gv::GeneralComp g = project.general;
	gv::GeneralAnimHost host(g);
	gv::applyAnimation(g.animation, host, f);
	comp.beginStack(int(target.getWidth()), int(target.getHeight()));
	for (const gv::Layer* l : activeLayers(g, f)) {
		const gv::Composition* c = project.comp(l->comp);
		const gv::CompDrive d = gv::compDriveAt(*c, nodeTypes, f - l->start);
		comp.renderComp(layerPlayer(l->id), d, comp.layerTarget(), view, false);
		comp.pushLayer(l->blend, l->opacity);
	}
	comp.endStack(target, g.background);
}

bool ofApp::equirectOutput() const {
	if (openComp == 0) return project.general.equirect;
	const gv::Composition* c = project.comp(openComp);
	return c && gv::compEquirect(*c);
}

glm::ivec2 ofApp::equirectSize() const {
	if (openComp == 0) return gv::sphereSize(project.general.sphereResolution);
	const gv::Composition* c = project.comp(openComp);
	return gv::sphereSize(c ? c->sphere.resolution : 2);
}

void ofApp::renderEquirect(ofFbo& target, gv::Compositor& comp, gv::Compositor& flatComp, ofFbo& flat, int f, const glm::vec4& view) {
	const glm::vec4 all(0.0f, 0.0f, 1.0f, 1.0f);
	const float aspect = outputAspect();
	if (const gv::Composition* c = openedComp()) {
		const gv::CompDrive d = f == frame && &comp == &viewCompositor ? drive : gv::compDriveAt(*c, nodeTypes, f);
		flatComp.renderComp(compPlayer(c->id), d, flat, all, true);
		sphere.toEquirect(flat.getTexture(), d.sphere, aspect, target, view, &d.background);
		return;
	}
	// Composición general: cada capa en la esfera con la forma de la Salida equirectangular de su composición.
	gv::GeneralComp g = project.general;
	gv::GeneralAnimHost host(g);
	gv::applyAnimation(g.animation, host, f);
	comp.beginStack(int(target.getWidth()), int(target.getHeight()));
	for (const gv::Layer* l : activeLayers(g, f)) {
		const gv::Composition* c = project.comp(l->comp);
		const gv::CompDrive d = gv::compDriveAt(*c, nodeTypes, f - l->start);
		flatComp.renderComp(layerPlayer(l->id), d, flat, all, false);
		sphere.toEquirect(flat.getTexture(), d.sphere, aspect, comp.layerTarget(), view, nullptr);
		comp.pushLayer(l->blend, l->opacity);
	}
	comp.endStack(target, g.background);
}

void ofApp::advanceFrame() {
	const gv::Timeline& t = timeline();
	if (frame >= t.workEnd) {
		if (t.loop) frame = t.workStart;
		else playing = false;
	} else {
		frame = std::min(frame + 1, t.lastFrame());
	}
}

void ofApp::goToFrame(int f) {
	frame = std::clamp(f, 0, timeline().lastFrame());
}

void ofApp::togglePlay() {
	playing = !playing;
	playClock = 0.0;
	const gv::Timeline& t = timeline();
	// Como After Effects: fuera del área de trabajo (o al final) empieza desde su inicio.
	if (playing && (frame >= t.workEnd || frame < t.workStart)) frame = t.workStart;
}

gv::TimelineEditor::Transport ofApp::transport() {
	gv::TimelineEditor::Transport tr;
	tr.frame = frame;
	tr.playing = playing;
	tr.calculating = calculating();
	return tr;
}

void ofApp::applyTransport(const gv::TimelineEditor::Transport& tr) {
	if (tr.playing != playing) togglePlay();
	if (tr.frame != frame) goToFrame(tr.frame);
}

// Pone en el proyecto los valores animados del fotograma actual y apunta cuáles son: si después la interfaz
// cambia alguno, es que lo ha editado Gonzalo (ver autoKey).
void ofApp::applyAnimationNow() {
	frame = std::clamp(frame, 0, timeline().lastFrame());
	std::unique_ptr<gv::AnimHost> host = makeAnimHost();
	gv::applyAnimation(animation(), *host, frame);
	applied.clear();
	for (const auto& t : animation().tracks) {
		gv::NodeValue v;
		if (host->read(t.path, v)) applied[t.path] = v;
	}
}

// Como en After Effects: cambiar un parámetro que ya está animado crea (o actualiza) su keyframe en el
// fotograma actual. También al mover en el visor un emisor con la posición animada.
void ofApp::autoKey() {
	if (job.active || applied.empty()) return;
	std::unique_ptr<gv::AnimHost> host = makeAnimHost();
	gv::Animation& anim = animation();
	bool any = false;
	for (const auto& entry : applied) {
		const std::string& path = entry.first;
		gv::NodeValue now;
		if (!anim.animated(path) || !host->read(path, now) || sameValue(now, entry.second)) continue;
		const bool isNew = !anim.hasKey(path, frame);
		anim.setKey(path, frame, now);
		if (isNew) setStatus("Keyframe en el fotograma " + ofToString(frame) + ": " + host->group(path) + " / " + host->label(path));
		any = true;
	}
	if (!any) return;
	markChanged();
	if (playing) {
		playing = false;
		setStatus("Reproducción parada para poner el keyframe");
	}
}

void ofApp::evaluateNodes() {
	if (const gv::Composition* c = openedComp()) drive = gv::evaluateComp(*c, nodeTypes, evalContext());
	else drive = gv::CompDrive();
}

gv::EvalContext ofApp::evalContext() const {
	gv::EvalContext ctx;
	const gv::Composition* c = openComp ? project.comp(openComp) : nullptr;
	ctx.time = float(double(frame) / std::max(project.fps(), 1));
	ctx.seed = c ? c->seed : 1;
	if (c) gv::setupIntegrals(ctx, *c);
	return ctx;
}

//--------------------------------------------------------------
void ofApp::draw() {
	ofBackground(24);
	runDeferred();

	// Valores animados de este fotograma (los que se ven en Propiedades, en los nodos y en el visor).
	applyAnimationNow();
	evaluateNodes();
	std::unique_ptr<gv::AnimHost> animHost = makeAnimHost();
	gv::animUiFrame(&animation(), animHost.get(), frame);
	if (const gv::Composition* c = openedComp()) {
		if (const gv::FluidParams* f = c->fluid(activeFluid)) emitters.setDefaultAngle(f->gravityAngle);
	}

	gui.begin();
	drawMenuBar();
	// El fondo de la zona de paneles solo se ve en las líneas entre ellos: más oscuro, para que se distingan.
	const ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(bg.x * 0.4f, bg.y * 0.4f, bg.z * 0.4f, 1.0f));
	const ImGuiID dockspace = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
	ImGui::PopStyleColor();
	if (!layoutChecked || resetLayout) {
		buildDefaultLayout(dockspace, resetLayout);
		layoutChecked = true;
		resetLayout = false;
	}
	dockNodesPanel(dockspace);
	dockTimelinePanel(dockspace);
	dockProjectPanel(dockspace);
	drawViewer();
	drawNodes();
	drawProject();
	drawProperties();
	drawTimeline();
	drawInfo();
	{
		gv::TimelineEditor::Transport tr = transport();
		const auto setFps = [this](int fps) { changeFps(fps); };
		if (timelineEditor.settingsPopup(timeline(), animation(), tr, setFps)) markChanged();
		applyTransport(tr);
		const std::string msg = timelineEditor.takeMessage();
		if (!msg.empty()) setStatus(msg);
	}
	if (showAbout) {
		ImGui::OpenPopup("Acerca de GonxoVisual");
		showAbout = false;
	}
	if (ImGui::BeginPopupModal("Acerca de GonxoVisual", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::Text("%s %s", gv::kAppName, gv::kVersion);
		ImGui::TextDisabled("Contenido generativo para pantallas LED y luz.");
		ImGui::TextDisabled("openFrameworks %d.%d.%d · Dear ImGui %s", OF_VERSION_MAJOR, OF_VERSION_MINOR, OF_VERSION_PATCH, IMGUI_VERSION);
		if (ImGui::Button("Cerrar", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	drawExportProgress();
	globalShortcuts();

	autoKey();
	gv::AnimUiState& ui = gv::animUi();
	if (ui.changed) {
		ui.changed = false;
		markChanged();
	}
	if (!ui.message.empty()) {
		setStatus(ui.message);
		ui.message.clear();
	}
	commitUndo();
	gui.end();
	animHost.reset();

	// La imagen se pinta en la textura del visor antes de dibujar la interfaz (con lo editado ahora mismo).
	if (!deferred.empty()) runDeferred();
	evaluateNodes();
	if (preview.isAllocated()) {
		if (shownView == ViewFlat) {
			renderFrame(preview, viewCompositor, frame, previewView);
		} else {
			// La composición plana para el visor, como mucho de 2048 de lado (la salida puede ser de 6K).
			const float s = std::min(1.0f, 2048.0f / float(std::max(project.outputWidth, project.outputHeight)));
			const int fw = std::max(16, int(std::lround(project.outputWidth * s)));
			const int fh = std::max(16, int(std::lround(project.outputHeight * s)));
			ensureFbo(viewFlat, fw, fh, GL_RGBA16F);
			if (shownView == ViewEquirect) {
				renderEquirect(preview, viewCompositor, viewFlatCompositor, viewFlat, frame, previewView);
			} else {
				// Esfera: la imagen equirectangular entera, con detalle según el tamaño del visor.
				const int ew = std::clamp(int(std::lround(preview.getHeight() * 4.0f / 256.0f)) * 256, 1024, 4096);
				ensureFbo(viewEq, ew, ew / 2, GL_RGBA);
				renderEquirect(viewEq, viewCompositor, viewFlatCompositor, viewFlat, frame, glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
				const float aspect = float(preview.getWidth()) / std::max(float(preview.getHeight()), 1.0f);
				sphere.drawSphere(viewEq.getTexture(), preview, gv::SphereView::make(sphereCam, aspect), ofFloatColor(0.13f, 0.13f, 0.14f));
			}
		}
	}
	gui.draw();
}

//--------------------------------------------------------------
void ofApp::exit() {
	for (auto& f : job.pending) {
		if (f.valid()) f.wait(); // que terminen de escribirse los PNG
	}
	ofLogNotice("GonxoVisual") << "cerrando";
}

//--------------------------------------------------------------
void ofApp::keyPressed(int key) {
	if (ImGui::GetIO().WantTextInput || job.active) return;
	const bool ctrl = ofGetKeyPressed(OF_KEY_CONTROL);
	if (ctrl && (key == 's' || key == 19)) {
		saveProject(ofGetKeyPressed(OF_KEY_SHIFT));
	} else if (ctrl && (key == 'o' || key == 15)) {
		later([this] { openProject(); });
	} else if (ctrl && (key == 'n' || key == 14)) {
		later([this] { newProject(); });
	}
}

// Atajos que valen en cualquier panel (salvo mientras se escribe un texto o hay una ventana encima).
void ofApp::globalShortcuts() {
	ImGuiIO& io = ImGui::GetIO();
	if (io.WantTextInput || job.active || ImGui::GetTopMostPopupModal()) return;
	// Ctrl+Z / Ctrl+Mayús+Z (o Ctrl+Y).
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
		later([this] { undo(); });
		return;
	}
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y)) {
		later([this] { redo(); });
		return;
	}
	// Ctrl+Espacio: el panel bajo el ratón a pantalla completa, o volver a todos los paneles (como en Blender).
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Space)) {
		const char* p = hoveredPanel();
		if (maximized.empty() && !p) setStatus("Pon el ratón sobre un panel y pulsa Ctrl+Espacio para verlo a pantalla completa");
		else toggleMaximize(p);
		return;
	}
	const gv::Timeline& t = timeline();
	const bool noMods = io.KeyMods == ImGuiMod_None;
	if (ImGui::IsKeyChordPressed(ImGuiKey_Space)) {
		togglePlay();
	} else if (noMods && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) {
		playing = false;
		goToFrame(frame - 1);
	} else if (noMods && ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) {
		playing = false;
		goToFrame(frame + 1);
	} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_LeftArrow)) {
		goToFrame(t.workStart);
	} else if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_RightArrow)) {
		goToFrame(t.workEnd);
	} else if (ImGui::IsKeyChordPressed(ImGuiKey_UpArrow) || ImGui::IsKeyChordPressed(ImGuiKey_K)) {
		// Keyframe siguiente (Blender: flecha arriba; After Effects: K).
		const std::vector<int> keys = animation().keyFrames();
		const auto it = std::upper_bound(keys.begin(), keys.end(), frame);
		if (it != keys.end()) {
			playing = false;
			goToFrame(*it);
		}
	} else if (ImGui::IsKeyChordPressed(ImGuiKey_DownArrow) || ImGui::IsKeyChordPressed(ImGuiKey_J)) {
		const std::vector<int> keys = animation().keyFrames();
		const auto it = std::lower_bound(keys.begin(), keys.end(), frame);
		if (it != keys.begin()) {
			playing = false;
			goToFrame(*(it - 1));
		}
	} else if (ImGui::IsKeyChordPressed(ImGuiKey_R)) {
		// Volver al inicio del área de trabajo; si ya está ahí, la simulación vuelve a empezar.
		if (frame == t.workStart) resetSimulation();
		goToFrame(t.workStart);
	} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_K)) {
		timelineEditor.openSettings();
	} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F12)) {
		startExport(true);
	} else if (ImGui::IsKeyChordPressed(ImGuiKey_F12)) {
		startExport(false);
	}
}

//--------------------------------------------------------------
void ofApp::buildDefaultLayout(ImGuiID dockspace, bool force) {
	ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockspace);
	if (!force && node && node->IsSplitNode()) return; // ya hay una distribución guardada (imgui.ini)
	ImGui::DockBuilderRemoveNode(dockspace);
	ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
	ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
	ImGuiID main = dockspace, right = 0, bottom = 0, info = 0, nodes = 0, projectNode = 0;
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.27f, &right, &main);
	ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.24f, &projectNode, &right);
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.26f, &bottom, &main);
	ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Right, 0.30f, &info, &bottom);
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.45f, &nodes, &main);
	ImGui::DockBuilderDockWindow(kViewer, main);
	ImGui::DockBuilderDockWindow(kNodes, nodes);
	ImGui::DockBuilderDockWindow(kProject, projectNode);
	ImGui::DockBuilderDockWindow(kProps, right);
	ImGui::DockBuilderDockWindow(kTimeline, bottom);
	ImGui::DockBuilderDockWindow(kInfo, info);
	ImGui::DockBuilderFinish(dockspace);
}

// Con una distribución guardada de antes de la v0.4 (sin panel Nodos), el panel se acopla la primera vez
// debajo del visor, como el editor de nodos de Blender. Después se recuerda donde lo deje Gonzalo.
void ofApp::dockNodesPanel(ImGuiID dockspace) {
	if (nodesDocked) return;
	if (ImGui::FindWindowSettingsByID(ImHashStr(kNodes))) {
		nodesDocked = true;
		return;
	}
	ImGuiWindow* viewer = ImGui::FindWindowByName(kViewer);
	if (!viewer) return; // primer fotograma: el visor aún no existe
	nodesDocked = true;
	if (!viewer->DockNode) return; // visor flotante: Nodos aparece flotando
	ImGuiID down = 0, up = 0;
	ImGui::DockBuilderSplitNode(viewer->DockNode->ID, ImGuiDir_Down, 0.45f, &down, &up);
	ImGui::DockBuilderDockWindow(kNodes, down);
	ImGui::DockBuilderFinish(dockspace);
}

// Igual para la línea de tiempo (v0.5): la primera vez se acopla abajo, a la izquierda de Información.
void ofApp::dockTimelinePanel(ImGuiID dockspace) {
	if (timelineDocked) return;
	if (ImGui::FindWindowSettingsByID(ImHashStr(kTimeline))) {
		timelineDocked = true;
		return;
	}
	ImGuiWindow* info = ImGui::FindWindowByName(kInfo);
	if (!info) return; // primer fotograma: Información aún no existe
	timelineDocked = true;
	if (!info->DockNode) return;
	ImGuiID left = 0, right = 0;
	ImGui::DockBuilderSplitNode(info->DockNode->ID, ImGuiDir_Left, 0.70f, &left, &right);
	ImGui::DockBuilderDockWindow(kTimeline, left);
	ImGui::DockBuilderFinish(dockspace);
}

// Y para el panel Proyecto (v0.7): la primera vez, encima de Propiedades, como en After Effects.
void ofApp::dockProjectPanel(ImGuiID dockspace) {
	if (projectDocked) return;
	if (ImGui::FindWindowSettingsByID(ImHashStr(kProject))) {
		projectDocked = true;
		return;
	}
	ImGuiWindow* props = ImGui::FindWindowByName(kProps);
	if (!props) return; // primer fotograma: Propiedades aún no existe
	projectDocked = true;
	if (!props->DockNode) return;
	ImGuiID up = 0, down = 0;
	ImGui::DockBuilderSplitNode(props->DockNode->ID, ImGuiDir_Up, 0.26f, &up, &down);
	ImGui::DockBuilderDockWindow(kProject, up);
	ImGui::DockBuilderFinish(dockspace);
}

// Panel maximizado (Ctrl+Espacio, como en Blender): se dibuja en una ventana propia que ocupa toda la zona de
// paneles. Los demás paneles no se dibujan; ImGui guarda su hueco y vuelven a su sitio al salir.
bool ofApp::beginPanel(const char* name, ImGuiWindowFlags flags) {
	if (maximized != name) return ImGui::Begin(name, nullptr, flags);
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->WorkPos);
	ImGui::SetNextWindowSize(vp->WorkSize);
	const std::string title = std::string(name) + "   (Ctrl+Espacio: volver a todos los paneles)###maximizado";
	return ImGui::Begin(title.c_str(), nullptr, flags | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
}

void ofApp::toggleMaximize(const char* name) {
	if (!maximized.empty() || !name) {
		maximized.clear();
	} else {
		maximized = name;
		setStatus(std::string(name) + " a pantalla completa. Ctrl+Espacio (o Ventana) vuelve a todos los paneles.");
	}
}

//--------------------------------------------------------------
void ofApp::drawMenuBar() {
	if (!ImGui::BeginMainMenuBar()) return;
	gv::Composition* c = openedComp();
	if (ImGui::BeginMenu("Archivo")) {
		if (ImGui::MenuItem("Nuevo", "Ctrl+N")) later([this] { newProject(); });
		if (ImGui::BeginMenu("Nuevo desde ejemplo")) {
			if (ImGui::MenuItem("Tinta y disparos")) later([this] { newProject(true); });
			tooltip("Tinta luminosa sobre negro, un disparo de color nuevo cada segundo y paredes cerradas.");
			ImGui::EndMenu();
		}
		if (ImGui::MenuItem("Abrir...", "Ctrl+O")) later([this] { openProject(); });
		if (ImGui::MenuItem("Guardar", "Ctrl+S")) saveProject(false);
		if (ImGui::MenuItem("Guardar como...", "Ctrl+Mayús+S")) saveProject(true);
		ImGui::Separator();
		if (ImGui::MenuItem("Importar composición...")) later([this] { importComposition(); });
		tooltip("Añade al proyecto una composición guardada como archivo (.gonxocomp).");
		if (ImGui::MenuItem("Guardar composición como archivo...", nullptr, false, c != nullptr)) {
			const uint32_t id = openComp;
			later([this, id] { saveCompositionAs(id); });
		}
		tooltip("Guarda la composición abierta en un archivo .gonxocomp, para usarla en otro proyecto.");
		ImGui::Separator();
		if (ImGui::MenuItem("Salir")) ofExit();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Editar")) {
		if (ImGui::MenuItem("Deshacer", "Ctrl+Z", false, pendingEdit || !undoStack.empty())) later([this] { undo(); });
		if (ImGui::MenuItem("Rehacer", "Ctrl+Mayús+Z", false, !redoStack.empty())) later([this] { redo(); });
		ImGui::Separator();
		const bool sel = c && emitters.hasSelection(c->emitters);
		if (ImGui::MenuItem("Duplicar emisor", "Mayús+D", false, sel) && emitters.duplicateSelected(c->emitters)) markChanged();
		if (ImGui::MenuItem("Borrar emisor", "X", false, sel) && emitters.deleteSelected(c->emitters)) markChanged();
		if (ImGui::MenuItem("Ocultar emisor", "H", false, sel) && emitters.hideSelected(c->emitters)) markChanged();
		if (ImGui::MenuItem("Mostrar ocultos", "Alt+H", false, c != nullptr) && emitters.revealAll(c->emitters)) markChanged();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Composición")) {
		if (ImGui::MenuItem("Composición general", nullptr, generalOpen())) later([this] { openComposition(0); });
		for (const auto& comp : project.comps) {
			const uint32_t id = comp.id;
			if (ImGui::MenuItem(comp.name.c_str(), nullptr, openComp == id)) later([this, id] { openComposition(id); });
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Nueva composición")) later([this] { newComposition(false); });
		if (ImGui::MenuItem("Nueva desde «Tinta y disparos»")) later([this] { newComposition(true); });
		if (ImGui::MenuItem("Añadir a la composición general", nullptr, false, c != nullptr)) {
			const uint32_t id = openComp;
			const auto it = compFrames.find(0);
			const int at = it == compFrames.end() ? 0 : it->second;
			later([this, id, at] { addLayer(id, at); });
		}
		tooltip("Pone la composición abierta como una capa de la composición general, en el fotograma de su cabezal.");
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Render")) {
		const std::string what = "Exporta lo abierto: " + openName();
		ImGui::TextDisabled("%s", what.c_str());
		if (ImGui::MenuItem("Exportar fotograma actual", "F12")) startExport(false);
		if (ImGui::MenuItem("Exportar secuencia PNG", "Ctrl+F12")) startExport(true);
		ImGui::Separator();
		if (ImGui::MenuItem("Abrir carpeta de exportación")) {
			if (!gv::ensureFolder(exportFolder()) || !gv::openFolder(exportFolder())) setStatus("No se pudo abrir " + exportFolder(), true);
		}
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Reproducción")) {
		if (ImGui::MenuItem(playing ? "Parar" : "Reproducir", "Espacio")) togglePlay();
		if (ImGui::MenuItem("Ir al inicio", "R")) {
			if (frame == timeline().workStart) resetSimulation();
			goToFrame(timeline().workStart);
		}
		if (ImGui::MenuItem("Fotograma anterior", "Izquierda")) goToFrame(frame - 1);
		if (ImGui::MenuItem("Fotograma siguiente", "Derecha")) goToFrame(frame + 1);
		ImGui::Separator();
		if (ImGui::MenuItem("Ajustes de la línea de tiempo...", "Ctrl+K")) timelineEditor.openSettings();
		if (ImGui::MenuItem("Bucle", nullptr, timeline().loop)) {
			timeline().loop = !timeline().loop;
			markChanged();
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Nueva variación", nullptr, false, c != nullptr)) newVariation();
		tooltip("Cambia la semilla de la composición abierta: las gotas y los disparos salen distintos (la animación no cambia).");
		ImGui::EndMenu();
	}
	// Ventana, como en Blender y After Effects: paneles a pantalla completa y distribución.
	if (ImGui::BeginMenu("Ventana")) {
		ImGui::TextDisabled("Pantalla completa (Ctrl+Espacio con el ratón encima)");
		for (const char* p : kPanels) {
			if (ImGui::MenuItem(p, nullptr, maximized == p)) {
				if (maximized == p) maximized.clear();
				else maximized = p;
			}
		}
		if (ImGui::MenuItem("Ver todos los paneles", "Ctrl+Espacio", false, !maximized.empty())) maximized.clear();
		ImGui::Separator();
		if (ImGui::MenuItem("Restablecer distribución")) {
			maximized.clear();
			resetLayout = true;
			setStatus("Paneles colocados como al principio");
		}
		tooltip("Vuelve a colocar los paneles como al principio.\n"
			"Para hacer un panel más grande o más pequeño, arrastra la línea oscura que lo separa del de al lado.");
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Ayuda")) {
		if (ImGui::MenuItem("Acerca de GonxoVisual")) showAbout = true;
		ImGui::EndMenu();
	}
	ImGui::EndMainMenuBar();
}

//--------------------------------------------------------------
void ofApp::drawViewer() {
	if (panelHidden(kViewer)) return;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	const bool open = beginPanel(kViewer, ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleVar();
	if (!open) {
		ImGui::End();
		return;
	}
	gv::Composition* comp = openedComp();
	const float aspect = outputAspect();
	ImGuiIO& io = ImGui::GetIO();
	const float fbs = io.DisplayFramebufferScale.x > 0 ? io.DisplayFramebufferScale.x : 1.0f;
	const bool eqOut = equirectOutput();

	// Cabecera del visor, como en Blender: composición, menú Añadir, zoom y, a la derecha, Overlays.
	if (ImGui::BeginMenuBar()) {
		// Qué composición se ve (como las pestañas de composición de After Effects).
		const std::string current = openName();
		ImGui::SetNextItemWidth(std::floor(ImGui::GetFontSize() * 10.0f));
		if (ImGui::BeginCombo("##composicion", current.c_str())) {
			if (ImGui::Selectable("Composición general", generalOpen())) later([this] { openComposition(0); });
			for (const auto& c : project.comps) {
				const uint32_t id = c.id;
				if (ImGui::Selectable(c.name.c_str(), openComp == id)) later([this, id] { openComposition(id); });
			}
			ImGui::EndCombo();
		}
		tooltip("La composición que se ve, se edita y se exporta. También: doble clic en el panel Proyecto.");
		if (ImGui::BeginMenu("Añadir")) {
			if (comp) {
				if (emitters.addMenuItems(comp->emitters, { 0.5f, 0.5f }, aspect)) markChanged();
			} else {
				ImGui::TextDisabled("Capa (desde el fotograma actual)");
				for (const auto& c : project.comps) {
					const uint32_t id = c.id;
					const int at = frame;
					if (ImGui::MenuItem(c.name.c_str())) later([this, id, at] { addLayer(id, at); });
				}
			}
			ImGui::EndMenu();
		}
		// Salida equirectangular: plana, como imagen 2:1 o en la esfera.
		if (eqOut) {
			const char* views[] = { "Plano", "Equirectangular", "Esfera" };
			ImGui::SetNextItemWidth(std::ceil(ImGui::CalcTextSize("Equirectangular").x + ImGui::GetFrameHeight()
				+ ImGui::GetStyle().FramePadding.x * 2.0f));
			if (ImGui::Combo("##vista", &viewMode, views, 3)) viewFit = true;
			tooltip("Cómo se ve la Salida equirectangular en el visor:\n"
				"Plano: la composición tal cual, como siempre.\n"
				"Equirectangular: la imagen 2:1 que se exporta (la que entiende el servidor de la esfera).\n"
				"Esfera: puesta en una esfera en 3D, como se verá. Botón central: girar · rueda: acercar · Inicio: volver.\n"
				"Los emisores se mueven y se editan en las tres (clic, G, Mayús+A, X, I...).");
			if (viewMode == ViewSphere) {
				ImGui::MenuItem("Desde dentro", nullptr, &sphereCam.inside);
				tooltip("Desde fuera: como una pantalla esférica vista desde la sala.\n"
					"Desde dentro: como un vídeo 360° o una cúpula; se mira alrededor con el botón central.");
			}
		}
		// Zoom, como la lista de ampliación de After Effects (en la Esfera, la rueda acerca la cámara).
		char zoomLabel[32];
		if (viewFit) std::snprintf(zoomLabel, sizeof(zoomLabel), "Ajustar");
		else std::snprintf(zoomLabel, sizeof(zoomLabel), "%.0f %%", viewScale * fbs * 100.0f);
		ImGui::SetNextItemWidth(std::floor(ImGui::GetFontSize() * 6.0f));
		if (eqOut && viewMode == ViewSphere) {
			// sin zoom de imagen
		} else if (ImGui::BeginCombo("##zoom", zoomLabel)) {
			if (ImGui::Selectable("Ajustar", viewFit)) viewFit = true;
			for (int pct : { 25, 50, 100, 200, 400 }) {
				char item[16];
				std::snprintf(item, sizeof(item), "%d %%", pct);
				const bool sel = !viewFit && std::abs(viewScale * fbs * 100.0f - float(pct)) < 0.5f;
				if (ImGui::Selectable(item, sel)) {
					if (viewFit) viewCenter = glm::vec2(0.5f);
					viewFit = false;
					viewScale = float(pct) / 100.0f / fbs;
				}
			}
			ImGui::EndCombo();
		}
		if (!(eqOut && viewMode == ViewSphere)) {
			tooltip("Zoom del visor (100 % = un píxel de la salida por píxel de pantalla).\n"
				"Rueda: acercar o alejar hacia el ratón · botón central: mover la imagen · Inicio: ajustar al panel");
		}
		const char* ov = "Overlays";
		const float w = ImGui::CalcTextSize(ov).x + ImGui::GetStyle().ItemSpacing.x * 2.0f;
		ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - w - 8.0f));
		ImGui::MenuItem(ov, nullptr, &showOverlays);
		tooltip("Muestra u oculta los emisores dibujados encima de la imagen (Mayús+Alt+Z).");
		ImGui::EndMenuBar();
	}

	// Lo que se ve: sin Salida equirectangular, siempre la imagen plana.
	shownView = eqOut ? viewMode : ViewFlat;
	const glm::ivec2 eqSize = equirectSize();
	const float outW = shownView == ViewEquirect ? float(eqSize.x) : float(project.outputWidth);
	const float outH = shownView == ViewEquirect ? float(eqSize.y) : float(project.outputHeight);

	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const ImVec2 content = ImGui::GetCursorScreenPos();
	const float fitScale = std::max(std::min(avail.x / outW, avail.y / outH), 1e-4f);
	const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
	const ImVec2 mouse = io.MousePos;
	const bool overContent = mouse.x >= content.x && mouse.y >= content.y && mouse.x < content.x + avail.x && mouse.y < content.y + avail.y;

	// Rectángulo de la imagen entera en pantalla (con zoom puede salirse del panel). En la Esfera, el visor entero.
	ImVec2 size, imageMin;
	if (shownView == ViewSphere) {
		imageMin = ImVec2(std::floor(content.x), std::floor(content.y));
		size = ImVec2(std::max(std::floor(avail.x), 4.0f), std::max(std::floor(avail.y), 4.0f));
		viewPanning = false;
		// Rueda: acercar (desde fuera) o abrir y cerrar el campo de visión (desde dentro).
		if (hovered && overContent && io.MouseWheel != 0.0f && !ImGui::IsAnyItemActive() && !emitters.busy()) {
			if (sphereCam.inside) {
				sphereCam.fov = std::clamp(sphereCam.fov * std::pow(0.9f, io.MouseWheel), 20.0f, 140.0f);
			} else {
				sphereCam.distance = std::clamp(1.0f + (sphereCam.distance - 1.0f) * std::pow(0.85f, io.MouseWheel), 1.15f, 12.0f);
			}
		}
		// Botón central: girar alrededor de la esfera (desde fuera) o mirar alrededor (desde dentro). Lo que hay bajo
		// el ratón lo sigue, como al arrastrar la esfera con la mano.
		if (hovered && overContent && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) sphereOrbiting = true;
		if (sphereOrbiting) {
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
				sphereOrbiting = false;
			} else {
				const float k = sphereCam.inside ? sphereCam.fov / std::max(size.y, 50.0f) : 0.3f;
				sphereCam.yaw = std::fmod(sphereCam.yaw + (sphereCam.inside ? 1.0f : -1.0f) * io.MouseDelta.x * k, 360.0f);
				sphereCam.pitch = std::clamp(sphereCam.pitch + io.MouseDelta.y * k, -89.0f, 89.0f);
			}
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		}
		if (hovered && !io.WantTextInput && ImGui::IsKeyChordPressed(ImGuiKey_Home)) {
			const bool inside = sphereCam.inside;
			sphereCam = gv::SphereCamera();
			sphereCam.inside = inside;
		}
	} else {
		sphereOrbiting = false;
		const auto layout = [&]() {
			const float s = viewFit ? fitScale : viewScale;
			size = ImVec2(std::max(std::floor(outW * s), 4.0f), std::max(std::floor(outH * s), 4.0f));
			if (viewFit) {
				imageMin = ImVec2(std::floor(content.x + (avail.x - size.x) * 0.5f), std::floor(content.y + (avail.y - size.y) * 0.5f));
			} else {
				imageMin = ImVec2(std::floor(content.x + avail.x * 0.5f - viewCenter.x * size.x),
					std::floor(content.y + avail.y * 0.5f - viewCenter.y * size.y));
			}
		};
		// Pasa de «Ajustar» a un zoom fijo que se ve igual, para acercar o mover desde ahí.
		const auto leaveFit = [&]() {
			if (!viewFit) return;
			viewScale = fitScale;
			viewCenter = glm::vec2(0.5f);
			viewFit = false;
			layout();
		};
		layout();

		// Rueda: zoom hacia el ratón (el punto de la imagen bajo el ratón se queda quieto).
		if (hovered && overContent && io.MouseWheel != 0.0f && !ImGui::IsAnyItemActive() && !emitters.busy()) {
			leaveFit();
			const glm::vec2 q((mouse.x - imageMin.x) / size.x, (mouse.y - imageMin.y) / size.y);
			const float s = std::clamp(viewScale * std::pow(1.25f, io.MouseWheel), 0.01f, 32.0f / fbs);
			const glm::vec2 newSize(outW * s, outH * s);
			const glm::vec2 newMin(mouse.x - q.x * newSize.x, mouse.y - q.y * newSize.y);
			viewCenter = (glm::vec2(content.x + avail.x * 0.5f, content.y + avail.y * 0.5f) - newMin) / newSize;
			viewScale = s;
		}
		// Botón central: mover la imagen.
		if (hovered && overContent && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) viewPanning = true;
		if (viewPanning) {
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
				viewPanning = false;
			} else if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) {
				leaveFit();
				viewCenter -= glm::vec2(io.MouseDelta.x / size.x, io.MouseDelta.y / size.y);
			}
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		}
		if (hovered && !io.WantTextInput && ImGui::IsKeyChordPressed(ImGuiKey_Home)) viewFit = true;
		viewCenter = glm::clamp(viewCenter, glm::vec2(0.0f), glm::vec2(1.0f));
		layout();
	}

	// Solo se dibuja la parte visible, a la resolución de la pantalla: con zoom no pierde nitidez.
	const ImVec2 visMin(std::max(imageMin.x, content.x), std::max(imageMin.y, content.y));
	const ImVec2 visMax(std::min(imageMin.x + size.x, content.x + avail.x), std::min(imageMin.y + size.y, content.y + avail.y));
	ImDrawList* dl = ImGui::GetWindowDrawList();
	if (visMax.x - visMin.x >= 1.0f && visMax.y - visMin.y >= 1.0f) {
		const float u0 = (visMin.x - imageMin.x) / size.x, u1 = (visMax.x - imageMin.x) / size.x;
		const float v0 = (visMin.y - imageMin.y) / size.y, v1 = (visMax.y - imageMin.y) / size.y;
		previewView = glm::vec4(u0, 1.0f - v1, u1 - u0, v1 - v0); // la textura tiene y hacia arriba
		const glm::ivec2 want(std::clamp(int(std::ceil((visMax.x - visMin.x) * fbs)), 16, 8192),
			std::clamp(int(std::ceil((visMax.y - visMin.y) * fbs)), 16, 8192));
		if (!preview.isAllocated() || std::abs(want.x - viewerSize.x) > 2 || std::abs(want.y - viewerSize.y) > 2) {
			ofFboSettings s;
			s.width = want.x;
			s.height = want.y;
			s.internalformat = GL_RGBA;
			s.textureTarget = GL_TEXTURE_2D;
			s.useDepth = false;
			s.numSamples = 0;
			preview.allocate(s);
			viewerSize = want;
		}
		const ImTextureID tex = (ImTextureID)(uintptr_t)preview.getTexture().getTextureData().textureID;
		dl->AddImage(tex, visMin, visMax, ImVec2(0, 1), ImVec2(1, 0));
	}
	const auto centerText = [&](const char* msg) {
		const ImVec2 ts = ImGui::CalcTextSize(msg);
		dl->AddText(ImVec2(content.x + (avail.x - ts.x) * 0.5f, content.y + avail.y * 0.5f - ts.y), IM_COL32(230, 230, 230, 220), msg);
	};
	if (comp && drive.root < 0) {
		centerText("La Salida no tiene imagen: en el panel Nodos, conecta Fluido > Imagen con Salida > Imagen");
	} else if (!comp && project.general.layers.empty()) {
		centerText("Composición general vacía: arrastra una composición desde el panel Proyecto hasta aquí");
	}

	// Composición arrastrada desde el panel Proyecto: capa nueva en el fotograma actual de la general.
	ImGui::SetCursorScreenPos(content);
	ImGui::Dummy(avail);
	if (ImGui::BeginDragDropTarget()) {
		if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("GV_COMP")) {
			if (p->DataSize == int(sizeof(uint32_t))) {
				const uint32_t id = *static_cast<const uint32_t*>(p->Data);
				const auto it = compFrames.find(0);
				const int at = generalOpen() ? frame : (it == compFrames.end() ? 0 : it->second);
				later([this, id, at] { addLayer(id, at); });
			}
		}
		ImGui::EndDragDropTarget();
	}

	if (comp) {
		// Dónde se ve cada punto de la composición: en la imagen tal cual, en la equirectangular o en la esfera.
		const gv::ViewMap map = viewerMap(imageMin, size);
		const ImVec2 imageMax(imageMin.x + size.x, imageMin.y + size.y);
		// Trayectoria del emisor seleccionado (debajo de los gizmos).
		if (showOverlays) drawMotionPath(*comp, map, imageMin, imageMax);
		const bool canEdit = hovered && !viewPanning && !sphereOrbiting;
		// Recorrido pluma seleccionado: su trazo se edita en el visor, como con la Pluma de After Effects. Se queda con
		// los clics sobre la imagen (va antes que los emisores, que mientras tanto no se tocan).
		gv::Node* pen = showOverlays ? activePenNode(*comp) : nullptr;
		if (pen) {
			if (penEditor.update(*pen, map, outputAspect(), imageMin, size, canEdit)) markChanged();
			const std::string msg = penEditor.takeMessage();
			if (!msg.empty()) setStatus(msg);
			if (penEditor.takeExit()) nodeEditor.clearSelection();
		}
		// Emisores: gizmos, clics y atajos (Mayús+A, G, Mayús+D, X, H, Alt+H) con el ratón sobre el visor.
		if (emitters.viewer(comp->emitters, imageMin, size, canEdit && !pen, showOverlays, shownView == ViewFlat ? nullptr : &map)) markChanged();
		if (pen) {
			// Encima de los emisores: el trazo, sus puntos y dónde va ahora (lo que dan las salidas del nodo).
			gv::CompNodeHost host(*comp, emitters, outputAspect(), activeFluid);
			gv::NodeEval ev(comp->graph, nodeTypes, evalContext(), &host);
			gv::PenSample marker;
			marker.valid = !gv::readPenPath(*pen).points.empty();
			marker.pos = { ev.output(*pen, 0).x, ev.output(*pen, 1).x };
			marker.angle = ev.output(*pen, 2).x;
			const ImVec2 clipMin(std::max(imageMin.x, content.x), std::max(imageMin.y, content.y));
			const ImVec2 clipMax(std::min(imageMax.x, content.x + avail.x), std::min(imageMax.y, content.y + avail.y));
			penEditor.draw(*pen, map, clipMin, clipMax, marker);
		}
		// I: keyframe de posición del emisor seleccionado (Alt+I lo quita), como I en el visor de Blender.
		if (hovered && !pen && !io.WantTextInput && !emitters.busy()) {
			const bool add = ImGui::IsKeyChordPressed(ImGuiKey_I);
			const bool remove = ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_I);
			if (add || remove) {
				const uint32_t seed = emitters.selectedSeed(comp->emitters);
				if (!seed) {
					setStatus("Selecciona un emisor en el visor para ponerle un keyframe de posición (I)");
				} else {
					gv::CompAnimHost host(*comp);
					bool any = false;
					for (const char* key : { "x", "y" }) {
						const std::string path = gv::emitterPath(seed, key);
						gv::NodeValue v;
						if (add && host.read(path, v)) {
							comp->animation.setKey(path, frame, v);
							any = true;
						} else if (remove) {
							any |= comp->animation.removeKey(path, frame);
						}
					}
					if (any) {
						markChanged();
						const std::string who = host.group(gv::emitterPath(seed, "x"));
						setStatus((add ? "Keyframe de posición en el fotograma " : "Keyframe de posición quitado del fotograma ")
							+ ofToString(frame) + ": " + who);
					}
				}
			}
		}
	}
	if (hovered && !io.WantTextInput && ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_Z)) {
		showOverlays = !showOverlays;
	}

	// Datos superpuestos en la esquina, como el visor de Blender.
	const std::string outSize = eqOut ? ofToString(eqSize.x) + " x " + ofToString(eqSize.y) + " equirectangular"
	                                  : ofToString(project.outputWidth) + " x " + ofToString(project.outputHeight);
	const std::string overlay = openName() + "  ·  " + outSize + "  ·  fotograma " + ofToString(frame) + "  ·  "
		+ ofToString(int(ofGetFrameRate())) + " fps";
	dl->AddText(ImVec2(content.x + 10, content.y + 6), IM_COL32(220, 220, 220, 200), overlay.c_str());
	if (calculating() && !job.active) {
		char buf[96];
		std::snprintf(buf, sizeof(buf), "Calculando... hasta el fotograma %d", frame);
		dl->AddText(ImVec2(content.x + 10, content.y + 8 + ImGui::GetFontSize()), IM_COL32(255, 190, 80, 255), buf);
	}
	ImGui::End();
}

// Trayectoria del emisor seleccionado, como el trazado de movimiento de After Effects: una línea con un punto por
// fotograma del área de trabajo (puntos más separados = va más rápido) y un cuadrado en cada keyframe de posición.
// Solo si se mueve: keyframes o nodos en su posición, o el Recorrido de una Cometa. Se calcula poco a poco (unos
// milisegundos por fotograma de la interfaz) y se guarda hasta que cambia algo del proyecto.
gv::ViewMap ofApp::viewerMap(const ImVec2& imageMin, const ImVec2& size) const {
	gv::ViewMap m;
	const float aspect = outputAspect();
	const glm::vec2 o(imageMin.x, imageMin.y), z(std::max(size.x, 1.0f), std::max(size.y, 1.0f));
	m.aspect = aspect;
	if (shownView == ViewFlat) {
		m.toScreen = [o, z](const glm::vec2& n, glm::vec2& s) {
			s = { o.x + n.x * z.x, o.y + (1.0f - n.y) * z.y };
			return true;
		};
		m.toFlat = [o, z](const glm::vec2& s, glm::vec2& n) {
			n = { (s.x - o.x) / z.x, 1.0f - (s.y - o.y) / z.y };
			return true;
		};
		return m;
	}
	const gv::SphereSettings sph = drive.sphere;
	// Envolver 360° con todos los Fluidos con los bordes unidos: los emisores pasan por la costura de atrás.
	bool allWrap = true;
	if (const gv::Composition* c = project.comp(openComp)) {
		for (const auto& f : c->fluids) allWrap = allWrap && f.wrapX;
	}
	m.wrapX = sph.shape == gv::SphereSettings::Wrap && allWrap;
	if (shownView == ViewEquirect) {
		m.maxJump = z.x * 0.5f;
		m.toScreen = [sph, aspect, o, z](const glm::vec2& n, glm::vec2& s) {
			glm::vec3 d;
			if (!gv::flatToSphere(sph, aspect, n, d)) return false;
			const glm::vec2 uv = gv::dirToEquirect(d);
			s = { o.x + uv.x * z.x, o.y + (1.0f - uv.y) * z.y };
			return true;
		};
		m.toFlat = [sph, aspect, o, z](const glm::vec2& s, glm::vec2& n) {
			glm::vec2 uv((s.x - o.x) / z.x, 1.0f - (s.y - o.y) / z.y);
			if (uv.y < 0.0f || uv.y > 1.0f) return false;
			uv.x -= std::floor(uv.x);
			return gv::sphereToFlat(sph, aspect, gv::equirectToDir(uv), n);
		};
		return m;
	}
	const gv::SphereView v = gv::SphereView::make(sphereCam, z.x / z.y);
	m.toScreen = [sph, aspect, o, z, v](const glm::vec2& n, glm::vec2& s) {
		glm::vec3 d;
		glm::vec2 q;
		if (!gv::flatToSphere(sph, aspect, n, d) || !v.project(d, q)) return false;
		s = o + q * z;
		return true;
	};
	m.toFlat = [sph, aspect, o, z, v](const glm::vec2& s, glm::vec2& n) {
		glm::vec3 d;
		return v.pick((s - o) / z, d) && gv::sphereToFlat(sph, aspect, d, n);
	};
	return m;
}

void ofApp::drawMotionPath(const gv::Composition& c, const gv::ViewMap& map, const ImVec2& clipMin, const ImVec2& clipMax) {
	MotionPath& mp = motionPath;
	const uint32_t seed = emitters.selectedSeed(c.emitters);
	const gv::Emitter* sel = nullptr;
	for (const auto& e : c.emitters) {
		if (e.seed == seed) sel = &e;
	}
	const auto moving = [&](const char* key) {
		return c.animation.animated(gv::emitterPath(seed, key)) || drive.emitterIsDriven(seed, key);
	};
	const bool comet = sel && sel->mode == gv::Emitter::Comet;
	const bool moves = sel && sel->enabled
		&& (moving("x") || moving("y") || (comet && (sel->wanderAmount > 0.0f || moving("wanderAmount"))));
	if (!moves) {
		mp = MotionPath();
		return;
	}
	const gv::Timeline& t = c.timeline;
	const int first = t.workStart, last = std::max(t.workEnd, t.workStart);
	const int step = std::max(1, (last - first + 600) / 600); // como mucho unos 600 puntos
	const float aspect = outputAspect();
	if (mp.comp != c.id || mp.seed != seed || mp.first != first || mp.last != last || mp.aspect != aspect) {
		mp = MotionPath();
		mp.comp = c.id;
		mp.seed = seed;
		mp.first = first;
		mp.last = last;
		mp.step = step;
		mp.aspect = aspect;
		mp.edits = editCount;
	} else if (mp.edits != editCount) {
		// Algo cambió: se calcula de nuevo, enseñando la de antes mientras tanto.
		mp.edits = editCount;
		mp.building.clear();
		mp.next = first;
	}
	if (mp.next < first) mp.next = first;
	const bool wasBuilding = mp.next <= last;
	const uint64_t start = ofGetElapsedTimeMicros();
	while (mp.next <= last && ofGetElapsedTimeMicros() - start < 3000) {
		const gv::CompDrive d = gv::compDriveAt(c, nodeTypes, mp.next);
		glm::vec2 p = mp.building.empty() ? sel->a : mp.building.back();
		if (const gv::Emitter* e = d.emitter(seed)) {
			p = e->type == gv::Emitter::Line ? (e->a + e->b) * 0.5f : e->a;
			if (e->mode == gv::Emitter::Comet) {
				// El Recorrido va con el tiempo de la simulación (la Velocidad del Fluido al que va).
				float speed = 1.0f;
				const auto it = d.emitterFluids.find(seed);
				if (it != d.emitterFluids.end() && !it->second.empty()) {
					if (const gv::FluidLive* f = d.fluid(it->second.front())) speed = f->params.speed;
				}
				p = gv::cometPosition(*e, float(t.seconds(mp.next)) * speed, aspect);
			}
		}
		mp.building.push_back(p);
		mp.next += step;
	}
	if (wasBuilding && mp.next > last) mp.points = mp.building;
	const std::vector<glm::vec2>& pts = mp.points.empty() ? mp.building : mp.points;
	if (pts.size() < 2) return;

	// En la esfera, la línea se corta donde queda detrás; en la vista equirectangular, en la costura.
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->PushClipRect(clipMin, clipMax, true);
	for (const auto& run : gv::mapPolyline(map, pts)) {
		dl->AddPolyline(run.data(), int(run.size()), IM_COL32(0, 0, 0, 110), ImDrawFlags_None, 3.0f);
		dl->AddPolyline(run.data(), int(run.size()), IM_COL32(255, 160, 50, 170), ImDrawFlags_None, 1.2f);
	}
	std::vector<glm::vec2> s(pts.size());
	std::vector<char> seen(pts.size(), 0);
	for (size_t i = 0; i < pts.size(); ++i) {
		seen[i] = map.toScreen(pts[i], s[i]) ? 1 : 0;
		if (seen[i]) dl->AddCircleFilled(ImVec2(s[i].x, s[i].y), 1.6f, IM_COL32(255, 255, 255, 170));
	}
	// Keyframes de posición: un cuadrado, como en After Effects.
	std::set<int> keys;
	for (const char* key : { "x", "y" }) {
		if (const gv::Track* tr = c.animation.track(gv::emitterPath(seed, key))) {
			for (const auto& k : tr->keys) keys.insert(k.frame);
		}
	}
	for (int f : keys) {
		if (f < first || f > last) continue;
		const int i = std::min(int(std::lround(double(f - first) / step)), int(s.size()) - 1);
		if (!seen[i]) continue;
		const ImVec2 p(s[i].x, s[i].y);
		dl->AddRectFilled(ImVec2(p.x - 4.5f, p.y - 4.5f), ImVec2(p.x + 4.5f, p.y + 4.5f), IM_COL32(0, 0, 0, 140));
		dl->AddRect(ImVec2(p.x - 3.5f, p.y - 3.5f), ImVec2(p.x + 3.5f, p.y + 3.5f), IM_COL32(255, 160, 50, 255), 0.0f, 0, 1.5f);
	}
	dl->PopClipRect();
}

//--------------------------------------------------------------
void ofApp::drawNodes() {
	if (!nodesDocked || panelHidden(kNodes)) return; // hasta saber dónde acoplarlo (ver dockNodesPanel)
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	const bool open = beginPanel(kNodes, ImGuiWindowFlags_MenuBar);
	ImGui::PopStyleVar();
	if (!open) {
		ImGui::End();
		return;
	}
	gv::Composition* c = openedComp();
	if (!c) {
		if (ImGui::BeginMenuBar()) {
			ImGui::TextDisabled("Composición general");
			ImGui::EndMenuBar();
		}
		const char* msg = "La composición general no tiene nodos: está hecha de capas (panel Línea de tiempo).\n"
			"Para ver los nodos de una composición, haz doble clic en ella (panel Proyecto) o en su capa.";
		const ImVec2 avail = ImGui::GetContentRegionAvail();
		const ImVec2 ts = ImGui::CalcTextSize(msg);
		ImGui::SetCursorPos(ImVec2(std::max((avail.x - ts.x) * 0.5f, 8.0f), ImGui::GetCursorPosY() + std::max((avail.y - ts.y) * 0.45f, 8.0f)));
		ImGui::TextDisabled("%s", msg);
		ImGui::End();
		return;
	}
	gv::CompNodeHost host(*c, emitters, outputAspect(), activeFluid);
	host.frame = frame;
	if (ImGui::BeginMenuBar()) {
		nodeEditor.menuBar(c->graph, nodeTypes, host);
		ImGui::TextDisabled("· %s", c->name.c_str());
		ImGui::EndMenuBar();
	}
	if (nodeEditor.draw(c->graph, nodeTypes, host, evalContext())) markChanged();
	std::string msg = nodeEditor.takeMessage();
	if (!msg.empty()) setStatus(msg);
	if (!host.message.empty()) setStatus(host.message);
	ImGui::End();
}

//--------------------------------------------------------------
void ofApp::drawTimeline() {
	if (!timelineDocked || panelHidden(kTimeline)) return; // hasta saber dónde acoplarla (ver dockTimelinePanel)
	const bool open = beginPanel(kTimeline, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	if (!open) {
		ImGui::End();
		return;
	}
	std::unique_ptr<gv::AnimHost> host = makeAnimHost();
	gv::TimelineEditor::Transport tr = transport();
	gv::TimelineEditor::Layers layers;
	if (generalOpen()) {
		layers.list = &project.general.layers;
		layers.duration = [this](uint32_t comp) {
			const gv::Composition* c = project.comp(comp);
			return c ? c->timeline.duration : 1;
		};
		layers.selected = selectedLayer;
	}
	if (timelineEditor.draw(timeline(), animation(), *host, tr, generalOpen() ? &layers : nullptr)) markChanged();
	applyTransport(tr);
	if (generalOpen()) {
		selectedLayer = layers.selected;
		if (layers.openComp) {
			const uint32_t id = layers.openComp;
			later([this, id] { openComposition(id); });
		}
		if (layers.dropComp) {
			const uint32_t id = layers.dropComp;
			const int at = layers.dropFrame;
			later([this, id, at] { addLayer(id, at); });
		}
		if (layers.deleteLayer) {
			const uint32_t id = layers.deleteLayer;
			later([this, id] {
				const gv::Layer* l = project.general.layer(id);
				if (!l) return;
				setStatus("Capa «" + l->name + "» borrada (Ctrl+Z la recupera)");
				project.removeLayer(id);
				markChanged();
			});
		}
	}
	const std::string msg = timelineEditor.takeMessage();
	if (!msg.empty()) setStatus(msg);
	ImGui::End();
}
