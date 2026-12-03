#pragma once

#include "ofMain.h"
#include <cstdint>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace gv {

// Parámetros de la simulación y del aspecto del líquido.
// Los nombres coinciden con los que se ven en el panel de propiedades.
struct FluidParams {
	int palette = 0;     // índice en fluidPalettes()
	int direction = 0;   // 0 abajo, 1 arriba, 2 lado, 3 diagonal

	// Movimiento
	float speed = 1.0f;
	float gravity = 80.0f;
	float viscosity = 0.6f;
	float curl = 1.5f;
	float fade = 0.12f;

	// Fuentes de líquido
	int sources = 3;
	float rate = 1.2f;      // gotas por segundo y fuente
	float dropSize = 3.5f;
	float push = 120.0f;    // empuje inicial
	float wander = 0.5f;    // recorrido de las fuentes

	// Superficie
	float shine = 1.2f;
	float relief = 12.0f;
	float edge = 0.22f;
	float metal = 0.8f;
	float shadow = 0.45f;
	ofFloatColor mainColor = ofFloatColor(0.788f, 0.541f, 0.114f);
	ofFloatColor background = ofFloatColor(0.043f, 0.035f, 0.024f);

	uint32_t seed = 1;
	int quality = 1;        // 0 normal, 1 alta, 2 máxima
};

struct FluidPalette {
	std::string name;
	ofFloatColor c1, c2, c3, bg;
	float metal;
	float ink;   // 1 = usa el color de cada gota (iridiscente)
	float sat;   // saturación de los colores de las gotas
};

const std::vector<FluidPalette>& fluidPalettes();
const std::vector<std::string>& fluidDirectionNames();

// Simulación de fluidos 2D en la GPU (Navier-Stokes, "stable fluids").
// La física se calcula a baja resolución; render() dibuja a cualquier tamaño.
class FluidSim {
public:
	~FluidSim();

	// outW/outH solo fijan la proporción; quality fija la resolución de simulación.
	bool setup(int outW, int outH, int quality);
	void reset(uint32_t seed, int sources);
	void update(float dt, const FluidParams& p);
	void render(ofFbo& target, const FluidParams& p);

	bool isReady() const { return ready; }
	glm::ivec2 simSize() const { return { simW, simH }; }
	glm::ivec2 dyeSize() const { return { dyeW, dyeH }; }
	const std::string& lastError() const { return error; }

private:
	struct Pair {
		ofFbo a, b;
		bool flipped = false;
		ofFbo& read() { return flipped ? b : a; }
		ofFbo& write() { return flipped ? a : b; }
		void swap() { flipped = !flipped; }
	};
	struct Emitter {
		float phase = 0, timer = 0, hue = 0;
	};

	bool buildShaders();
	void allocate(ofFbo& f, int w, int h);
	void clear(ofFbo& f);
	void pass(ofShader& sh, ofFbo& target, const std::function<void(ofShader&)>& uniforms);
	void splat(float x, float y, float vx, float vy, const ofFloatColor& col, float amount, float radius);
	void emit(float dt, const FluidParams& p);
	float rnd();

	ofShader shSplat, shAdvect, shDiv, shCurl, shVort, shForce, shPressure, shGrad, shScale, shEdge, shShow;
	Pair vel, dye, pres;
	ofFbo divergence, curlTex;
	GLuint vao = 0, vbo = 0;
	int simW = 0, simH = 0, dyeW = 0, dyeH = 0;
	bool ready = false;
	bool shadersBuilt = false;
	std::string error;

	std::mt19937 rng;
	std::vector<Emitter> emitters;
	float simTime = 0;
};

}
