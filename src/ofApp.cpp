#include "ofApp.h"
#include "core/Ui.h"
#include "core/Version.h"
#include "core/WinFiles.h"
#include "core/anim/AnimUi.h"
#include "core/nodes/CoreNodes.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <thread>

namespace {

const char* kViewer = "Visor";
const char* kNodes = "Nodos";
const char* kProps = "Propiedades";
const char* kInfo = "Información";
const char* kTimeline = "Línea de tiempo";
const char* kExporting = "Exportando###exportando";
const char* const kPanels[] = { kViewer, kNodes, kProps, kTimeline, kInfo };

// Panel que hay bajo el ratón (o nullptr). Sube desde la ventana bajo el ratón (puede ser una hija del panel).
const char* hoveredPanel() {
	for (ImGuiWindow* w = GImGui->HoveredWindow; w; w = w->ParentWindow) {
		for (const char* p : kPanels) {
			if (std::strcmp(w->Name, p) == 0) return p;
		}
	}
	return nullptr;
}

using gv::help;
using gv::tooltip;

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

// Sangría de una sección de Propiedades: deja el hueco de los rombos de keyframe.
struct Gutter {
	Gutter() { ImGui::Indent(gv::animGutter()); }
	~Gutter() { ImGui::Unindent(gv::animGutter()); }
};

// Nombre de archivo válido en Windows (sin \ / : * ? " < > |).
std::string safeName(std::string s) {
	for (char& c : s) {
		if (std::strchr("<>:\"/\\|?*", c) || static_cast<unsigned char>(c) < 32) c = '_';
	}
	while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
	while (!s.empty() && s.front() == ' ') s.erase(s.begin());
	return s.empty() ? std::string("gonxo") : s;
}

bool sameValue(const gv::NodeValue& a, const gv::NodeValue& b) {
	for (int i = 0; i < 3; ++i) {
		if (std::abs(a[i] - b[i]) > 1e-6f * std::max(1.0f, std::abs(a[i]))) return false;
	}
	return true;
}

// nombre_0012.png dentro de la carpeta (rutas UTF-8).
std::string frameFile(const std::string& folder, const std::string& name, int f) {
	char num[16];
	std::snprintf(num, sizeof(num), "_%04d.png", f);
	return gv::pathUtf8(gv::utf8Path(folder) / gv::utf8Path(name + num));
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
	nodeTypes.add(gv::fluidNodeTypes());
	gv::syncFluidGraph(project.graph, project.fluid);
	emitters.setDrive(&drive);

	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	if (!fluid.setup(project.outputWidth, project.outputHeight, project.fluid.quality)) {
		setStatus(fluid.lastError(), true);
	}
	fluid.reset(project.fluid.seed);
	frame = simFrame = 0;
	applyAnimationNow();
	evaluateNodes();
	clearUndo();
	lastFrameMs = ofGetElapsedTimeMillis();
	updateTitle();
	setStatus("Listo. En el visor: Mayús+A añadir emisor · G mover · X borrar · Ctrl+Z deshacer");
	setStatus("Panel Nodos: Mayús+A añade un Oscilador u otro nodo; arrastra de un conector a otro para conectarlos");
	setStatus("Línea de tiempo: Espacio reproduce o para · Izquierda/Derecha fotograma a fotograma · "
		"rombo (o I) junto a un parámetro: keyframe · Ctrl+F12 exporta la secuencia PNG");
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
		const double step = 1.0 / std::max(project.timeline.fps, 1);
		if (playClock >= step) {
			playClock = std::min(playClock - step, step);
			advanceFrame();
		}
	} else {
		playClock = 0.0;
	}
	stepSimulation(25.0);
}

// Parámetros en un instante: los del proyecto con la animación de ese momento y lo que mueven los nodos.
gv::FluidDrive ofApp::driveAt(double f) const {
	gv::FluidParams p = project.fluid;
	gv::FluidAnimHost host(p);
	gv::applyAnimation(project.animation, host, f);
	gv::EvalContext ctx;
	ctx.time = float(f / std::max(project.timeline.fps, 1));
	ctx.seed = project.fluid.seed;
	return gv::evaluateFluid(project.graph, nodeTypes, p, ctx);
}

// Del fotograma f al f + 1, en subpasos de 1/60 s como mucho. Cada subpaso usa la animación y los nodos de
// su instante: el mismo fotograma sale siempre igual.
void ofApp::simulateFrame(int f) {
	const int fps = std::max(project.timeline.fps, 1);
	const int n = std::max(1, int(std::ceil(60.0 / fps)));
	const float dt = 1.0f / float(fps * n);
	for (int k = 0; k < n; ++k) {
		const gv::FluidDrive d = driveAt(f + double(k) / n);
		fluid.update(dt * d.live.speed, d.live);
	}
}

// Lleva la simulación hasta el fotograma actual. Ir hacia atrás obliga a empezar desde el 0; si hay muchos
// fotogramas que calcular se reparten entre varias vueltas (budgetMs cada una) y el visor dice «Calculando…».
void ofApp::stepSimulation(double budgetMs) {
	if (simFrame > frame) resetSimulation();
	if (simFrame == frame) return;
	const uint64_t start = ofGetElapsedTimeMicros();
	while (simFrame < frame) {
		simulateFrame(simFrame);
		++simFrame;
		if (simFrame < frame) {
			glFinish(); // medir de verdad lo que tarda la tarjeta
			if (double(ofGetElapsedTimeMicros() - start) / 1000.0 > budgetMs) break;
		}
	}
}

void ofApp::advanceFrame() {
	const gv::Timeline& t = project.timeline;
	if (frame >= t.workEnd) {
		if (t.loop) frame = t.workStart;
		else playing = false;
	} else {
		frame = std::min(frame + 1, t.lastFrame());
	}
}

void ofApp::goToFrame(int f) {
	frame = std::clamp(f, 0, project.timeline.lastFrame());
}

void ofApp::togglePlay() {
	playing = !playing;
	playClock = 0.0;
	const gv::Timeline& t = project.timeline;
	// Como After Effects: fuera del área de trabajo (o al final) empieza desde su inicio.
	if (playing && (frame >= t.workEnd || frame < t.workStart)) frame = t.workStart;
}

gv::TimelineEditor::Transport ofApp::transport() const {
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
	frame = std::clamp(frame, 0, project.timeline.lastFrame());
	gv::FluidAnimHost host(project.fluid);
	gv::applyAnimation(project.animation, host, frame);
	applied.clear();
	for (const auto& t : project.animation.tracks) {
		gv::NodeValue v;
		if (host.read(t.path, v)) applied[t.path] = v;
	}
}

// Como en After Effects: cambiar un parámetro que ya está animado crea (o actualiza) su keyframe en el
// fotograma actual. También al mover en el visor un emisor con la posición animada.
void ofApp::autoKey() {
	if (job.active || applied.empty()) return;
	gv::FluidAnimHost host(project.fluid);
	bool any = false;
	for (const auto& entry : applied) {
		const std::string& path = entry.first;
		gv::NodeValue now;
		if (!project.animation.animated(path) || !host.read(path, now) || sameValue(now, entry.second)) continue;
		const bool isNew = !project.animation.hasKey(path, frame);
		project.animation.setKey(path, frame, now);
		if (isNew) setStatus("Keyframe en el fotograma " + ofToString(frame) + ": " + host.group(path) + " / " + host.label(path));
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
	drive = gv::evaluateFluid(project.graph, nodeTypes, project.fluid, evalContext());
}

gv::EvalContext ofApp::evalContext() const {
	gv::EvalContext ctx;
	ctx.time = float(project.timeline.seconds(frame));
	ctx.seed = project.fluid.seed;
	return ctx;
}

// Lo que llega al nodo Salida: el fluido, o negro si no tiene imagen conectada.
void ofApp::renderOutput(ofFbo& target, const gv::FluidDrive& d, const glm::vec4& view) {
	if (d.imageConnected) {
		fluid.render(target, d.live, view);
		return;
	}
	target.begin();
	ofClear(0, 0, 0, 255);
	target.end();
}

//--------------------------------------------------------------
void ofApp::draw() {
	ofBackground(24);

	// Valores animados de este fotograma (los que se ven en Propiedades, en los nodos y en el visor).
	applyAnimationNow();
	evaluateNodes();
	gv::FluidAnimHost animHost(project.fluid);
	gv::animUiFrame(&project.animation, &animHost, frame);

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
	drawViewer();
	drawNodes();
	drawProperties();
	drawTimeline();
	drawInfo();
	{
		gv::TimelineEditor::Transport tr = transport();
		if (timelineEditor.settingsPopup(project.timeline, project.animation, tr)) markChanged();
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

	// El fluido se pinta en la textura del visor antes de dibujar la interfaz (con lo editado ahora mismo).
	evaluateNodes();
	if (preview.isAllocated()) renderOutput(preview, drive, previewView);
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
		openProject();
	} else if (ctrl && (key == 'n' || key == 14)) {
		newProject();
	}
}

// Atajos que valen en cualquier panel (salvo mientras se escribe un texto o hay una ventana encima).
void ofApp::globalShortcuts() {
	ImGuiIO& io = ImGui::GetIO();
	if (io.WantTextInput || job.active || ImGui::GetTopMostPopupModal()) return;
	// Ctrl+Z / Ctrl+Mayús+Z (o Ctrl+Y).
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
		undo();
		return;
	}
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y)) {
		redo();
		return;
	}
	// Ctrl+Espacio: el panel bajo el ratón a pantalla completa, o volver a todos los paneles (como en Blender).
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Space)) {
		const char* p = hoveredPanel();
		if (maximized.empty() && !p) setStatus("Pon el ratón sobre un panel y pulsa Ctrl+Espacio para verlo a pantalla completa");
		else toggleMaximize(p);
		return;
	}
	const gv::Timeline& t = project.timeline;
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
		const std::vector<int> keys = project.animation.keyFrames();
		const auto it = std::upper_bound(keys.begin(), keys.end(), frame);
		if (it != keys.end()) {
			playing = false;
			goToFrame(*it);
		}
	} else if (ImGui::IsKeyChordPressed(ImGuiKey_DownArrow) || ImGui::IsKeyChordPressed(ImGuiKey_J)) {
		const std::vector<int> keys = project.animation.keyFrames();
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
	ImGuiID main = dockspace, right = 0, bottom = 0, info = 0, nodes = 0;
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.27f, &right, &main);
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.26f, &bottom, &main);
	ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Right, 0.30f, &info, &bottom);
	ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.45f, &nodes, &main);
	ImGui::DockBuilderDockWindow(kViewer, main);
	ImGui::DockBuilderDockWindow(kNodes, nodes);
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
	if (ImGui::BeginMenu("Archivo")) {
		if (ImGui::MenuItem("Nuevo", "Ctrl+N")) newProject();
		if (ImGui::BeginMenu("Nuevo desde ejemplo")) {
			if (ImGui::MenuItem("Tinta y disparos")) newProject(true);
			tooltip("Tinta luminosa sobre negro, un disparo de color nuevo cada segundo y paredes cerradas.");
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
			if (frame == project.timeline.workStart) resetSimulation();
			goToFrame(project.timeline.workStart);
		}
		if (ImGui::MenuItem("Fotograma anterior", "Izquierda")) goToFrame(frame - 1);
		if (ImGui::MenuItem("Fotograma siguiente", "Derecha")) goToFrame(frame + 1);
		ImGui::Separator();
		if (ImGui::MenuItem("Ajustes de la línea de tiempo...", "Ctrl+K")) timelineEditor.openSettings();
		if (ImGui::MenuItem("Bucle", nullptr, project.timeline.loop)) {
			project.timeline.loop = !project.timeline.loop;
			markChanged();
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Nueva variación")) {
			project.fluid.seed = 1 + uint32_t(ofRandom(9999));
			markChanged();
			resetSimulation();
		}
		tooltip("Cambia la semilla: las gotas y los disparos salen distintos (la animación no cambia).");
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
	const float aspect = outputAspect();
	ImGuiIO& io = ImGui::GetIO();
	const float fbs = io.DisplayFramebufferScale.x > 0 ? io.DisplayFramebufferScale.x : 1.0f;
	const float outW = float(project.outputWidth), outH = float(project.outputHeight);

	// Cabecera del visor, como en Blender: menú Añadir, zoom y, a la derecha, el interruptor de Overlays.
	if (ImGui::BeginMenuBar()) {
		if (ImGui::BeginMenu("Añadir")) {
			if (emitters.addMenuItems(project.fluid, { 0.5f, 0.5f }, aspect)) markChanged();
			ImGui::EndMenu();
		}
		// Zoom, como la lista de ampliación de After Effects.
		char zoomLabel[32];
		if (viewFit) std::snprintf(zoomLabel, sizeof(zoomLabel), "Ajustar");
		else std::snprintf(zoomLabel, sizeof(zoomLabel), "%.0f %%", viewScale * fbs * 100.0f);
		ImGui::SetNextItemWidth(std::floor(ImGui::GetFontSize() * 6.0f));
		if (ImGui::BeginCombo("##zoom", zoomLabel)) {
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
		tooltip("Zoom del visor (100 % = un píxel de la salida por píxel de pantalla).\n"
			"Rueda: acercar o alejar hacia el ratón · botón central: mover la imagen · Inicio: ajustar al panel");
		const char* ov = "Overlays";
		const float w = ImGui::CalcTextSize(ov).x + ImGui::GetStyle().ItemSpacing.x * 2.0f;
		ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - w - 8.0f));
		ImGui::MenuItem(ov, nullptr, &showOverlays);
		tooltip("Muestra u oculta los emisores dibujados encima de la imagen (Mayús+Alt+Z).");
		ImGui::EndMenuBar();
	}

	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const ImVec2 content = ImGui::GetCursorScreenPos();
	const float fitScale = std::max(std::min(avail.x / outW, avail.y / outH), 1e-4f);
	const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
	const ImVec2 mouse = io.MousePos;
	const bool overContent = mouse.x >= content.x && mouse.y >= content.y && mouse.x < content.x + avail.x && mouse.y < content.y + avail.y;

	// Rectángulo de la imagen entera en pantalla (con zoom puede salirse del panel).
	ImVec2 size, imageMin;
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
	if (!drive.imageConnected) {
		const char* msg = "La Salida no tiene imagen: en el panel Nodos, conecta Fluido > Imagen con Salida > Imagen";
		const ImVec2 ts = ImGui::CalcTextSize(msg);
		dl->AddText(ImVec2(content.x + (avail.x - ts.x) * 0.5f, content.y + avail.y * 0.5f - ts.y), IM_COL32(230, 230, 230, 220), msg);
	}

	// Emisores: gizmos, clics y atajos (Mayús+A, G, Mayús+D, X, H, Alt+H) con el ratón sobre el visor.
	if (emitters.viewer(project.fluid, imageMin, size, hovered && !viewPanning, showOverlays)) markChanged();
	if (hovered && !io.WantTextInput && ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_Z)) {
		showOverlays = !showOverlays;
	}
	// I: keyframe de posición del emisor seleccionado (Alt+I lo quita), como I en el visor de Blender.
	if (hovered && !io.WantTextInput && !emitters.busy()) {
		const bool add = ImGui::IsKeyChordPressed(ImGuiKey_I);
		const bool remove = ImGui::IsKeyChordPressed(ImGuiMod_Alt | ImGuiKey_I);
		if (add || remove) {
			const uint32_t seed = emitters.selectedSeed(project.fluid);
			if (!seed) {
				setStatus("Selecciona un emisor en el visor para ponerle un keyframe de posición (I)");
			} else {
				gv::FluidAnimHost host(project.fluid);
				bool any = false;
				for (const char* key : { "x", "y" }) {
					const std::string path = gv::emitterPath(seed, key);
					gv::NodeValue v;
					if (add && host.read(path, v)) {
						project.animation.setKey(path, frame, v);
						any = true;
					} else if (remove) {
						any |= project.animation.removeKey(path, frame);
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

	// Datos superpuestos en la esquina, como el visor de Blender.
	const std::string overlay = ofToString(project.outputWidth) + " x " + ofToString(project.outputHeight)
		+ "  ·  fotograma " + ofToString(frame) + "  ·  " + ofToString(int(ofGetFrameRate())) + " fps";
	dl->AddText(ImVec2(content.x + 10, content.y + 6), IM_COL32(220, 220, 220, 200), overlay.c_str());
	if (calculating() && !job.active) {
		char buf[96];
		std::snprintf(buf, sizeof(buf), "Calculando... fotograma %d de %d", simFrame, frame);
		dl->AddText(ImVec2(content.x + 10, content.y + 8 + ImGui::GetFontSize()), IM_COL32(255, 190, 80, 255), buf);
	}
	ImGui::End();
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
void ofApp::drawTimeline() {
	if (!timelineDocked || panelHidden(kTimeline)) return; // hasta saber dónde acoplarla (ver dockTimelinePanel)
	const bool open = beginPanel(kTimeline, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	if (!open) {
		ImGui::End();
		return;
	}
	gv::FluidAnimHost host(project.fluid);
	gv::TimelineEditor::Transport tr = transport();
	if (timelineEditor.draw(project.timeline, project.animation, host, tr)) markChanged();
	applyTransport(tr);
	const std::string msg = timelineEditor.takeMessage();
	if (!msg.empty()) setStatus(msg);
	ImGui::End();
}

//--------------------------------------------------------------
void ofApp::drawProperties() {
	if (panelHidden(kProps)) return;
	if (!beginPanel(kProps)) {
		ImGui::End();
		return;
	}
	gv::FluidParams& f = project.fluid;
	bool changed = false;
	ImGui::PushItemWidth(-ImGui::GetFontSize() * 9.0f);

	// Cada sección deja a la izquierda el hueco de los rombos de keyframe (ver core/anim/AnimUi.h).
	if (ImGui::CollapsingHeader("Estilo", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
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
		Gutter gutter;
		changed |= emitters.panel(f, outputAspect());
	}

	// Los parámetros con cable en el panel Nodos se ven morados, con el valor de cada momento.
	if (ImGui::CollapsingHeader("Gravedad", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		changed |= gv::fluidParamWidget("gravityAngle", f, drive);
		changed |= gv::fluidParamWidget("gravity", f, drive);
		changed |= ImGui::Checkbox("Paredes cerradas", &f.closedWalls);
		help("El líquido no sale de la imagen: choca, resbala por los bordes y se desvanece poco a poco. "
			"Así el color se acumula en el marco, bueno para el ambilight.");
	}

	if (ImGui::CollapsingHeader("Movimiento", ImGuiTreeNodeFlags_DefaultOpen)) {
		Gutter gutter;
		for (const char* key : { "speed", "viscosity", "curl", "fade" }) changed |= gv::fluidParamWidget(key, f, drive);
	}

	if (ImGui::CollapsingHeader("Superficie")) {
		Gutter gutter;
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
		Gutter gutter;
		for (const char* key : { "glow", "glowRadius", "glowThreshold" }) changed |= gv::fluidParamWidget(key, f, drive);
	}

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
			if (frame == project.timeline.workStart) resetSimulation();
			goToFrame(project.timeline.workStart);
		}
		tooltip("Vuelve al inicio del área de trabajo (R). Si ya está ahí, la simulación empieza de nuevo.");
		ImGui::SameLine();
		if (ImGui::Button("Nueva variación")) {
			f.seed = 1 + uint32_t(ofRandom(9999));
			changed = true;
			resetSimulation();
		}
		tooltip("Cambia la semilla: las gotas y los disparos salen distintos (la animación no cambia).");
		ImGui::TextDisabled("Variación #%u", f.seed);
	}

	ImGui::PopItemWidth();
	if (changed) markChanged();
	ImGui::End();
}

// Sección Exportar: carpeta, nombre, rango y los botones de exportar.
void ofApp::drawExportSection() {
	gv::ExportSettings& x = project.exportSettings;
	const gv::Timeline& t = project.timeline;
	bool changed = false;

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
	ImGui::TextDisabled("%d imágenes · %.2f s a %d fps · %d x %d", n, n / float(std::max(t.fps, 1)), t.fps,
		project.outputWidth, project.outputHeight);
	ImGui::TextDisabled("%s_%04d.png ... %s_%04d.png", name.c_str(), first, name.c_str(), last);

	if (ImGui::Button("Exportar secuencia PNG", ImVec2(-FLT_MIN, 0))) startExport(true);
	tooltip("Calcula la simulación desde el fotograma 0 y guarda cada fotograma del rango a la resolución de salida (Ctrl+F12).");
	if (ImGui::Button("Exportar fotograma actual", ImVec2(-FLT_MIN, 0))) startExport(false);
	tooltip("Guarda solo el fotograma actual, con el nombre que tendría en la secuencia (F12).");
	if (changed) markChanged();
}

//--------------------------------------------------------------
void ofApp::drawInfo() {
	if (panelHidden(kInfo)) return;
	if (!beginPanel(kInfo)) {
		ImGui::End();
		return;
	}
	const glm::ivec2 s = fluid.simSize(), d = fluid.dyeSize();
	ImGui::TextDisabled("%s %s  ·  simulación %dx%d  ·  tinta %dx%d  ·  visor %dx%d  ·  %.0f fps  ·  fotograma %d (%.2f s)",
		gv::kAppName, gv::kVersion, s.x, s.y, d.x, d.y, viewerSize.x, viewerSize.y, ofGetFrameRate(), frame,
		project.timeline.seconds(frame));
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
	// Emisores añadidos o borrados en el visor: su nodo se crea o se borra en el mismo paso de deshacer,
	// y la animación de un emisor borrado se va con él.
	if (gv::syncFluidGraph(project.graph, project.fluid)) markChanged();
	{
		gv::FluidAnimHost host(project.fluid);
		if (project.animation.removeTracks([&](const std::string& p) { return !host.exists(p); })) markChanged();
	}
	if (!pendingEdit) return;
	// Esperar a que termine la edición (arrastre, deslizador, texto, mover con G, keyframes).
	if (!force && (ImGui::IsAnyItemActive() || emitters.busy() || nodeEditor.busy() || timelineEditor.busy())) return;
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
	applyAnimationNow(); // lo restaurado no cuenta como una edición (autoKey)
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

// La simulación vuelve al principio; después se recalcula hasta el fotograma actual (stepSimulation).
void ofApp::resetSimulation() {
	fluid.reset(project.fluid.seed);
	simFrame = 0;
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
	timelineEditor.reset();
	projectPath.clear();
	dirty = false;
	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	frame = 0;
	viewFit = true;
	applyOutputSize();
	applyAnimationNow();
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
	timelineEditor.reset();
	projectPath = r.getPath();
	dirty = false;
	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	frame = 0;
	viewFit = true;
	applyOutputSize();
	applyAnimationNow();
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
std::string ofApp::exportFolder() const {
	return project.exportSettings.folder.empty() ? ofToDataPath("renders", true) : project.exportSettings.folder;
}

void ofApp::startExport(bool sequence) {
	if (job.active) return;
	GLint maxSize = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
	if (project.outputWidth > maxSize || project.outputHeight > maxSize) {
		setStatus("La tarjeta gráfica no admite " + ofToString(project.outputWidth) + " x " + ofToString(project.outputHeight)
			+ " (máximo " + ofToString(maxSize) + ")", true);
		return;
	}
	const std::string folder = exportFolder();
	if (!gv::ensureFolder(folder)) {
		setStatus("No se pudo crear la carpeta " + folder + ". Elige otra en Propiedades > Exportar.", true);
		return;
	}
	project.exportSettings.name = safeName(project.exportSettings.name);
	const gv::Timeline& t = project.timeline;
	job.sequence = sequence;
	if (sequence) {
		job.first = project.exportSettings.range == 0 ? t.workStart : 0;
		job.last = project.exportSettings.range == 0 ? t.workEnd : t.lastFrame();
	} else {
		job.first = job.last = frame;
	}
	job.next = job.first;
	job.folder = folder;
	job.name = project.exportSettings.name;
	job.lastFile.clear();
	job.restoreFrame = frame;
	job.restorePlaying = playing;
	job.cancel = false;
	job.saved = job.failed = 0;
	job.pending.clear();
	job.maxPending = size_t(std::clamp(int(std::thread::hardware_concurrency()) - 1, 1, 4));
	ofFboSettings s;
	s.width = project.outputWidth;
	s.height = project.outputHeight;
	s.internalformat = GL_RGBA;
	s.textureTarget = GL_TEXTURE_2D;
	s.useDepth = false;
	s.numSamples = 0;
	job.fbo.allocate(s);
	if (!drive.imageConnected) setStatus("Aviso: la Salida no tiene imagen conectada (panel Nodos); las imágenes salen negras", true);
	// El guardado de imágenes se prepara aquí, antes de comprimir en paralelo.
	{
		ofPixels tiny;
		tiny.allocate(1, 1, OF_PIXELS_RGB);
		tiny.set(0);
		ofBuffer buffer;
		ofSaveImage(tiny, buffer, OF_IMAGE_FORMAT_PNG);
	}
	playing = false;
	resetSimulation(); // siempre desde el fotograma 0: sale igual que en el visor
	job.startMs = ofGetElapsedTimeMillis();
	job.active = true;
	if (sequence) {
		setStatus("Exportando " + ofToString(job.last - job.first + 1) + " fotogramas (" + ofToString(job.first) + " a "
			+ ofToString(job.last) + ") en " + folder);
	}
}

// Un trozo de la exportación cada vez (unos 30 ms), para que la ventana siga respondiendo.
void ofApp::exportStep() {
	while (!job.pending.empty() && job.pending.front().wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
		bool ok = false;
		try {
			ok = job.pending.front().get();
		} catch (...) {
		}
		if (ok) ++job.saved;
		else ++job.failed;
		job.pending.pop_front();
	}
	if (job.cancel || job.next > job.last) {
		if (job.cancel || job.pending.empty()) finishExport();
		return;
	}
	const uint64_t start = ofGetElapsedTimeMicros();
	while (job.next <= job.last && !job.cancel) {
		if (simFrame < job.next) {
			// Hasta el primer fotograma del rango (y entre uno y otro), la simulación avanza sin guardar.
			simulateFrame(simFrame);
			++simFrame;
			glFinish();
		} else {
			if (job.pending.size() >= job.maxPending) break; // esperar a que se guarde alguna
			const gv::FluidDrive d = driveAt(job.next);
			renderOutput(job.fbo, d);
			ofPixels px;
			job.fbo.readToPixels(px);
			const std::string file = frameFile(job.folder, job.name, job.next);
			job.lastFile = file;
			job.pending.push_back(std::async(std::launch::async, [px = std::move(px), file]() mutable {
				px.mirror(true, false); // OpenGL guarda las filas de abajo arriba
				px.setNumChannels(3);
				return ofSaveImage(px, gv::utf8Path(file));
			}));
			++job.next;
		}
		if (ofGetElapsedTimeMicros() - start > 30000) break;
	}
}

void ofApp::finishExport() {
	for (auto& f : job.pending) {
		bool ok = false;
		try {
			ok = f.get();
		} catch (...) {
		}
		if (ok) ++job.saved;
		else ++job.failed;
	}
	job.pending.clear();
	job.active = false;
	job.fbo.clear();
	const float secs = float(ofGetElapsedTimeMillis() - job.startMs) / 1000.0f;
	if (job.failed > 0) {
		setStatus("No se pudieron guardar " + ofToString(job.failed) + " imágenes en " + job.folder
			+ " (¿disco lleno o carpeta sin permiso?)", true);
	}
	if (job.cancel) {
		setStatus("Exportación cancelada: " + ofToString(job.saved) + " imágenes guardadas en " + job.folder);
	} else if (!job.sequence) {
		if (job.saved > 0) setStatus("Exportado " + job.lastFile);
	} else {
		setStatus("Secuencia PNG lista: " + ofToString(job.saved) + " imágenes en " + job.folder + " ("
			+ ofToString(secs, 1) + " s)");
	}
	// El visor vuelve donde estaba (se recalcula hasta ese fotograma).
	frame = job.restoreFrame;
	playing = job.restorePlaying;
	playClock = 0.0;
}

// Ventana con el progreso de la exportación y el botón Cancelar.
void ofApp::drawExportProgress() {
	if (job.active && !ImGui::IsPopupOpen(kExporting)) ImGui::OpenPopup(kExporting);
	if (!ImGui::BeginPopupModal(kExporting, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) return;
	if (!job.active) {
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}
	const float barW = std::floor(ImGui::GetFontSize() * 26.0f);
	const int total = job.last - job.first + 1;
	const int done = job.next - job.first;
	const float elapsed = float(ofGetElapsedTimeMillis() - job.startMs) / 1000.0f;
	if (simFrame < job.first) {
		ImGui::Text("Preparando la simulación: fotograma %d de %d", simFrame, job.first);
		ImGui::ProgressBar(job.first > 0 ? float(simFrame) / float(job.first) : 1.0f, ImVec2(barW, 0.0f), "");
	} else if (job.sequence) {
		ImGui::Text("Secuencia PNG: %d de %d  (fotograma %d)", std::min(done, total), total, std::min(job.next, job.last));
		ImGui::ProgressBar(float(done) / float(std::max(total, 1)), ImVec2(barW, 0.0f));
	} else {
		ImGui::Text("Fotograma %d", job.first);
		ImGui::ProgressBar(done > 0 ? 1.0f : 0.5f, ImVec2(barW, 0.0f), "");
	}
	if (done > 0 && done < total) {
		const float left = elapsed / float(done) * float(total - done);
		ImGui::TextDisabled("Tiempo: %.0f s  ·  quedan unos %.0f s", elapsed, left);
	} else {
		ImGui::TextDisabled("Tiempo: %.0f s", elapsed);
	}
	ImGui::TextDisabled("%s", job.folder.c_str());
	ImGui::Spacing();
	if (ImGui::Button("Cancelar (Esc)", ImVec2(std::floor(ImGui::GetFontSize() * 10.0f), 0.0f))
		|| ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
		job.cancel = true;
	}
	ImGui::EndPopup();
}
