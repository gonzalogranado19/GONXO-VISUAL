#include "ofApp.h"
#include "core/Ui.h"
#include "core/Version.h"
#include "core/nodes/CoreNodes.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cstdint>

namespace {

const char* kViewer = "Visor";
const char* kNodes = "Nodos";
const char* kProps = "Propiedades";
const char* kInfo = "Información";

using gv::help;

struct OutputPreset {
	const char* label;
	int w, h;
};
const OutputPreset kOutputPresets[] = {
	{ "1920 x 1080 (Full HD)", 1920, 1080 },
	{ "1080 x 1920 (vertical)", 1080, 1920 },
	{ "3840 x 2160 (4K)", 3840, 2160 },
	{ "6144 x 3456 (6K 16:9)", 6144, 3456 },
	{ "5760 x 1080 (3 x Full HD)", 5760, 1080 },
};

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

	// Tipos de nodo: los de control (núcleo) y los del módulo de fluidos.
	nodeTypes.add(gv::coreNodeTypes());
	nodeTypes.add(gv::fluidNodeTypes());
	gv::syncFluidGraph(project.graph, project.fluid);
	emitters.setDrive(&drive);

	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	if (!fluid.setup(project.outputWidth, project.outputHeight, project.fluid.quality)) {
		setStatus(fluid.lastError(), true);
	}
	fluid.reset(project.fluid.seed);
	evaluateNodes();
	clearUndo();
	lastFrameMs = ofGetElapsedTimeMillis();
	updateTitle();
	setStatus("Listo. En el visor: Mayús+A añadir emisor · G mover · X borrar · Ctrl+Z deshacer · Espacio pausa");
	setStatus("Panel Nodos: Mayús+A añade un Oscilador u otro nodo; arrastra de un conector a otro para conectarlos");
}

//--------------------------------------------------------------
void ofApp::update() {
	const uint64_t now = ofGetElapsedTimeMillis();
	float dt = float(now - lastFrameMs) / 1000.0f;
	lastFrameMs = now;
	dt = std::min(dt, 1.0f / 30.0f);
	if (!paused) sceneTime += dt;
	evaluateNodes();
	if (!paused) fluid.update(dt * drive.live.speed, drive.live);
}

void ofApp::evaluateNodes() {
	drive = gv::evaluateFluid(project.graph, nodeTypes, project.fluid, evalContext());
}

gv::EvalContext ofApp::evalContext() const {
	gv::EvalContext ctx;
	ctx.time = sceneTime;
	ctx.seed = project.fluid.seed;
	return ctx;
}

// Lo que llega al nodo Salida: el fluido, o negro si no tiene imagen conectada.
void ofApp::renderOutput(ofFbo& target) {
	if (drive.imageConnected) {
		fluid.render(target, drive.live);
		return;
	}
	target.begin();
	ofClear(0, 0, 0, 255);
	target.end();
}

//--------------------------------------------------------------
void ofApp::draw() {
	ofBackground(24);

	gui.begin();
	drawMenuBar();
	const ImGuiID dockspace = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
	if (!layoutChecked) {
		buildDefaultLayout(dockspace);
		layoutChecked = true;
	}
	dockNodesPanel(dockspace);
	drawViewer();
	drawNodes();
	drawProperties();
	drawInfo();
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

	// Ctrl+Z / Ctrl+Mayús+Z (o Ctrl+Y) en cualquier panel, salvo mientras se escribe un texto.
	if (!ImGui::GetIO().WantTextInput) {
		if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) undo();
		else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y)) redo();
	}
	commitUndo();
	gui.end();

	// El fluido se pinta en la textura del visor antes de dibujar la interfaz.
	if (preview.isAllocated()) renderOutput(preview);
	gui.draw();
}

//--------------------------------------------------------------
void ofApp::exit() {
	ofLogNotice("GonxoVisual") << "cerrando";
}

//--------------------------------------------------------------
void ofApp::keyPressed(int key) {
	if (ImGui::GetIO().WantTextInput) return;
	const bool ctrl = ofGetKeyPressed(OF_KEY_CONTROL);
	if (ctrl && (key == 's' || key == 19)) {
		saveProject(ofGetKeyPressed(OF_KEY_SHIFT));
	} else if (ctrl && (key == 'o' || key == 15)) {
		openProject();
	} else if (ctrl && (key == 'n' || key == 14)) {
		newProject();
	} else if (key == ' ') {
		paused = !paused;
	} else if (key == 'r' || key == 'R') {
		resetSimulation();
	}
}

//--------------------------------------------------------------
void ofApp::buildDefaultLayout(ImGuiID dockspace) {
	ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockspace);
	if (node && node->IsSplitNode()) return; // ya hay una distribución guardada (imgui.ini)
	ImGui::DockBuilderRemoveNode(dockspace);
	ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
	ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
	ImGuiID main = dockspace, right = 0, bottom = 0, nodes = 0;
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.27f, &right, &main);
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.18f, &bottom, &main);
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.45f, &nodes, &main);
	ImGui::DockBuilderDockWindow(kViewer, main);
	ImGui::DockBuilderDockWindow(kNodes, nodes);
	ImGui::DockBuilderDockWindow(kProps, right);
	ImGui::DockBuilderDockWindow(kInfo, bottom);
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

//--------------------------------------------------------------
void ofApp::drawMenuBar() {
	if (!ImGui::BeginMainMenuBar()) return;
	if (ImGui::BeginMenu("Archivo")) {
		if (ImGui::MenuItem("Nuevo", "Ctrl+N")) newProject();
		if (ImGui::BeginMenu("Nuevo desde ejemplo")) {
			if (ImGui::MenuItem("Tinta y disparos")) newProject(true);
			if (ImGui::BeginItemTooltip()) {
				ImGui::TextUnformatted("Tinta luminosa sobre negro, un disparo de color nuevo cada segundo y paredes cerradas.");
				ImGui::EndTooltip();
			}
			ImGui::EndMenu();
		}
		if (ImGui::MenuItem("Abrir...", "Ctrl+O")) openProject();
		if (ImGui::MenuItem("Guardar", "Ctrl+S")) saveProject(false);
		if (ImGui::MenuItem("Guardar como...", "Ctrl+Mayús+S")) saveProject(true);
		ImGui::Separator();
		if (ImGui::MenuItem("Salir")) ofExit();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Editar")) {
		if (ImGui::MenuItem("Deshacer", "Ctrl+Z", false, pendingEdit || !undoStack.empty())) undo();
		if (ImGui::MenuItem("Rehacer", "Ctrl+Mayús+Z", false, !redoStack.empty())) redo();
		ImGui::Separator();
		const bool sel = emitters.hasSelection(project.fluid);
		if (ImGui::MenuItem("Duplicar emisor", "Mayús+D", false, sel) && emitters.duplicateSelected(project.fluid)) markChanged();
		if (ImGui::MenuItem("Borrar emisor", "X", false, sel) && emitters.deleteSelected(project.fluid)) markChanged();
		if (ImGui::MenuItem("Ocultar emisor", "H", false, sel) && emitters.hideSelected(project.fluid)) markChanged();
		if (ImGui::MenuItem("Mostrar ocultos", "Alt+H") && emitters.revealAll(project.fluid)) markChanged();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Render")) {
		if (ImGui::MenuItem("Exportar fotograma PNG")) exportFrame();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Simulación")) {
		if (ImGui::MenuItem(paused ? "Continuar" : "Pausa", "Espacio")) paused = !paused;
		if (ImGui::MenuItem("Reiniciar", "R")) resetSimulation();
		if (ImGui::MenuItem("Nueva variación")) {
			project.fluid.seed = 1 + uint32_t(ofRandom(9999));
			markChanged();
			resetSimulation();
		}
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
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	const bool open = ImGui::Begin(kViewer, nullptr, ImGuiWindowFlags_MenuBar);
	ImGui::PopStyleVar();
	if (!open) {
		ImGui::End();
		return;
	}
	const float aspect = outputAspect();

	// Cabecera del visor, como en Blender: menú Añadir y, a la derecha, el interruptor de Overlays.
	if (ImGui::BeginMenuBar()) {
		if (ImGui::BeginMenu("Añadir")) {
			if (emitters.addMenuItems(project.fluid, { 0.5f, 0.5f }, aspect)) markChanged();
			ImGui::EndMenu();
		}
		const char* ov = "Overlays";
		const float w = ImGui::CalcTextSize(ov).x + ImGui::GetStyle().ItemSpacing.x * 2.0f;
		ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - w - 8.0f));
		ImGui::MenuItem(ov, nullptr, &showOverlays);
		if (ImGui::BeginItemTooltip()) {
			ImGui::TextUnformatted("Muestra u oculta los emisores dibujados encima de la imagen (Mayús+Alt+Z).");
			ImGui::EndTooltip();
		}
		ImGui::EndMenuBar();
	}

	const ImVec2 avail = ImGui::GetContentRegionAvail();
	ImVec2 size = avail;
	if (size.x / std::max(size.y, 1.0f) > aspect) size.x = size.y * aspect;
	else size.y = size.x / aspect;
	size.x = std::floor(std::max(size.x, 16.0f));
	size.y = std::floor(std::max(size.y, 16.0f));

	// La textura del visor sigue el tamaño del panel (nunca mayor que la salida).
	const float scale = ImGui::GetIO().DisplayFramebufferScale.x > 0 ? ImGui::GetIO().DisplayFramebufferScale.x : 1.0f;
	glm::ivec2 want(int(std::min(size.x * scale, float(project.outputWidth))), int(std::min(size.y * scale, float(project.outputHeight))));
	if (!preview.isAllocated() || std::abs(want.x - viewerSize.x) > 2 || std::abs(want.y - viewerSize.y) > 2) {
		ofFboSettings s;
		s.width = std::max(want.x, 16);
		s.height = std::max(want.y, 16);
		s.internalformat = GL_RGBA;
		s.textureTarget = GL_TEXTURE_2D;
		s.useDepth = false;
		s.numSamples = 0;
		preview.allocate(s);
		viewerSize = want;
	}

	const ImVec2 content = ImGui::GetCursorScreenPos();
	const ImVec2 imageMin(std::floor(content.x + (avail.x - size.x) * 0.5f), std::floor(content.y + (avail.y - size.y) * 0.5f));
	const ImTextureID tex = (ImTextureID)(uintptr_t)preview.getTexture().getTextureData().textureID;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddImage(tex, imageMin, ImVec2(imageMin.x + size.x, imageMin.y + size.y), ImVec2(0, 1), ImVec2(1, 0));
	if (!drive.imageConnected) {
		const char* msg = "La Salida no tiene imagen: en el panel Nodos, conecta Fluido › Imagen con Salida › Imagen";
		const ImVec2 ts = ImGui::CalcTextSize(msg);
		dl->AddText(ImVec2(imageMin.x + (size.x - ts.x) * 0.5f, imageMin.y + size.y * 0.5f - ts.y), IM_COL32(230, 230, 230, 220), msg);
	}

	// Emisores: gizmos, clics y atajos (Mayús+A, G, Mayús+D, X, H, Alt+H) con el ratón sobre el visor.
	const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
	if (emitters.viewer(project.fluid, imageMin, size, hovered, showOverlays)) markChanged();
	if (hovered && !ImGui::GetIO().WantTextInput && ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_Z)) {
		showOverlays = !showOverlays;
	}

	// Datos superpuestos en la esquina, como el visor de Blender.
	const std::string overlay = ofToString(project.outputWidth) + " x " + ofToString(project.outputHeight)
		+ "  ·  " + ofToString(int(ofGetFrameRate())) + " fps" + (paused ? "  ·  PAUSA" : "");
	dl->AddText(ImVec2(content.x + 10, content.y + 6), IM_COL32(220, 220, 220, 200), overlay.c_str());
	ImGui::End();
}

//--------------------------------------------------------------
void ofApp::drawNodes() {
	if (!nodesDocked) return; // hasta saber dónde acoplarlo (ver dockNodesPanel)
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	const bool open = ImGui::Begin(kNodes, nullptr, ImGuiWindowFlags_MenuBar);
	ImGui::PopStyleVar();
	if (!open) {
		ImGui::End();
		return;
	}
	gv::FluidNodeHost host(project.fluid, emitters, outputAspect());
	if (ImGui::BeginMenuBar()) {
		nodeEditor.menuBar(project.graph, nodeTypes, host);
		ImGui::EndMenuBar();
	}
	if (nodeEditor.draw(project.graph, nodeTypes, host, evalContext())) markChanged();
	const std::string msg = nodeEditor.takeMessage();
	if (!msg.empty()) setStatus(msg);
	ImGui::End();
}

//--------------------------------------------------------------
void ofApp::drawProperties() {
	if (!ImGui::Begin(kProps)) {
		ImGui::End();
		return;
	}
	gv::FluidParams& f = project.fluid;
	bool changed = false;
	ImGui::PushItemWidth(-ImGui::GetFontSize() * 9.0f);

	if (ImGui::CollapsingHeader("Estilo", ImGuiTreeNodeFlags_DefaultOpen)) {
		const auto& pals = gv::fluidPalettes();
		// Todos los botones con el ancho del nombre más largo.
		float buttonW = ImGui::GetFontSize() * 7.0f;
		for (const auto& pal : pals) {
			buttonW = std::max(buttonW, ImGui::CalcTextSize(pal.name.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f);
		}
		for (int i = 0; i < int(pals.size()); ++i) {
			if (i % 3) ImGui::SameLine();
			const bool sel = f.palette == i;
			if (sel) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
			if (ImGui::Button(pals[i].name.c_str(), ImVec2(buttonW, 0))) {
				f.palette = i;
				f.mainColor = pals[i].c2;
				f.background = pals[i].bg;
				f.metal = pals[i].metal;
				f.glow = pals[i].glow;
				changed = true;
			}
			if (sel) ImGui::PopStyleColor();
		}
		changed |= gv::fluidParamWidget("mainColor", f, drive);
		changed |= gv::fluidParamWidget("background", f, drive);
	}

	if (ImGui::CollapsingHeader("Emisores", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= emitters.panel(f, outputAspect());
	}

	// Los parámetros con cable en el panel Nodos se ven morados, con el valor de cada momento.
	if (ImGui::CollapsingHeader("Gravedad", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= gv::fluidParamWidget("gravityAngle", f, drive);
		changed |= gv::fluidParamWidget("gravity", f, drive);
		changed |= ImGui::Checkbox("Paredes cerradas", &f.closedWalls);
		help("El líquido no sale de la imagen: choca, resbala por los bordes y se desvanece poco a poco. "
			"Así el color se acumula en el marco, bueno para el ambilight.");
	}

	if (ImGui::CollapsingHeader("Movimiento", ImGuiTreeNodeFlags_DefaultOpen)) {
		for (const char* key : { "speed", "viscosity", "curl", "fade" }) changed |= gv::fluidParamWidget(key, f, drive);
	}

	if (ImGui::CollapsingHeader("Superficie")) {
		const auto& pals = gv::fluidPalettes();
		const bool inkStyle = pals[std::clamp(f.palette, 0, int(pals.size()) - 1)].emissive > 0.5f;
		if (inkStyle) {
			for (const char* key : { "inkGain", "inkRelief" }) changed |= gv::fluidParamWidget(key, f, drive);
		} else {
			for (const char* key : { "shine", "relief", "edge", "metal", "shadow" }) changed |= gv::fluidParamWidget(key, f, drive);
		}
		const char* qualities[] = { "Normal", "Alta", "Máxima", "Ultra" };
		if (ImGui::Combo("Calidad", &f.quality, qualities, 4)) {
			changed = true;
			applyOutputSize();
		}
		help("Resolución de la simulación. Cuanto más alta, remolinos más finos y más trabajo para la tarjeta gráfica.");
	}

	if (ImGui::CollapsingHeader("Resplandor")) {
		for (const char* key : { "glow", "glowRadius", "glowThreshold" }) changed |= gv::fluidParamWidget(key, f, drive);
	}

	if (ImGui::CollapsingHeader("Salida", ImGuiTreeNodeFlags_DefaultOpen)) {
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
		ImGui::Spacing();
		if (ImGui::Button("Exportar fotograma PNG", ImVec2(-1, 0))) exportFrame();
		ImGui::TextDisabled("Se guarda en la carpeta data/renders");
	}

	if (ImGui::CollapsingHeader("Simulación", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Button(paused ? "Continuar" : "Pausa")) paused = !paused;
		ImGui::SameLine();
		if (ImGui::Button("Reiniciar")) resetSimulation();
		ImGui::SameLine();
		if (ImGui::Button("Nueva variación")) {
			f.seed = 1 + uint32_t(ofRandom(9999));
			changed = true;
			resetSimulation();
		}
		ImGui::TextDisabled("Variación #%u", f.seed);
	}

	ImGui::PopItemWidth();
	if (changed) markChanged();
	ImGui::End();
}

//--------------------------------------------------------------
void ofApp::drawInfo() {
	if (!ImGui::Begin(kInfo)) {
		ImGui::End();
		return;
	}
	const glm::ivec2 s = fluid.simSize(), d = fluid.dyeSize();
	ImGui::TextDisabled("%s %s  ·  simulación %dx%d  ·  tinta %dx%d  ·  visor %dx%d  ·  %.0f fps  ·  tiempo %.1f s",
		gv::kAppName, gv::kVersion, s.x, s.y, d.x, d.y, viewerSize.x, viewerSize.y, ofGetFrameRate(), sceneTime);
	ImGui::Separator();
	ImGui::BeginChild("mensajes");
	for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
		if (it->error) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", it->text.c_str());
		else ImGui::TextUnformatted(it->text.c_str());
	}
	ImGui::EndChild();
	ImGui::End();
}

//--------------------------------------------------------------
void ofApp::setStatus(const std::string& text, bool isError) {
	messages.push_back({ ofGetTimestampString("%H:%M:%S") + "  " + text, isError });
	while (messages.size() > 200) messages.pop_front();
	if (isError) ofLogError("GonxoVisual") << text;
	else ofLogNotice("GonxoVisual") << text;
}

void ofApp::markChanged() {
	pendingEdit = true;
	if (!dirty) {
		dirty = true;
		updateTitle();
	}
}

//--------------------------------------------------------------
void ofApp::commitUndo(bool force) {
	// Emisores añadidos o borrados en el visor: su nodo se crea o se borra en el mismo paso de deshacer.
	if (gv::syncFluidGraph(project.graph, project.fluid)) markChanged();
	if (!pendingEdit) return;
	// Esperar a que termine la edición (arrastre, deslizador, texto, mover con G).
	if (!force && (ImGui::IsAnyItemActive() || emitters.busy() || nodeEditor.busy())) return;
	pendingEdit = false;
	if (gv::projectToJson(project) == gv::projectToJson(undoBase)) return; // no cambió nada
	undoStack.push_back(undoBase);
	while (undoStack.size() > 100) undoStack.pop_front();
	redoStack.clear();
	undoBase = project;
}

void ofApp::undo() {
	commitUndo(true);
	if (undoStack.empty()) {
		setStatus("No hay nada que deshacer");
		return;
	}
	redoStack.push_back(project);
	const gv::ProjectData state = undoStack.back();
	undoStack.pop_back();
	restoreState(state);
	setStatus("Deshacer");
}

void ofApp::redo() {
	commitUndo(true);
	if (redoStack.empty()) {
		setStatus("No hay nada que rehacer");
		return;
	}
	undoStack.push_back(project);
	const gv::ProjectData state = redoStack.back();
	redoStack.pop_back();
	restoreState(state);
	setStatus("Rehacer");
}

void ofApp::restoreState(const gv::ProjectData& state) {
	const gv::ProjectData old = project;
	project = state;
	undoBase = state;
	pendingEdit = false;
	emitters.reset(project.fluid);
	nodeEditor.reset(false);
	dirty = true;
	updateTitle();
	if (old.outputWidth != state.outputWidth || old.outputHeight != state.outputHeight || old.fluid.quality != state.fluid.quality) {
		pendingW = project.outputWidth;
		pendingH = project.outputHeight;
		applyOutputSize();
	} else if (old.fluid.seed != state.fluid.seed) {
		resetSimulation();
	}
}

void ofApp::clearUndo() {
	undoStack.clear();
	redoStack.clear();
	undoBase = project;
	pendingEdit = false;
}

float ofApp::outputAspect() const {
	return float(std::max(project.outputWidth, 1)) / float(std::max(project.outputHeight, 1));
}

void ofApp::updateTitle() {
	std::string name = projectPath.empty() ? "Sin título" : ofFilePath::getFileName(projectPath);
	ofSetWindowTitle(std::string(gv::kAppName) + " " + gv::kVersion + " - " + name + (dirty ? " *" : ""));
}

void ofApp::resetSimulation() {
	fluid.reset(project.fluid.seed);
	sceneTime = 0.0f; // los osciladores y aleatorios vuelven a empezar
}

void ofApp::applyOutputSize() {
	if (!fluid.setup(project.outputWidth, project.outputHeight, project.fluid.quality)) {
		setStatus(fluid.lastError(), true);
		return;
	}
	resetSimulation();
	viewerSize = { 0, 0 };
	setStatus("Salida " + ofToString(project.outputWidth) + " x " + ofToString(project.outputHeight));
}

//--------------------------------------------------------------
void ofApp::newProject(bool inkShotsExample) {
	project = gv::ProjectData();
	if (inkShotsExample) project.fluid = gv::inkShotsExample(outputAspect());
	gv::syncFluidGraph(project.graph, project.fluid);
	emitters.reset(project.fluid);
	nodeEditor.reset(true);
	projectPath.clear();
	dirty = false;
	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	applyOutputSize();
	clearUndo();
	updateTitle();
	setStatus(inkShotsExample ? "Proyecto nuevo desde el ejemplo «Tinta y disparos»" : "Proyecto nuevo");
}

void ofApp::openProject() {
	ofFileDialogResult r = ofSystemLoadDialog("Abrir proyecto de GonxoVisual");
	if (!r.bSuccess) return;
	gv::ProjectData loaded;
	std::string error;
	if (!gv::loadProject(r.getPath(), loaded, error)) {
		setStatus(error, true);
		return;
	}
	project = loaded;
	emitters.reset(project.fluid);
	nodeEditor.reset(true);
	projectPath = r.getPath();
	dirty = false;
	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	applyOutputSize();
	clearUndo();
	updateTitle();
	setStatus("Abierto " + projectPath);
}

void ofApp::saveProject(bool saveAs) {
	std::string path = projectPath;
	if (saveAs || path.empty()) {
		ofFileDialogResult r = ofSystemSaveDialog("proyecto.gonxo", "Guardar proyecto de GonxoVisual");
		if (!r.bSuccess) return;
		path = r.getPath();
		if (ofFilePath::getFileExt(path) != "gonxo") path += ".gonxo";
	}
	std::string error;
	if (!gv::saveProject(path, project, error)) {
		setStatus(error, true);
		return;
	}
	projectPath = path;
	dirty = false;
	updateTitle();
	setStatus("Guardado " + projectPath);
}

//--------------------------------------------------------------
void ofApp::exportFrame() {
	GLint maxSize = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
	if (project.outputWidth > maxSize || project.outputHeight > maxSize) {
		setStatus("La tarjeta gráfica no admite " + ofToString(project.outputWidth) + " x " + ofToString(project.outputHeight)
			+ " (máximo " + ofToString(maxSize) + ")", true);
		return;
	}
	ofFboSettings s;
	s.width = project.outputWidth;
	s.height = project.outputHeight;
	s.internalformat = GL_RGBA;
	s.textureTarget = GL_TEXTURE_2D;
	s.useDepth = false;
	s.numSamples = 0;
	ofFbo out;
	out.allocate(s);
	if (!drive.imageConnected) setStatus("Aviso: la Salida no tiene imagen conectada (panel Nodos); el PNG sale negro", true);
	renderOutput(out);
	ofPixels px;
	out.readToPixels(px);
	px.mirror(true, false); // OpenGL guarda las filas de abajo arriba
	px.setNumChannels(3);
	ofDirectory::createDirectory(ofToDataPath("renders"), false, true);
	const std::string file = "renders/gonxo_" + ofGetTimestampString("%Y%m%d_%H%M%S") + "_"
		+ ofToString(project.outputWidth) + "x" + ofToString(project.outputHeight) + ".png";
	if (ofSaveImage(px, file)) setStatus("Exportado " + ofToDataPath(file, true));
	else setStatus("No se pudo guardar " + file, true);
}
