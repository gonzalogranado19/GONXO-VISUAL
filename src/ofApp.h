#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "core/Project.h"
#include "core/anim/TimelineEditor.h"
#include "core/nodes/NodeEditor.h"
#include "modules/fluid/CompPlayer.h"
#include "modules/fluid/EmitterEditor.h"
#include "modules/fluid/FluidNodes.h"
#include "modules/fluid/FluidSim.h"
#include "modules/path/PenPath.h"
#include "modules/sphere/SphereRender.h"

#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

// La ventana de GonxoVisual. Repartida en tres archivos:
//   ofApp.cpp         arranque, tiempo, simulación, visor, nodos, línea de tiempo, menús y paneles
//   ofAppPanels.cpp   paneles Propiedades, Proyecto e Información
//   ofAppProject.cpp  proyecto (nuevo, abrir, guardar), composiciones, deshacer y exportar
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
	void drawMotionPath(const gv::Composition& c, const gv::ViewMap& map, const ImVec2& clipMin, const ImVec2& clipMax);
	// Dónde se ve cada punto de la composición abierta en el visor (Plano, Equirectangular o Esfera), para los
	// emisores y su trayectoria. imageMin/size: rectángulo de la imagen (en la Esfera, el del visor entero).
	gv::ViewMap viewerMap(const ImVec2& imageMin, const ImVec2& size) const;
	void drawProperties();
	void drawCompProperties(gv::Composition& c, bool& changed);   // composición de nodos abierta
	// Propiedades del nodo activo, según su tipo (Fluido, Emisor, Salida u otro nodo).
	void drawFluidProperties(gv::Composition& c, bool& changed);
	void drawOutputNodeProperties(gv::Composition& c, const gv::Node& n, bool& changed);
	void drawNodeProperties(gv::Composition& c, int nodeId, bool& changed); // los demás: sus opciones y entradas
	// Nodo Recorrido pluma activo de la composición abierta (su trazo se edita en el visor), o nullptr.
	gv::Node* activePenNode(gv::Composition& c);
	// Un emisor elegido en el visor o en la lista pasa a ser el nodo activo (lo que enseña Propiedades).
	void syncEmitterPick(gv::Composition& c);
	void drawGeneralProperties(bool& changed);                     // composición general abierta
	void drawCommonSections(bool& changed);                        // Salida, Exportar y Simulación
	void drawExportSection();
	void drawProject();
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
	void dockProjectPanel(ImGuiID dockspace);
	void globalShortcuts();

	// Composiciones. openComp: la que se ve y se edita (0 = la composición general). Cada una tiene su cabezal.
	gv::Composition* openedComp();
	bool generalOpen() const { return openComp == 0; }
	std::string openName() const;
	gv::Timeline& timeline();           // la de lo abierto
	gv::Animation& animation();
	std::unique_ptr<gv::AnimHost> makeAnimHost();
	void openComposition(uint32_t id);  // 0 = la general
	// Lo que cambia la lista de composiciones o el proyecto entero (deshacer, abrir...) se hace al principio del
	// fotograma siguiente: así nada de la interfaz se queda apuntando a una composición que ya no está.
	void later(std::function<void()> action) { deferred.push_back(std::move(action)); }
	void runDeferred();
	// Mantiene el proyecto en orden tras cada edición: nodos de los emisores nuevos, keyframes de lo borrado,
	// capas dentro de su composición. true si cambió algo.
	bool tidyProject();
	void addLayer(uint32_t comp, int start);   // capa nueva en la composición general
	void fluidPicker();                        // prepara el selector «Fluido» de los emisores

	// Nodos: se evalúan una vez por fotograma; el visor y los gizmos usan el resultado (drive).
	void evaluateNodes();
	gv::EvalContext evalContext() const;

	// Línea de tiempo. La simulación avanza fotograma a fotograma con pasos fijos: el mismo fotograma sale
	// siempre igual (en el visor, al volver a él y al exportar).
	void applyAnimationNow();          // pone en el proyecto los valores animados del fotograma actual
	void autoKey();                    // cambiar a mano un parámetro animado crea o actualiza su keyframe
	gv::CompPlayer& compPlayer(uint32_t comp);
	gv::CompPlayer& layerPlayer(uint32_t layer);
	void prunePlayers();               // quita las simulaciones de composiciones y capas que ya no están
	void resetPlayers();               // todo vuelve al fotograma 0
	// Capas de la composición general que se ven en el fotograma f, de abajo arriba.
	std::vector<const gv::Layer*> activeLayers(const gv::GeneralComp& g, int f) const;
	// Un paso de simulación hacia el fotograma f de lo abierto. true si ya está todo calculado hasta f.
	bool stepTowards(int f);
	bool upToDate(int f);
	void stepSimulation(double budgetMs);
	// Lo abierto en el fotograma f, en target (con su fondo). view: parte de la imagen (zoom del visor).
	void renderFrame(ofFbo& target, gv::Compositor& comp, int f, const glm::vec4& view);
	// Salida equirectangular: lo abierto puesto en la esfera, como imagen equirectangular (2:1). La composición
	// plana se pinta antes en flat con flatComp; comp junta las capas de la composición general.
	void renderEquirect(ofFbo& target, gv::Compositor& comp, gv::Compositor& flatComp, ofFbo& flat, int f, const glm::vec4& view);
	bool equirectOutput() const;       // lo abierto sale como imagen equirectangular
	glm::ivec2 equirectSize() const;   // y de este tamaño (su Resolución)
	void advanceFrame();               // reproducción: siguiente fotograma (o vuelta al inicio)
	void goToFrame(int f);
	void togglePlay();
	void applyTransport(const gv::TimelineEditor::Transport& tr);
	gv::TimelineEditor::Transport transport();
	bool calculating() { return !upToDate(frame); }

	// Acciones
	void newProject(bool inkShotsExample = false); // true = desde el ejemplo «Tinta y disparos»
	void openProject();
	void saveProject(bool saveAs);
	void afterProjectChange(const std::string& path); // tras abrir o crear un proyecto
	void newComposition(bool inkShotsExample);
	void importComposition();
	void saveCompositionAs(uint32_t id);
	void duplicateComposition(uint32_t id);
	void deleteComposition(uint32_t id);
	void changeFps(int fps);
	void applyOutputSize();
	void resetSimulation();
	void newVariation();
	void setStatus(const std::string& text, bool isError = false);
	void updateTitle();
	void markChanged();
	float outputAspect() const;

	// Exportar: secuencia PNG (o un fotograma) de lo abierto, recalculando la simulación desde el fotograma 0.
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
	gv::ProjectData project;
	gv::EmitterEditor emitters;
	gv::PenPathEditor penEditor; // el trazo del Recorrido pluma seleccionado, en el visor
	gv::NodeRegistry nodeTypes;
	gv::NodeEditor nodeEditor;
	gv::TimelineEditor timelineEditor;
	gv::CompDrive drive;        // la composición abierta en el fotograma actual (animación + nodos)
	uint32_t openComp = 1;      // 0 = composición general
	uint32_t activeFluid = 1;   // el Fluido que se edita en Propiedades
	unsigned seenPicks = 0;     // emisores elegidos en el visor ya pasados al editor de nodos (pickCount)
	uint32_t pendingPick = 0;   // emisor elegido cuyo nodo aún no existe (se crea al terminar la edición)
	uint32_t selectedLayer = 0; // capa seleccionada en la composición general
	std::map<uint32_t, int> compFrames; // cabezal de cada composición (0 = la general) mientras no está abierta
	std::map<uint32_t, std::unique_ptr<gv::CompPlayer>> compPlayers;  // por composición
	std::map<uint32_t, std::unique_ptr<gv::CompPlayer>> layerPlayers; // por capa de la composición general
	gv::Compositor viewCompositor, exportCompositor;
	std::vector<std::function<void()>> deferred;
	uint32_t projectSelected = 0; // panel Proyecto: composición seleccionada (doble clic la abre)
	uint32_t renamingComp = 0;  // panel Proyecto: composición a la que se cambia el nombre
	bool renameFocus = false;
	bool nodesDocked = false;   // el panel Nodos ya tiene sitio en la distribución
	bool timelineDocked = false;
	bool projectDocked = false;
	ofFbo preview;
	glm::ivec2 viewerSize { 0, 0 };
	bool showOverlays = true;
	// Trayectoria del emisor seleccionado en el visor (drawMotionPath): un punto por fotograma (o cada step).
	struct MotionPath {
		uint32_t comp = 0, seed = 0;
		uint64_t edits = 0;        // editCount con el que se empezó a calcular
		int first = 0, last = -1, step = 1, next = 0;
		float aspect = 0.0f;
		std::vector<glm::vec2> points;   // la última calculada entera
		std::vector<glm::vec2> building; // la que se está calculando
	};
	MotionPath motionPath;
	uint64_t editCount = 0;     // sube con cada cambio del proyecto (para saber si hay que recalcular)

	// Tiempo
	int frame = 0;              // fotograma actual (cabezal) de lo abierto
	bool playing = true;
	double playClock = 0.0;     // tiempo real acumulado para el siguiente fotograma
	std::map<std::string, gv::NodeValue> applied; // valores animados puestos en este fotograma

	// Visor: «Ajustar» o zoom fijo (píxeles de pantalla por píxel de la salida) centrado en viewCenter.
	bool viewFit = true;
	float viewScale = 1.0f;
	glm::vec2 viewCenter { 0.5f }; // punto de la imagen en el centro del visor (0..1, y hacia abajo)
	bool viewPanning = false;
	glm::vec4 previewView { 0.0f, 0.0f, 1.0f, 1.0f }; // parte de la imagen que se ve

	// Salida equirectangular: el visor la enseña plana (como se edita), equirectangular (como se exporta) o en una
	// esfera en 3D (como se verá). viewMode es lo elegido; shownView lo que se ve (sin ella, siempre Plano).
	enum ViewMode { ViewFlat = 0, ViewEquirect = 1, ViewSphere = 2 };
	int viewMode = ViewSphere;
	int shownView = ViewFlat;
	gv::SphereCamera sphereCam;
	bool sphereOrbiting = false;
	gv::SphereRender sphere;
	gv::Compositor viewFlatCompositor, exportFlatCompositor;
	ofFbo viewFlat, viewEq; // la composición plana y la equirectangular que se pone en la esfera del visor

	struct ExportJob {
		bool active = false;
		bool sequence = true;
		uint32_t comp = 0;        // lo que se exporta (0 = composición general)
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
		bool equirect = false;    // Salida equirectangular: fbo es la imagen 2:1 y flat la composición plana
		ofFbo flat;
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
