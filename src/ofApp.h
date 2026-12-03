#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "core/Project.h"
#include "modules/fluid/EmitterEditor.h"
#include "modules/fluid/FluidSim.h"

#include <deque>
#include <string>

class ofApp : public ofBaseApp {
public:
	void setup() override;
	void update() override;
	void draw() override;
	void exit() override;
	void keyPressed(int key) override;

private:
	// Interfaz
	void drawMenuBar();
	void drawViewer();
	void drawProperties();
	void drawInfo();
	void buildDefaultLayout(ImGuiID dockspace);

	// Acciones
	void newProject(bool inkShotsExample = false); // true = desde el ejemplo «Tinta y disparos»
	void openProject();
	void saveProject(bool saveAs);
	void exportFrame();
	void applyOutputSize();
	void resetSimulation();
	void setStatus(const std::string& text, bool isError = false);
	void updateTitle();
	void markChanged();
	float outputAspect() const;

	// Deshacer / rehacer: pila de estados del proyecto. Se guarda un estado al terminar cada
	// edición (al soltar el ratón o al pulsar un atajo), no en cada fotograma.
	void commitUndo(bool force = false);
	void undo();
	void redo();
	void restoreState(const gv::ProjectData& state);
	void clearUndo();

	ofxImGui::Gui gui;
	gv::FluidSim fluid;
	gv::ProjectData project;
	gv::EmitterEditor emitters;
	ofFbo preview;
	glm::ivec2 viewerSize { 0, 0 };
	bool showOverlays = true;

	std::deque<gv::ProjectData> undoStack, redoStack;
	gv::ProjectData undoBase;   // último estado guardado en la pila
	bool pendingEdit = false;   // hay cambios desde undoBase

	std::string projectPath;
	bool dirty = false;
	bool paused = false;
	bool layoutChecked = false;
	bool showAbout = false;
	int pendingW = 1920, pendingH = 1080;
	uint64_t lastFrameMs = 0;

	struct Message {
		std::string text;
		bool error;
	};
	std::deque<Message> messages;
};
