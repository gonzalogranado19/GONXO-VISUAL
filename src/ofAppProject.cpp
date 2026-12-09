// Proyecto (nuevo, abrir, guardar), composiciones, deshacer y exportar.

#include "ofApp.h"
#include "ofAppShared.h"
#include "core/Version.h"
#include "core/WinFiles.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

using namespace gvapp;

//--------------------------------------------------------------
void ofApp::setStatus(const std::string& text, bool isError) {
	messages.push_back({ ofGetTimestampString("%H:%M:%S") + "  " + text, isError });
	while (messages.size() > 200) messages.pop_front();
	if (isError) ofLogError("GonxoVisual") << text;
	else ofLogNotice("GonxoVisual") << text;
}

void ofApp::markChanged() {
	pendingEdit = true;
	++editCount;
	if (!dirty) {
		dirty = true;
		updateTitle();
	}
}

float ofApp::outputAspect() const {
	return float(std::max(project.outputWidth, 1)) / float(std::max(project.outputHeight, 1));
}

void ofApp::updateTitle() {
	std::string name = projectPath.empty() ? "Sin título" : ofFilePath::getFileName(projectPath);
	ofSetWindowTitle(std::string(gv::kAppName) + " " + gv::kVersion + " - " + name + (dirty ? " *" : ""));
}

// La simulación de lo abierto vuelve al principio; después se recalcula hasta el fotograma actual.
void ofApp::resetSimulation() {
	if (const gv::Composition* c = openedComp()) compPlayer(c->id).reset();
	else for (auto& p : layerPlayers) p.second->reset();
}

// Las simulaciones se preparan solas con el tamaño nuevo (CompPlayer::configure).
void ofApp::applyOutputSize() {
	viewerSize = { 0, 0 };
	setStatus("Salida " + ofToString(project.outputWidth) + " x " + ofToString(project.outputHeight));
}

void ofApp::newVariation() {
	gv::Composition* c = openedComp();
	if (!c) return;
	c->seed = 1 + uint32_t(ofRandom(9999));
	markChanged();
	setStatus(c->name + ": variación #" + ofToString(c->seed));
}

// Los fps son de todo el proyecto: todas las composiciones, las capas y los cabezales conservan sus segundos.
void ofApp::changeFps(int fps) {
	const int old = project.fps();
	if (fps == old || fps < 1) return;
	const double k = double(fps) / double(old);
	project.changeFps(fps);
	for (auto& entry : compFrames) entry.second = int(std::lround(entry.second * k));
	resetPlayers();
	markChanged();
}

//--------------------------------------------------------------
// Tras abrir o crear un proyecto: se abre su primera composición, sin selección ni simulaciones de antes.
void ofApp::afterProjectChange(const std::string& path) {
	compPlayers.clear();
	layerPlayers.clear();
	viewCompositor.release();
	compFrames.clear();
	deferred.clear();
	openComp = project.comps.front().id;
	activeFluid = project.comps.front().fluids.front().id;
	selectedLayer = projectSelected = renamingComp = 0;
	emitters.reset(project.comps.front().emitters);
	nodeEditor.reset(true);
	penEditor.reset();
	seenPicks = emitters.pickCount();
	pendingPick = 0;
	timelineEditor.reset();
	projectPath = path;
	dirty = false;
	++editCount;
	pendingW = project.outputWidth;
	pendingH = project.outputHeight;
	frame = 0;
	viewFit = true;
	viewerSize = { 0, 0 };
	applied.clear();
	applyAnimationNow();
	clearUndo();
	updateTitle();
}

void ofApp::newProject(bool inkShotsExample) {
	project = gv::ProjectData();
	if (inkShotsExample) {
		project.comps.front() = gv::makeComposition(1, "Tinta y disparos", project.fps(), outputAspect(), true);
		project.general.background = project.comps.front().background;
		for (auto& l : project.general.layers) l.name = project.comps.front().name;
	}
	afterProjectChange("");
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
	afterProjectChange(r.getPath());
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
// Composiciones (panel Proyecto y menú Composición).

void ofApp::newComposition(bool inkShotsExample) {
	const uint32_t id = project.nextCompId();
	const std::string name = inkShotsExample ? project.uniqueCompName("Tinta y disparos") : project.freeCompName();
	project.comps.push_back(gv::makeComposition(id, name, project.fps(), outputAspect(), inkShotsExample));
	markChanged();
	openComposition(id);
	setStatus("Composición nueva: " + name + ". Para usarla como capa, arrástrala desde el panel Proyecto a la composición general.");
}

void ofApp::importComposition() {
	ofFileDialogResult r = ofSystemLoadDialog("Importar composición de GonxoVisual (.gonxocomp)");
	if (!r.bSuccess) return;
	gv::Composition c;
	std::string error;
	if (!gv::loadCompositionFile(r.getPath(), c, error)) {
		setStatus(error, true);
		return;
	}
	const gv::Composition& added = project.addComposition(c);
	const uint32_t id = added.id;
	setStatus("Composición importada: " + added.name + " (" + r.getPath() + ")");
	markChanged();
	openComposition(id);
}

void ofApp::saveCompositionAs(uint32_t id) {
	const gv::Composition* c = project.comp(id);
	if (!c) return;
	ofFileDialogResult r = ofSystemSaveDialog(safeName(c->name) + ".gonxocomp", "Guardar composición como archivo");
	if (!r.bSuccess) return;
	std::string path = r.getPath();
	if (ofFilePath::getFileExt(path) != "gonxocomp") path += ".gonxocomp";
	c = project.comp(id); // por si acaso: el diálogo no cambia el proyecto, pero se vuelve a buscar
	if (!c) return;
	std::string error;
	if (!gv::saveCompositionFile(path, *c, error)) {
		setStatus(error, true);
		return;
	}
	setStatus("Composición guardada: " + path + ". En otro proyecto: panel Proyecto › Importar...");
}

void ofApp::duplicateComposition(uint32_t id) {
	const gv::Composition* c = project.comp(id);
	if (!c) return;
	const gv::Composition copy = *c;
	const gv::Composition& added = project.addComposition(copy);
	projectSelected = added.id;
	markChanged();
	setStatus("Composición duplicada: " + added.name);
}

void ofApp::deleteComposition(uint32_t id) {
	const gv::Composition* c = project.comp(id);
	if (!c || project.comps.size() <= 1) return;
	const std::string name = c->name;
	if (openComp == id) openComposition(0);
	compFrames.erase(id);
	project.removeComposition(id);
	prunePlayers();
	markChanged();
	setStatus("Composición «" + name + "» borrada, con sus capas (Ctrl+Z la recupera)");
}

//--------------------------------------------------------------
void ofApp::commitUndo(bool force) {
	if (tidyProject()) markChanged();
	if (!pendingEdit) return;
	// Esperar a que termine la edición (arrastre, deslizador, texto, mover con G, keyframes).
	if (!force && (ImGui::IsAnyItemActive() || emitters.busy() || penEditor.busy() || nodeEditor.busy()
		|| timelineEditor.busy())) {
		return;
	}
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
	const bool sizeChanged = project.outputWidth != state.outputWidth || project.outputHeight != state.outputHeight;
	const int oldFps = project.fps();
	project = state;
	undoBase = state;
	pendingEdit = false;
	++editCount;
	if (openComp != 0 && !project.comp(openComp)) {
		openComp = 0;
		frame = compFrames.count(0) ? compFrames[0] : 0;
		timelineEditor.reset();
	}
	if (gv::Composition* c = openedComp()) {
		if (!c->fluid(activeFluid)) activeFluid = c->fluids.front().id;
		emitters.reset(c->emitters);
	}
	nodeEditor.reset(false);
	prunePlayers();
	if (project.fps() != oldFps) resetPlayers();
	dirty = true;
	updateTitle();
	if (sizeChanged) {
		pendingW = project.outputWidth;
		pendingH = project.outputHeight;
		applyOutputSize();
	}
	applyAnimationNow(); // lo restaurado no cuenta como una edición (autoKey)
}

void ofApp::clearUndo() {
	undoStack.clear();
	redoStack.clear();
	undoBase = project;
	pendingEdit = false;
}

//--------------------------------------------------------------
std::string ofApp::exportFolder() const {
	return project.exportSettings.folder.empty() ? ofToDataPath("renders", true) : project.exportSettings.folder;
}

void ofApp::startExport(bool sequence) {
	if (job.active) return;
	GLint maxSize = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
	// Con Salida equirectangular sale la imagen 2:1 de su Resolución (la composición plana se pinta antes al tamaño
	// de la salida del proyecto).
	const bool equirect = equirectOutput();
	const glm::ivec2 outSize = equirect ? equirectSize() : glm::ivec2(project.outputWidth, project.outputHeight);
	for (const glm::ivec2& s : { outSize, glm::ivec2(project.outputWidth, project.outputHeight) }) {
		if (s.x > maxSize || s.y > maxSize) {
			setStatus("La tarjeta gráfica no admite " + ofToString(s.x) + " x " + ofToString(s.y) + " (máximo " + ofToString(maxSize)
				+ ")" + (equirect ? ". Elige una Resolución menor en la Salida equirectangular." : ""), true);
			return;
		}
	}
	const std::string folder = exportFolder();
	if (!gv::ensureFolder(folder)) {
		setStatus("No se pudo crear la carpeta " + folder + ". Elige otra en Propiedades > Exportar.", true);
		return;
	}
	project.exportSettings.name = safeName(project.exportSettings.name);
	const gv::Timeline& t = timeline();
	job.sequence = sequence;
	job.comp = openComp;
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
	ensureFbo(job.fbo, outSize.x, outSize.y, GL_RGBA);
	job.equirect = equirect;
	if (equirect) ensureFbo(job.flat, project.outputWidth, project.outputHeight, GL_RGBA16F);
	if (openedComp() && drive.root < 0) setStatus("Aviso: la Salida no tiene imagen conectada (panel Nodos); las imágenes salen con el fondo", true);
	if (!openedComp() && project.general.layers.empty()) setStatus("Aviso: la composición general no tiene capas; las imágenes salen con el fondo", true);
	// El guardado de imágenes se prepara aquí, antes de comprimir en paralelo.
	{
		ofPixels tiny;
		tiny.allocate(1, 1, OF_PIXELS_RGB);
		tiny.set(0);
		ofBuffer buffer;
		ofSaveImage(tiny, buffer, OF_IMAGE_FORMAT_PNG);
	}
	playing = false;
	// Siempre desde el fotograma 0: sale igual que en el visor.
	if (const gv::Composition* c = openedComp()) compPlayer(c->id).reset();
	else for (auto& p : layerPlayers) p.second->reset();
	job.startMs = ofGetElapsedTimeMillis();
	job.active = true;
	if (sequence) {
		setStatus("Exportando " + openName() + ": " + ofToString(job.last - job.first + 1) + " fotogramas (" + ofToString(job.first)
			+ " a " + ofToString(job.last) + ") de " + ofToString(outSize.x) + " x " + ofToString(outSize.y)
			+ (equirect ? " (equirectangular)" : "") + " en " + folder);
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
	if (openComp != job.comp) job.cancel = true; // no debería pasar: la ventana de progreso tapa todo
	if (job.cancel || job.next > job.last) {
		if (job.cancel || job.pending.empty()) finishExport();
		return;
	}
	const uint64_t start = ofGetElapsedTimeMicros();
	while (job.next <= job.last && !job.cancel) {
		if (!stepTowards(job.next)) {
			// Hasta el primer fotograma del rango (y entre uno y otro), la simulación avanza sin guardar.
			glFinish();
		} else {
			if (job.pending.size() >= job.maxPending) break; // esperar a que se guarde alguna
			const glm::vec4 all(0.0f, 0.0f, 1.0f, 1.0f);
			if (job.equirect) renderEquirect(job.fbo, exportCompositor, exportFlatCompositor, job.flat, job.next, all);
			else renderFrame(job.fbo, exportCompositor, job.next, all);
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
	job.flat.clear();
	exportCompositor.release(); // a 6K ocupa mucho en la tarjeta
	exportFlatCompositor.release();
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
	ImGui::TextDisabled("%s", openName().c_str());
	if (done == 0 && job.first > 0 && !upToDate(job.first)) {
		ImGui::Text("Preparando la simulación hasta el fotograma %d", job.first);
		float fraction = 0.0f;
		if (const gv::Composition* c = openedComp()) fraction = float(compPlayer(c->id).frame()) / float(job.first);
		ImGui::ProgressBar(fraction, ImVec2(barW, 0.0f), "");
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
