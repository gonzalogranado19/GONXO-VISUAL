#pragma once

#include "ofMain.h"
#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace gv {

// Unidades compartidas entre la simulación y los gizmos del visor.
// Las distancias "iso" se miden en altos de imagen (1 = alto del visor), igual en X que en Y.
constexpr float kDropScale = 0.0004f;   // tamaño de gota -> radio de la mancha (en alto²)
constexpr float kWanderRange = 0.5f;    // recorrido 1 = media altura de imagen a cada lado
constexpr float kPushReference = 600.0f; // empuje que se dibuja como una flecha larga

// Un emisor suelta gotas de líquido. Se coloca en el visor como un objeto en Blender.
// Posiciones de 0 a 1 dentro del visor: x hacia la derecha, y hacia arriba (como en Blender).
struct Emitter {
	enum Type { Point = 0, Line = 1 };

	std::string name = "Emisor 1";
	int type = Point;
	glm::vec2 a { 0.5f, 0.9f };      // posición (Punto) o inicio (Línea)
	glm::vec2 b { 0.7f, 0.9f };      // final, solo para Línea
	float angle = 270.0f;            // dirección de salida en grados (0 = derecha, 90 = arriba, 270 = abajo)
	float spread = 30.0f;            // apertura del chorro en grados
	float push = 120.0f;             // empuje inicial
	float rate = 1.2f;               // gotas por segundo
	float dropSize = 3.5f;           // tamaño de gota
	float sizeVariation = 0.4f;      // 0..1
	float wanderAmount = 0.0f;       // recorrido: 0 = quieto, 1 = mucho
	float wanderSpeed = 0.45f;       // velocidad del recorrido
	ofFloatColor color = ofFloatColor(1.0f, 0.75f, 0.2f); // color de las gotas (estilos con color por gota)
	bool enabled = true;
	bool solo = false;
	uint32_t seed = 1;               // aleatorio propio: único en el proyecto
};

// Emisores equivalentes a las fuentes automáticas de la versión 0.1 (para convertir proyectos antiguos).
// direction: 0 abajo, 1 arriba, 2 lado, 3 diagonal. aspect = ancho / alto de la salida.
std::vector<Emitter> legacyEmitters(int direction, int sources, float rate, float dropSize, float push, float wander, float aspect);
float legacyGravityAngle(int direction);
// Emisores de un proyecto nuevo (los mismos que mostraba la 0.1 al arrancar).
std::vector<Emitter> defaultEmitters();
// Emisor nuevo con valores por defecto, apuntando hacia "angle". Para Línea, pos es el centro.
Emitter makeEmitter(int type, glm::vec2 pos, float angle, float aspect, uint32_t seed);

// Parámetros de la simulación y del aspecto del líquido.
// Los nombres coinciden con los que se ven en el panel de propiedades.
struct FluidParams {
	int palette = 0;     // índice en fluidPalettes()

	// Movimiento
	float speed = 1.0f;
	float viscosity = 0.6f;
	float curl = 1.5f;
	float fade = 0.12f;

	// Gravedad: hacia dónde cae el líquido. Sale de la imagen por el borde hacia el que cae.
	float gravityAngle = 270.0f; // grados (270 = abajo)
	float gravity = 80.0f;       // fuerza

	// Emisores de líquido
	std::vector<Emitter> emitters = defaultEmitters();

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

// Simulación de fluidos 2D en la GPU (Navier-Stokes, "stable fluids").
// La física se calcula a baja resolución; render() dibuja a cualquier tamaño.
class FluidSim {
public:
	~FluidSim();

	// outW/outH solo fijan la proporción; quality fija la resolución de simulación.
	bool setup(int outW, int outH, int quality);
	void reset(uint32_t seed);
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
	// Estado de cada emisor durante la simulación, con su propio generador aleatorio:
	// mover o cambiar un emisor no altera las gotas de los demás.
	struct EmitterState {
		std::mt19937 rng;
		float timer = 0, phase = 0;
		float rnd() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
	};

	bool buildShaders();
	void allocate(ofFbo& f, int w, int h);
	void clear(ofFbo& f);
	void pass(ofShader& sh, ofFbo& target, const std::function<void(ofShader&)>& uniforms);
	void splat(float x, float y, float vx, float vy, const ofFloatColor& col, float amount, float radius);
	void emit(float dt, const FluidParams& p);
	void spawnDrop(const Emitter& e, EmitterState& st, const FluidPalette& pal);

	ofShader shSplat, shAdvect, shDiv, shCurl, shVort, shForce, shPressure, shGrad, shScale, shEdge, shShow;
	Pair vel, dye, pres;
	ofFbo divergence, curlTex;
	GLuint vao = 0, vbo = 0;
	int simW = 0, simH = 0, dyeW = 0, dyeH = 0;
	bool ready = false;
	bool shadersBuilt = false;
	std::string error;

	uint32_t baseSeed = 1;
	std::map<uint32_t, EmitterState> states; // por Emitter::seed
	float simTime = 0;
};

}
