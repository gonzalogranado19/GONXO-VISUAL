#pragma once

// Lo que comparten ofApp.cpp, ofAppPanels.cpp y ofAppProject.cpp.

#include "ofMain.h"
#include "core/WinFiles.h"
#include "core/anim/AnimUi.h"
#include "core/nodes/NodeGraph.h"
#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace gvapp {

inline const char* kViewer = "Visor";
inline const char* kNodes = "Nodos";
inline const char* kProject = "Proyecto";
inline const char* kProps = "Propiedades";
inline const char* kInfo = "Información";
inline const char* kTimeline = "Línea de tiempo";
inline const char* kExporting = "Exportando###exportando";
inline const char* const kPanels[] = { kViewer, kNodes, kProject, kProps, kTimeline, kInfo };

struct OutputPreset {
	const char* label;
	int w, h;
};
inline const OutputPreset kOutputPresets[] = {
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
inline std::string safeName(std::string s) {
	for (char& c : s) {
		if (std::strchr("<>:\"/\\|?*", c) || static_cast<unsigned char>(c) < 32) c = '_';
	}
	while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
	while (!s.empty() && s.front() == ' ') s.erase(s.begin());
	return s.empty() ? std::string("gonxo") : s;
}

// Prepara una imagen de la tarjeta gráfica de ese tamaño (solo la vuelve a crear si cambia).
inline void ensureFbo(ofFbo& fbo, int w, int h, int format = GL_RGBA) {
	if (fbo.isAllocated() && int(fbo.getWidth()) == w && int(fbo.getHeight()) == h
		&& fbo.getTexture().getTextureData().glInternalFormat == format) {
		return;
	}
	ofFboSettings s;
	s.width = w;
	s.height = h;
	s.internalformat = format;
	s.textureTarget = GL_TEXTURE_2D;
	s.useDepth = false;
	s.numSamples = 0;
	fbo.allocate(s);
}

inline bool sameValue(const gv::NodeValue& a, const gv::NodeValue& b) {
	for (int i = 0; i < 3; ++i) {
		if (std::abs(a[i] - b[i]) > 1e-6f * std::max(1.0f, std::abs(a[i]))) return false;
	}
	return true;
}

// nombre_0012.png dentro de la carpeta (rutas UTF-8).
inline std::string frameFile(const std::string& folder, const std::string& name, int f) {
	char num[16];
	std::snprintf(num, sizeof(num), "_%04d.png", f);
	return gv::pathUtf8(gv::utf8Path(folder) / gv::utf8Path(name + num));
}

}
