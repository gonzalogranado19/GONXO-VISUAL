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
	enum Type { Point = 0, Line = 1 };   // Forma
	// Tipo (formato 6). Los números se guardan en el proyecto: no cambiarlos.
	enum Mode { Drops = 0, Shots = 1, Stream = 2, Single = 3 };
	enum ColorMode { FixedColor = 0, RandomColor = 1, WheelColor = 2 };

	std::string name = "Emisor 1";
	int type = Point;
	int mode = Drops;                // Gotas, Disparos, Chorro continuo o Disparo único
	glm::vec2 a { 0.5f, 0.9f };      // posición (Punto) o inicio (Línea)
	glm::vec2 b { 0.7f, 0.9f };      // final, solo para Línea
	float angle = 270.0f;            // dirección de salida en grados (0 = derecha, 90 = arriba, 270 = abajo)
	float spread = 30.0f;            // apertura del chorro en grados (360 = cualquier dirección)
	float push = 120.0f;             // empuje inicial
	float rate = 1.2f;               // Gotas: gotas por segundo. Chorro continuo: caudal
	float dropSize = 3.5f;           // tamaño de gota (grosor del chorro en los demás tipos)
	float sizeVariation = 0.4f;      // 0..1
	float shotLength = 0.35f;        // segundos que dura cada disparo (Disparos y Disparo único)
	int shotCount = 0;               // disparos en total (0 = sin fin)
	float shotStart = 0.0f;          // segundo en el que empieza: primer disparo, disparo único o chorro (0 = enseguida)
	float interval = 1.0f;           // Disparos: segundos entre un disparo y el siguiente
	float irregularity = 0.0f;       // Disparos: 0 = separación exacta; 1 = entre la mitad y vez y media, al azar
	float streamLength = 0.0f;       // Chorro continuo: segundos que dura (0 = sin fin)
	float scatter = 0.0f;            // zona: 0 = sale del emisor, 1 = de cualquier sitio de la imagen
	float wanderAmount = 0.0f;       // recorrido: 0 = quieto, 1 = mucho
	float wanderSpeed = 0.45f;       // velocidad del recorrido
	ofFloatColor color = ofFloatColor(1.0f, 0.75f, 0.2f); // color del líquido (en todos los estilos)
	int colorMode = FixedColor;      // Fijo, Al azar (tono nuevo cada vez) o Rueda (el tono avanza)
	float hueStep = 137.5f;          // grados que avanza el tono en modo Rueda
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
// Emisor de disparos ya preparado: chorros de un color nuevo, en cualquier dirección, desde una zona amplia.
Emitter makeShotEmitter(glm::vec2 pos, float aspect, uint32_t seed);
// Emisor nuevo de un tipo (Emitter::Mode) y una forma (Emitter::Type), con valores pensados para ese tipo.
// angle: dirección para Gotas y Chorro continuo (la de la gravedad).
Emitter makeEmitterOfMode(int mode, int type, glm::vec2 pos, float angle, float aspect, uint32_t seed);
// Tipos en el orden de la interfaz (Gotas, Chorro continuo, Disparos, Disparo único) y sus nombres.
const std::vector<int>& emitterModeOrder();
const char* emitterModeLabel(int mode);
// Nombre de los emisores nuevos de ese tipo («Chorro» -> «Chorro 1», «Chorro 2»...).
const char* emitterModeBaseName(int mode);
// Entradas de los menús Añadir (Mayús+A en el visor y en Nodos, y «+ Añadir» en Propiedades).
struct EmitterAddKind {
	int mode, shape;
	const char* label;
	const char* help;
};
const std::vector<EmitterAddKind>& emitterAddKinds();

// Un Fluido: su simulación y la textura del líquido (v0.7: puede haber varios en una composición).
// Los nombres coinciden con los que se ven en el panel de propiedades. El color lo pone cada emisor.
struct FluidParams {
	uint32_t id = 1;              // número del Fluido en su composición (su nodo y sus rutas "fluid.<id>.")
	std::string name = "Fluido 1";
	int palette = 0;     // estilo: índice en fluidPalettes()

	// Movimiento
	float speed = 1.0f;
	float viscosity = 0.6f;
	float curl = 1.5f;
	float fade = 0.12f;

	// Gravedad: hacia dónde cae el líquido. Sale de la imagen por el borde hacia el que cae,
	// salvo con paredes cerradas: entonces choca y resbala por los bordes.
	float gravityAngle = 270.0f; // grados (270 = abajo)
	float gravity = 80.0f;       // fuerza
	bool closedWalls = false;

	// Superficie (estilos de líquido)
	float shine = 1.2f;
	float relief = 12.0f;
	float edge = 0.22f;
	float metal = 0.8f;
	float shadow = 0.45f;

	// Superficie del estilo «Tinta luminosa»
	float inkGain = 1.0f;     // intensidad: cuánto brilla la tinta
	float inkRelief = 0.5f;   // relieve suave

	// Resplandor, como el Glow de After Effects (todos los estilos)
	float glow = 0.0f;           // intensidad (0 = sin resplandor)
	float glowRadius = 0.6f;     // radio 0..1
	float glowThreshold = 0.35f; // umbral 0..1: solo brilla lo que pasa de aquí

	int quality = 1;        // 0 normal, 1 alta, 2 máxima, 3 ultra
};

// Estilo: la textura del líquido. No pone colores: el color es siempre el de los emisores.
struct FluidPalette {
	std::string name;
	float metal;     // metalizado que pone el estilo al elegirlo
	float dark;      // color en las zonas sin luz (0 = negro, 1 = el color tal cual)
	float highlight; // reflejos: 0 = del color del líquido, 1 = blancos
	float emissive;  // 1 = tinta luminosa: el color brilla tal cual
	float glow;      // resplandor que pone el estilo al elegirlo
	// Solo para abrir proyectos de antes de la v0.7: saturación con la que se veían los colores de los emisores
	// (0 = no se veían: el líquido era del «Color principal»).
	float legacySat;
};

const std::vector<FluidPalette>& fluidPalettes();
// Elegir un estilo: pone su metalizado y su resplandor. Ningún color.
void applyStyle(FluidParams& f, int palette);
bool emissiveStyle(const FluidParams& f);

// El mismo color con la saturación multiplicada por k (para abrir proyectos antiguos).
ofFloatColor scaleSaturation(const ofFloatColor& c, float k);

// Ejemplo «Tinta y disparos»: tinta luminosa, un emisor de disparos y paredes cerradas,
// parecido al vídeo de referencia de Gonzalo. aspect = ancho / alto de la salida.
void inkShotsExample(float aspect, FluidParams& fluid, std::vector<Emitter>& emitters);

// Simulación de fluidos 2D en la GPU (Navier-Stokes, "stable fluids").
// La física se calcula a baja resolución; render() dibuja a cualquier tamaño.
class FluidSim {
public:
	~FluidSim();

	// outW/outH solo fijan la proporción; quality fija la resolución de simulación.
	bool setup(int outW, int outH, int quality);
	void reset(uint32_t seed);
	// emitters: los que sueltan líquido en este Fluido (los ocultos y los que no van en «Solo», ya quitados).
	void update(float dt, const FluidParams& p, const std::vector<Emitter>& emitters);
	// view: parte de la imagen que se dibuja en target (x, y, ancho, alto; 0..1 con y hacia arriba).
	// Por defecto, la imagen entera. El visor ampliado dibuja solo lo que se ve.
	// Sale con transparencia (color premultiplicado): fuera del líquido no hay nada; la sombra es negro a medias.
	void render(ofFbo& target, const FluidParams& p, const glm::vec4& view = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));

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
		float hue = -1.0f;            // tono actual en modo Rueda (-1 = aún no empezó)
		// Disparo en curso: la fuente avanza y deja un chorro de tinta.
		float shotLeft = 0, shotPush = 0, shotRadius = 0;
		int shotsFired = 0;           // disparos lanzados desde que empezó la simulación
		glm::vec2 shotPos { 0.0f }, shotDir { 0.0f };
		ofFloatColor shotColor;
		bool streaming = false;       // Chorro continuo: está soltando líquido
		float streamStart = 0.0f;     // segundo en el que empezó el chorro
		float streamHue = 0.0f;       // tono del chorro en el modo de color Al azar
		float rnd() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
	};

	bool buildShaders();
	void allocate(ofFbo& f, int w, int h);
	void clear(ofFbo& f);
	void pass(ofShader& sh, ofFbo& target, const std::function<void(ofShader&)>& uniforms);
	// replaceVel: la velocidad se fija (chorro constante) en vez de sumarse.
	void splat(float x, float y, float vx, float vy, const ofFloatColor& col, float amount, float radius, bool replaceVel = false);
	// Igual, pero a lo largo del segmento a-b (con a = b es un splat normal).
	void splatSegment(glm::vec2 a, glm::vec2 b, glm::vec2 vel, const ofFloatColor& col, float amount, float radius, bool replaceVel);
	void emit(float dt, const std::vector<Emitter>& emitters);
	void emitShots(const Emitter& e, EmitterState& st, float dt);
	void emitStream(const Emitter& e, EmitterState& st, float dt);
	glm::vec2 spawnPos(const Emitter& e, EmitterState& st);
	ofFloatColor pickColor(const Emitter& e, EmitterState& st);
	void spawnDrop(const Emitter& e, EmitterState& st);
	void startShot(const Emitter& e, EmitterState& st);
	void advanceShot(EmitterState& st, float dt);
	void show(ofFbo& target, const FluidParams& p, float glowAmount, const glm::vec4& view = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
	float buildGlow(const FluidParams& p); // devuelve el factor que normaliza el resplandor

	ofShader shSplat, shAdvect, shDiv, shCurl, shVort, shForce, shPressure, shGrad, shScale, shEdge, shShow;
	ofShader shGlowPre, shGlowDown, shGlowUp;
	Pair vel, dye, pres;
	ofFbo divergence, curlTex;
	ofFbo look;                   // la imagen a resolución de tinta, de donde sale el resplandor
	std::vector<ofFbo> glowLevels; // mitad, cuarto, octavo... de la tinta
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
