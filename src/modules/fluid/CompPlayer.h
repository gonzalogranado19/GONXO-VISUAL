#pragma once

#include "FluidNodes.h"
#include "FluidSim.h"
#include "core/Project.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gv {

// Reproduce una composición: una simulación por Fluido, avanzada fotograma a fotograma con pasos fijos. El mismo
// fotograma sale siempre igual (en el visor, al volver a él, como capa de la composición general y al exportar).
class CompPlayer {
public:
	// Prepara una simulación por Fluido. Vuelve al fotograma 0 si aparece un Fluido nuevo o cambian su calidad, el
	// tamaño de la salida o la variación; un Fluido borrado solo se quita. Llamarlo antes de step.
	void configure(const Composition& c, int outW, int outH);
	// Al fotograma 0.
	void reset();
	// Del fotograma frame() al siguiente, en subpasos de 1/60 s como mucho; cada subpaso con la animación y los
	// nodos de su instante.
	void step(const Composition& c, const NodeRegistry& reg);
	int frame() const { return simFrame; }

	FluidSim* sim(uint32_t fluid);
	// Tamaños de la simulación y de la tinta del primer Fluido (para el panel Información).
	glm::ivec2 simSize() const;
	glm::ivec2 dyeSize() const;
	// Último error al preparar una simulación (vacío si no hubo). Lo vacía.
	std::string takeError();

private:
	struct Entry {
		std::unique_ptr<FluidSim> sim;
		int quality = -1;
	};
	uint32_t seedFor(uint32_t fluid) const;

	std::map<uint32_t, Entry> sims; // por id de Fluido
	ofFbo collisionTotal;           // Colisión: lo que choca de todos los Fluidos, un canal por grupo
	int outW = 0, outH = 0;
	uint32_t seed = 0;
	int simFrame = 0;
	std::string error;
};

// Junta imágenes en la tarjeta gráfica: lo que llega a la Salida de una composición (Fluidos y Mezclar imágenes) y
// las capas de la composición general. Todo con color premultiplicado (transparente fuera del líquido).
class Compositor {
public:
	~Compositor();
	// Lo que llega a la Salida de la composición en target. withBackground: sobre el Fondo de la composición (visor
	// y exportación); sin él queda transparente fuera del líquido (como capa). view: como en FluidSim::render.
	void renderComp(CompPlayer& player, const CompDrive& d, ofFbo& target, const glm::vec4& view, bool withBackground);

	// Composición general: beginStack, y por cada capa visible de abajo arriba renderComp(..., layerTarget(), ...,
	// false) y pushLayer. endStack la pone sobre el fondo en target.
	void beginStack(int w, int h);
	ofFbo& layerTarget();
	void pushLayer(int blend, float opacity);
	void endStack(ofFbo& target, const ofFloatColor& background);

	// Libera la memoria de la tarjeta (al terminar una exportación grande).
	void release();

private:
	struct Slot {
		std::unique_ptr<ofFbo> fbo;
		bool used = false;
	};
	bool setupGl();
	void ensureSize(int w, int h);
	int acquire();
	void giveBack(int slot);
	ofFbo* fbo(int slot);
	int evalOp(CompPlayer& player, const CompDrive& d, int op, const glm::vec4& view, ofFbo* dest);
	void blendPass(ofFbo* a, ofFbo& b, int mode, float opacity, ofFbo& out);
	void overPass(ofFbo* c, const ofFloatColor* background, ofFbo& out); // background nullptr = copiar tal cual
	void draw(ofShader& sh, ofFbo& target);

	std::vector<Slot> pool;
	int w = 0, h = 0;
	int acc = -1, layer = -1;
	ofShader shBlend, shOver;
	unsigned int vao = 0, vbo = 0;
	bool glReady = false, glFailed = false;
};

}
