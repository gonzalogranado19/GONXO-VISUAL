#include "CompPlayer.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

const int kNone = -1; // ninguna imagen (transparente)
const int kDest = -2; // la imagen ya está en el destino

const char* kVertex = R"(#version 330
in vec4 position;
out vec2 vUv;
void main(){
	vUv = position.xy * 0.5 + 0.5;
	gl_Position = vec4(position.xy, 0.0, 1.0);
})";

// Encima (B, con su opacidad) sobre Fondo (A), en color premultiplicado. Los modos son los de After Effects y
// Blender: Normal, Añadir, Pantalla, Multiplicar y Aclarar.
const char* kBlend = R"(#version 330
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uA;
uniform sampler2D uB;
uniform float hasA;
uniform int mode;
uniform float opacity;
void main(){
	vec4 A = hasA > 0.5 ? texture(uA, vUv) : vec4(0.0);
	vec4 B = texture(uB, vUv) * opacity;
	vec3 a = A.rgb, b = B.rgb;
	vec3 c;
	if (mode == 1) c = a + b;
	else if (mode == 2) c = a + b - a * b;
	else if (mode == 3) c = (1.0 - B.a) * a + (1.0 - A.a) * b + a * b;
	else if (mode == 4) c = (1.0 - B.a) * a + (1.0 - A.a) * b + max(B.a * a, A.a * b);
	else c = a * (1.0 - B.a) + b;
	fragColor = vec4(c, A.a + B.a - A.a * B.a);
})";

// La imagen sobre un color de fondo (opaca), o copiada tal cual (useBg = 0).
const char* kOver = R"(#version 330
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uC;
uniform float hasC;
uniform float useBg;
uniform vec3 bg;
void main(){
	vec4 c = hasC > 0.5 ? texture(uC, vUv) : vec4(0.0);
	fragColor = useBg > 0.5 ? vec4(c.rgb + bg * (1.0 - c.a), 1.0) : c;
})";

// Guarda y restaura lo que tocan los pases (framebuffer, viewport y mezcla).
struct GlState {
	GLint fbo = 0, viewport[4] = { 0, 0, 0, 0 }, blendFunc[4] = { 0, 0, 0, 0 };
	GLboolean blend = GL_FALSE;
	GlState() {
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
		glGetIntegerv(GL_VIEWPORT, viewport);
		glGetIntegerv(GL_BLEND_SRC_RGB, &blendFunc[0]);
		glGetIntegerv(GL_BLEND_DST_RGB, &blendFunc[1]);
		glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendFunc[2]);
		glGetIntegerv(GL_BLEND_DST_ALPHA, &blendFunc[3]);
		blend = glIsEnabled(GL_BLEND);
		glDisable(GL_BLEND);
	}
	~GlState() {
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
		glBlendFuncSeparate(blendFunc[0], blendFunc[1], blendFunc[2], blendFunc[3]);
		if (blend) glEnable(GL_BLEND);
		else glDisable(GL_BLEND);
	}
};

void clearFbo(ofFbo& f) {
	glBindFramebuffer(GL_FRAMEBUFFER, f.getId());
	glViewport(0, 0, GLsizei(f.getWidth()), GLsizei(f.getHeight()));
	glClearColor(0, 0, 0, 0);
	glClear(GL_COLOR_BUFFER_BIT);
}

}

//--------------------------------------------------------------
uint32_t CompPlayer::seedFor(uint32_t fluid) const {
	// El Fluido 1 usa la variación tal cual (así los proyectos antiguos salen igual); los demás, otra distinta.
	return seed + (fluid - 1) * 7919u;
}

void CompPlayer::configure(const Composition& c, int w, int h) {
	bool restart = false;
	if (w != outW || h != outH) {
		outW = w;
		outH = h;
		for (auto& entry : sims) entry.second.quality = -1; // se preparan de nuevo con el tamaño nuevo
	}
	if (c.seed != seed) {
		seed = c.seed;
		restart = true;
	}
	for (auto it = sims.begin(); it != sims.end();) {
		if (!c.fluid(it->first)) it = sims.erase(it);
		else ++it;
	}
	for (const auto& f : c.fluids) {
		Entry& e = sims[f.id];
		if (!e.sim) e.sim = std::make_unique<FluidSim>();
		if (e.quality == f.quality) continue;
		e.quality = f.quality;
		if (!e.sim->setup(outW, outH, f.quality)) error = e.sim->lastError();
		restart = true;
	}
	if (restart) reset();
}

void CompPlayer::reset() {
	for (auto& entry : sims) entry.second.sim->reset(seedFor(entry.first));
	simFrame = 0;
}

void CompPlayer::step(const Composition& c, const NodeRegistry& reg) {
	const int fps = std::max(c.timeline.fps, 1);
	const int n = std::max(1, int(std::ceil(60.0 / fps)));
	const float dt = 1.0f / float(fps * n);
	for (int k = 0; k < n; ++k) {
		const CompDrive d = compDriveAt(c, reg, simFrame + double(k) / n);
		// Colisión: primero se suma lo que choca de todos los Fluidos (como está ahora); después avanza cada uno. Así
		// da igual en qué orden se calculan y el mismo fotograma sale siempre igual.
		const ofTexture* total = nullptr;
		glm::ivec2 size(0);
		for (auto& entry : sims) {
			const FluidLive* live = d.fluid(entry.first);
			if (live && live->collision.active() && entry.second.sim->isReady()) size = glm::max(size, entry.second.sim->simSize());
		}
		if (size.x > 0) {
			if (!collisionTotal.isAllocated() || int(collisionTotal.getWidth()) != size.x || int(collisionTotal.getHeight()) != size.y) {
				FluidSim::allocate(collisionTotal, size.x, size.y);
			}
			FluidSim::clear(collisionTotal);
			for (auto& entry : sims) {
				const FluidLive* live = d.fluid(entry.first);
				if (live && live->collision.active()) entry.second.sim->addBodies(collisionTotal, live->collision);
			}
			total = &collisionTotal.getTexture();
		}
		for (auto& entry : sims) {
			const FluidLive* live = d.fluid(entry.first);
			if (live) entry.second.sim->update(dt * live->params.speed, live->params, live->emitters, &live->collision, total);
		}
	}
	++simFrame;
}

FluidSim* CompPlayer::sim(uint32_t fluid) {
	const auto it = sims.find(fluid);
	return it == sims.end() ? nullptr : it->second.sim.get();
}

glm::ivec2 CompPlayer::simSize() const {
	return sims.empty() ? glm::ivec2(0) : sims.begin()->second.sim->simSize();
}

glm::ivec2 CompPlayer::dyeSize() const {
	return sims.empty() ? glm::ivec2(0) : sims.begin()->second.sim->dyeSize();
}

std::string CompPlayer::takeError() {
	std::string e;
	e.swap(error);
	return e;
}

//--------------------------------------------------------------
Compositor::~Compositor() {
	if (vao) glDeleteVertexArrays(1, &vao);
	if (vbo) glDeleteBuffers(1, &vbo);
}

bool Compositor::setupGl() {
	if (glReady) return true;
	if (glFailed) return false;
	for (auto* item : { &shBlend, &shOver }) {
		const char* body = item == &shBlend ? kBlend : kOver;
		bool ok = item->setupShaderFromSource(GL_VERTEX_SHADER, kVertex) && item->setupShaderFromSource(GL_FRAGMENT_SHADER, body);
		if (ok) {
			item->bindDefaults();
			ok = item->linkProgram();
		}
		if (!ok) {
			ofLogError("Compositor") << "No se pudo compilar el shader de mezcla";
			glFailed = true;
			return false;
		}
	}
	const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	glGenVertexArrays(1, &vao);
	glGenBuffers(1, &vbo);
	glBindVertexArray(vao);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glReady = true;
	return true;
}

void Compositor::ensureSize(int width, int height) {
	if (width == w && height == h) return;
	pool.clear();
	acc = layer = kNone;
	w = width;
	h = height;
}

int Compositor::acquire() {
	for (int i = 0; i < int(pool.size()); ++i) {
		if (!pool[i].used) {
			pool[i].used = true;
			return i;
		}
	}
	Slot s;
	s.fbo = std::make_unique<ofFbo>();
	ofFboSettings fs;
	fs.width = std::max(w, 1);
	fs.height = std::max(h, 1);
	fs.internalformat = GL_RGBA16F; // la tinta luminosa pasa de 1 y se suma sin cortarse
	fs.textureTarget = GL_TEXTURE_2D;
	fs.minFilter = GL_LINEAR;
	fs.maxFilter = GL_LINEAR;
	fs.wrapModeHorizontal = GL_CLAMP_TO_EDGE;
	fs.wrapModeVertical = GL_CLAMP_TO_EDGE;
	fs.useDepth = false;
	fs.useStencil = false;
	fs.numSamples = 0;
	s.fbo->allocate(fs);
	s.used = true;
	pool.push_back(std::move(s));
	return int(pool.size()) - 1;
}

void Compositor::giveBack(int slot) {
	if (slot >= 0 && slot < int(pool.size())) pool[slot].used = false;
}

ofFbo* Compositor::fbo(int slot) {
	return slot >= 0 && slot < int(pool.size()) ? pool[slot].fbo.get() : nullptr;
}

void Compositor::release() {
	pool.clear();
	acc = layer = kNone;
	w = h = 0;
}

void Compositor::draw(ofShader& sh, ofFbo& target) {
	glBindFramebuffer(GL_FRAMEBUFFER, target.getId());
	glViewport(0, 0, GLsizei(target.getWidth()), GLsizei(target.getHeight()));
	glBindVertexArray(vao);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	sh.end();
}

void Compositor::blendPass(ofFbo* a, ofFbo& b, int mode, float opacity, ofFbo& out) {
	shBlend.begin();
	shBlend.setUniformTexture("uA", (a ? *a : b).getTexture(), 0);
	shBlend.setUniformTexture("uB", b.getTexture(), 1);
	shBlend.setUniform1f("hasA", a ? 1.0f : 0.0f);
	shBlend.setUniform1i("mode", mode);
	shBlend.setUniform1f("opacity", std::clamp(opacity, 0.0f, 1.0f));
	draw(shBlend, out);
}

void Compositor::overPass(ofFbo* c, const ofFloatColor* background, ofFbo& out) {
	if (!c && !background) {
		clearFbo(out);
		return;
	}
	shOver.begin();
	if (c) shOver.setUniformTexture("uC", c->getTexture(), 0);
	shOver.setUniform1f("hasC", c ? 1.0f : 0.0f);
	shOver.setUniform1f("useBg", background ? 1.0f : 0.0f);
	if (background) shOver.setUniform3f("bg", background->r, background->g, background->b);
	draw(shOver, out);
}

// Lo que sale de un nodo de imagen: kNone (nada), kDest (escrito en dest) o el FBO del almacén donde está.
int Compositor::evalOp(CompPlayer& player, const CompDrive& d, int i, const glm::vec4& view, ofFbo* dest) {
	if (i < 0 || i >= int(d.ops.size())) return kNone;
	const ImageOp& op = d.ops[i];
	if (op.kind == ImageOp::Fluid) {
		FluidSim* sim = player.sim(op.fluid);
		const FluidLive* live = d.fluid(op.fluid);
		if (!sim || !live || !sim->isReady()) return kNone;
		if (dest) {
			sim->render(*dest, live->params, view, &live->emitters);
			return kDest;
		}
		const int s = acquire();
		sim->render(*fbo(s), live->params, view, &live->emitters);
		return s;
	}
	const int a = evalOp(player, d, op.a, view, nullptr);
	const int b = evalOp(player, d, op.b, view, nullptr);
	if (b == kNone || op.opacity <= 0.0f) {
		// Nada encima: queda el Fondo.
		giveBack(b);
		if (a == kNone || !dest) return a;
		overPass(fbo(a), nullptr, *dest);
		giveBack(a);
		return kDest;
	}
	const int s = dest ? kDest : acquire();
	blendPass(fbo(a), *fbo(b), op.blend, op.opacity, dest ? *dest : *fbo(s));
	giveBack(a);
	giveBack(b);
	return s;
}

void Compositor::renderComp(CompPlayer& player, const CompDrive& d, ofFbo& target, const glm::vec4& view, bool withBackground) {
	if (!target.isAllocated()) return;
	GlState state;
	if (!setupGl()) {
		clearFbo(target);
		return;
	}
	ensureSize(int(target.getWidth()), int(target.getHeight()));
	if (withBackground) {
		const int r = evalOp(player, d, d.root, view, nullptr);
		overPass(fbo(r), &d.background, target);
		giveBack(r);
	} else if (evalOp(player, d, d.root, view, &target) == kNone) {
		clearFbo(target);
	}
}

void Compositor::beginStack(int width, int height) {
	ensureSize(width, height);
	giveBack(acc);
	giveBack(layer);
	acc = layer = kNone;
}

ofFbo& Compositor::layerTarget() {
	giveBack(layer);
	layer = acquire();
	return *fbo(layer);
}

void Compositor::pushLayer(int mode, float opacity) {
	if (layer == kNone) return;
	GlState state;
	if (!setupGl()) return;
	if (opacity > 0.0f) {
		const int s = acquire();
		blendPass(fbo(acc), *fbo(layer), mode, opacity, *fbo(s));
		giveBack(acc);
		acc = s;
	}
	giveBack(layer);
	layer = kNone;
}

void Compositor::endStack(ofFbo& target, const ofFloatColor& background) {
	if (target.isAllocated()) {
		GlState state;
		if (setupGl()) overPass(fbo(acc), &background, target);
		else clearFbo(target);
	}
	giveBack(acc);
	giveBack(layer);
	acc = layer = kNone;
}

}
