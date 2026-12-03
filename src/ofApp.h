#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "core/Project.h"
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
	void newProject();
	void openProject();
	void saveProject(bool saveAs);
	void exportFrame();
	void applyOutputSize();
	void resetSimulation();
	void setStatus(const std::string& text, bool isError = false);
	void updateTitle();

	ofxImGui::Gui gui;
	gv::FluidSim fluid;
	gv::ProjectData project;
	ofFbo preview;
	glm::ivec2 viewerSize { 0, 0 };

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
