#include "ofMain.h"
#include "ofApp.h"
#include "core/Version.h"

int main() {
	ofGLFWWindowSettings settings;
	settings.setGLVersion(3, 3);
	settings.setSize(1600, 900);
	settings.windowMode = OF_WINDOW;
	settings.title = std::string(gv::kAppName) + " " + gv::kVersion;
	ofCreateWindow(settings);
	return ofRunApp(std::make_shared<ofApp>());
}
