#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "core/Project.h"
#include "core/nodes/NodeEditor.h"
#include "modules/fluid/EmitterEditor.h"
#include "modules/fluid/FluidNodes.h"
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
	void drawNodes();
	void buildDefaultLayout(ImGuiID dockspace);
	void dockNodesPanel(ImGuiID dockspace);

	// Nodos: se evalúan una vez por fotograma; la simulación y el visor usan el resultado (drive).
	void evaluateNodes();
	gv::EvalContext evalContext() const;
	void renderOutput(ofFbo& target);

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
	gv::NodeRegistry nodeTypes;
	gv::NodeEditor nodeEditor;
	gv::FluidDrive drive;       // valores de este instante (con lo que mueven los nodos)
	float sceneTime = 0.0f;     // segundos desde que empezó la simulación (R lo pone a 0)
	bool nodesDocked = false;   // el panel Nodos ya tiene sitio en la distribución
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
