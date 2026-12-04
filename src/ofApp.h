#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "core/Project.h"
#include "core/anim/TimelineEditor.h"
#include "core/nodes/NodeEditor.h"
#include "modules/fluid/EmitterEditor.h"
#include "modules/fluid/FluidNodes.h"
#include "modules/fluid/FluidSim.h"

#include <deque>
#include <future>
#include <map>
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
	void drawExportSection();
	void drawInfo();
	void drawNodes();
	void drawTimeline();
	void drawExportProgress();
	void buildDefaultLayout(ImGuiID dockspace, bool force = false);
	// Paneles: con uno maximizado (Ctrl+Espacio, como en Blender) los demás no se dibujan y vuelven a su sitio
	// al salir. beginPanel = ImGui::Begin del panel (o de la ventana maximizada); panelHidden: no llamar a nada.
	bool beginPanel(const char* name, ImGuiWindowFlags flags = 0);
	bool panelHidden(const char* name) const { return !maximized.empty() && maximized != name; }
	void toggleMaximize(const char* name);
	void dockNodesPanel(ImGuiID dockspace);
	void dockTimelinePanel(ImGuiID dockspace);
	void globalShortcuts();

	// Nodos: se evalúan una vez por fotograma; el visor y los gizmos usan el resultado (drive).
	void evaluateNodes();
	gv::EvalContext evalContext() const;
	void renderOutput(ofFbo& target, const gv::FluidDrive& d, const glm::vec4& view = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));

	// Línea de tiempo. La simulación avanza fotograma a fotograma con pasos fijos: el mismo fotograma sale
	// siempre igual (en el visor, al volver a él y al exportar).
	void applyAnimationNow();          // pone en el proyecto los valores animados del fotograma actual
	void autoKey();                    // cambiar a mano un parámetro animado crea o actualiza su keyframe
	gv::FluidDrive driveAt(double frame) const; // parámetros en un instante (animación + nodos)
	void simulateFrame(int f);         // avanza la simulación del fotograma f al f + 1
	void stepSimulation(double budgetMs);
	void advanceFrame();               // reproducción: siguiente fotograma (o vuelta al inicio)
	void goToFrame(int f);
	void togglePlay();
	void applyTransport(const gv::TimelineEditor::Transport& tr);
	gv::TimelineEditor::Transport transport() const;
	bool calculating() const { return simFrame != frame; }

	// Acciones
	void newProject(bool inkShotsExample = false); // true = desde el ejemplo «Tinta y disparos»
	void openProject();
	void saveProject(bool saveAs);
	void applyOutputSize();
	void resetSimulation();
	void setStatus(const std::string& text, bool isError = false);
	void updateTitle();
	void markChanged();
	float outputAspect() const;

	// Exportar: secuencia PNG (o un fotograma) recalculando la simulación desde el fotograma 0.
	void startExport(bool sequence);
	void exportStep();
	void finishExport();
	std::string exportFolder() const;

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
	gv::TimelineEditor timelineEditor;
	gv::FluidDrive drive;       // valores del fotograma actual (con la animación y lo que mueven los nodos)
	bool nodesDocked = false;   // el panel Nodos ya tiene sitio en la distribución
	bool timelineDocked = false;
	ofFbo preview;
	glm::ivec2 viewerSize { 0, 0 };
	bool showOverlays = true;

	// Tiempo
	int frame = 0;              // fotograma actual (cabezal)
	int simFrame = 0;           // fotograma que tiene calculado la simulación
	bool playing = true;
	double playClock = 0.0;     // tiempo real acumulado para el siguiente fotograma
	std::map<std::string, gv::NodeValue> applied; // valores animados puestos en este fotograma

	// Visor: «Ajustar» o zoom fijo (píxeles de pantalla por píxel de la salida) centrado en viewCenter.
	bool viewFit = true;
	float viewScale = 1.0f;
	glm::vec2 viewCenter { 0.5f }; // punto de la imagen en el centro del visor (0..1, y hacia abajo)
	bool viewPanning = false;
	glm::vec4 previewView { 0.0f, 0.0f, 1.0f, 1.0f }; // parte de la imagen que se ve

	struct ExportJob {
		bool active = false;
		bool sequence = true;
		int first = 0, last = 0;  // fotogramas que se guardan
		int next = 0;             // siguiente fotograma que se guarda
		int restoreFrame = 0;
		bool restorePlaying = false;
		bool cancel = false;
		std::string folder, name, lastFile;
		uint64_t startMs = 0;
		int saved = 0, failed = 0;
		size_t maxPending = 2;
		std::deque<std::future<bool>> pending; // PNG comprimiéndose en paralelo
		ofFbo fbo;
	};
	ExportJob job;

	std::deque<gv::ProjectData> undoStack, redoStack;
	gv::ProjectData undoBase;   // último estado guardado en la pila
	bool pendingEdit = false;   // hay cambios desde undoBase

	std::string projectPath;
	bool dirty = false;
	bool layoutChecked = false;
	bool resetLayout = false;   // Ventana > Restablecer distribución (se hace al principio del fotograma siguiente)
	std::string maximized;      // panel a pantalla completa (vacío = distribución normal)
	bool showAbout = false;
	int pendingW = 1920, pendingH = 1080;
	uint64_t lastFrameMs = 0;

	struct Message {
		std::string text;
		bool error;
	};
	std::deque<Message> messages;
};
