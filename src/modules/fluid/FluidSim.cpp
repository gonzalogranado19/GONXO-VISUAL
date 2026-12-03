#include "FluidSim.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

ofFloatColor hex(int h) {
	return ofFloatColor(((h >> 16) & 255) / 255.0f, ((h >> 8) & 255) / 255.0f, (h & 255) / 255.0f);
}

// Dirección en la que cae el líquido y bordes por los que sale (izq, der, abajo, arriba).
struct Direction {
	glm::vec2 d;
	glm::vec4 exits;
};
const Direction kDirections[] = {
	{ { 0.0f, -1.0f }, { 0, 0, 1, 0 } },   // abajo
	{ { 0.0f, 1.0f }, { 0, 0, 0, 1 } },    // arriba
	{ { 1.0f, 0.0f }, { 0, 1, 0, 0 } },    // lado
	{ { 0.6f, -0.8f }, { 0, 1, 1, 0 } },   // diagonal
};

const char* kVertex = R"(#version 330
in vec4 position;
uniform vec2 texel;
out vec2 vUv; out vec2 vL; out vec2 vR; out vec2 vT; out vec2 vB;
void main(){
	vUv = position.xy * 0.5 + 0.5;
	vL = vUv - vec2(texel.x, 0.0); vR = vUv + vec2(texel.x, 0.0);
	vT = vUv + vec2(0.0, texel.y); vB = vUv - vec2(0.0, texel.y);
	gl_Position = vec4(position.xy, 0.0, 1.0);
})";

const char* kHead = "#version 330\nin vec2 vUv; in vec2 vL; in vec2 vR; in vec2 vT; in vec2 vB;\nout vec4 fragColor;\n";

const char* kSplat = R"(
uniform sampler2D uT; uniform float aspect; uniform float radius; uniform vec4 color; uniform vec2 point;
void main(){ vec2 p = vUv - point; p.x *= aspect; fragColor = texture(uT, vUv) + color * exp(-dot(p, p) / radius); })";

const char* kAdvect = R"(
uniform sampler2D uV; uniform sampler2D uS; uniform vec2 vTexel; uniform float dt; uniform float diss;
void main(){ vec2 c = vUv - dt * texture(uV, vUv).xy * vTexel; fragColor = texture(uS, c) / (1.0 + diss * dt); })";

const char* kDivergence = R"(
uniform sampler2D uV;
void main(){
	float L = texture(uV, vL).x, R = texture(uV, vR).x, T = texture(uV, vT).y, B = texture(uV, vB).y;
	vec2 C = texture(uV, vUv).xy;
	if (vL.x < 0.0) L = -C.x; if (vR.x > 1.0) R = -C.x; if (vT.y > 1.0) T = -C.y; if (vB.y < 0.0) B = -C.y;
	fragColor = vec4(0.5 * (R - L + T - B), 0.0, 0.0, 1.0);
})";

const char* kCurl = R"(
uniform sampler2D uV;
void main(){
	float L = texture(uV, vL).y, R = texture(uV, vR).y, T = texture(uV, vT).x, B = texture(uV, vB).x;
	fragColor = vec4(0.5 * (R - L - T + B), 0.0, 0.0, 1.0);
})";

const char* kVorticity = R"(
uniform sampler2D uV; uniform sampler2D uC; uniform float curl; uniform float dt;
void main(){
	float L = texture(uC, vL).x, R = texture(uC, vR).x, T = texture(uC, vT).x, B = texture(uC, vB).x, C = texture(uC, vUv).x;
	vec2 f = 0.5 * vec2(abs(T) - abs(B), abs(R) - abs(L));
	f /= length(f) + 1e-4; f *= curl * C; f.y *= -1.0;
	fragColor = vec4(clamp(texture(uV, vUv).xy + f * dt, -1000.0, 1000.0), 0.0, 1.0);
})";

const char* kForce = R"(
uniform sampler2D uV; uniform sampler2D uD; uniform vec2 g; uniform float dt;
void main(){ float d = min(texture(uD, vUv).a, 1.5); fragColor = vec4(texture(uV, vUv).xy + g * d * dt, 0.0, 1.0); })";

const char* kPressure = R"(
uniform sampler2D uP; uniform sampler2D uD;
void main(){
	float L = texture(uP, vL).x, R = texture(uP, vR).x, T = texture(uP, vT).x, B = texture(uP, vB).x;
	fragColor = vec4((L + R + B + T - texture(uD, vUv).x) * 0.25, 0.0, 0.0, 1.0);
})";

const char* kGradient = R"(
uniform sampler2D uP; uniform sampler2D uV;
void main(){
	float L = texture(uP, vL).x, R = texture(uP, vR).x, T = texture(uP, vT).x, B = texture(uP, vB).x;
	fragColor = vec4(texture(uV, vUv).xy - vec2(R - L, T - B), 0.0, 1.0);
})";

const char* kScale = R"(
uniform sampler2D uT; uniform float k;
void main(){ fragColor = k * texture(uT, vUv); })";

const char* kEdge = R"(
uniform sampler2D uT; uniform vec4 ex; uniform float w;
void main(){
	float f = 1.0;
	f *= mix(1.0, smoothstep(0.0, w, vUv.x), ex.x);
	f *= mix(1.0, smoothstep(0.0, w, 1.0 - vUv.x), ex.y);
	f *= mix(1.0, smoothstep(0.0, w, vUv.y), ex.z);
	f *= mix(1.0, smoothstep(0.0, w, 1.0 - vUv.y), ex.w);
	fragColor = texture(uT, vUv) * mix(0.86, 1.0, f);
})";

// Material líquido: relieve a partir de la densidad, brillo especular, reflejo de estudio y sombra.
const char* kShow = R"(
uniform sampler2D uD; uniform vec2 dTexel;
uniform vec3 bg; uniform vec3 c1; uniform vec3 c2; uniform vec3 c3;
uniform float metal; uniform float shine; uniform float relief; uniform float edge; uniform float ink; uniform float shadow;
float h(vec2 p){ return texture(uD, p).a; }
void main(){
	vec4 c = texture(uD, vUv); float a = c.a;
	float hx = h(vUv + vec2(dTexel.x, 0.0)) - h(vUv - vec2(dTexel.x, 0.0));
	float hy = h(vUv + vec2(0.0, dTexel.y)) - h(vUv - vec2(0.0, dTexel.y));
	vec3 n = normalize(vec3(-hx * relief, -hy * relief, 1.0));
	vec3 L = normalize(vec3(-0.45, 0.65, 0.9));
	float dif = max(dot(n, L), 0.0);
	float sp = pow(max(dot(n, normalize(L + vec3(0.0, 0.0, 1.0))), 0.0), 70.0) * shine;
	vec3 r = reflect(vec3(0.0, 0.0, -1.0), n);
	float b1 = (r.y - 0.45) * 7.0, b2 = (r.x + 0.55) * 6.0;
	float env = smoothstep(-0.5, 0.9, r.y) * 0.8 + 0.9 * exp(-b1 * b1) + 0.45 * exp(-b2 * b2);
	vec3 base = mix(c1, c2, smoothstep(0.0, 0.8, a));
	vec3 ic = c.rgb / max(a, 1e-3);
	base = mix(base, ic, ink);
	vec3 mc = mix(c1 * 0.4, mix(c3, c2, 0.35), clamp(env, 0.0, 1.0)) + c3 * max(env - 1.0, 0.0);
	mc *= mix(vec3(1.0), ic * 1.4, ink * 0.6);
	float rim = 1.0 - n.z;
	vec3 col = mix(base * (0.3 + 0.8 * dif), mc, metal) + sp * c3 + rim * rim * 0.35 * c3;
	float cov = smoothstep(edge * 0.45, edge, a);
	float s = smoothstep(0.0, edge, texture(uD, vUv + vec2(-0.006, 0.01)).a);
	vec3 b = bg * (1.0 - shadow * s * (1.0 - cov));
	fragColor = vec4(mix(b, col, cov), 1.0);
})";

glm::ivec2 dims(int base, float aspect) {
	if (aspect >= 1.0f) return { int(std::round(base * aspect)), base };
	return { base, int(std::round(base / aspect)) };
}

ofFloatColor hsv(float h, float s, float v) {
	auto f = [&](float n) {
		float k = std::fmod(n + h * 6.0f, 6.0f);
		return v - v * s * std::max(0.0f, std::min({ k, 4.0f - k, 1.0f }));
	};
	return ofFloatColor(f(5), f(3), f(1));
}

}

const std::vector<FluidPalette>& fluidPalettes() {
	static const std::vector<FluidPalette> p = {
		{ "Oro líquido", hex(0x2e1903), hex(0xc98a1d), hex(0xfff0c2), hex(0x0b0906), 0.80f, 0.0f, 0.0f },
		{ "Mercurio", hex(0x15181d), hex(0x8f98a3), hex(0xffffff), hex(0x07080a), 0.95f, 0.0f, 0.0f },
		{ "Miel", hex(0x4a1c02), hex(0xe3890f), hex(0xffe6a6), hex(0x120a04), 0.30f, 0.0f, 0.0f },
		{ "Iridiscente", hex(0x101014), hex(0xffffff), hex(0xffffff), hex(0x06060a), 0.35f, 1.0f, 0.85f },
		{ "Lava", hex(0x2a0402), hex(0xff3e12), hex(0xffd27a), hex(0x050202), 0.20f, 0.0f, 0.0f },
		{ "Perla", hex(0x8a85a3), hex(0xf1e8ef), hex(0xffffff), hex(0x17151d), 0.55f, 0.35f, 0.35f },
	};
	return p;
}

const std::vector<std::string>& fluidDirectionNames() {
	static const std::vector<std::string> n = { "Abajo", "Arriba", "Lado", "Diagonal" };
	return n;
}

FluidSim::~FluidSim() {
	if (vbo) glDeleteBuffers(1, &vbo);
	if (vao) glDeleteVertexArrays(1, &vao);
}

bool FluidSim::buildShaders() {
	struct Item {
		ofShader* sh;
		const char* body;
		const char* name;
	};
	const Item items[] = {
		{ &shSplat, kSplat, "splat" }, { &shAdvect, kAdvect, "advect" }, { &shDiv, kDivergence, "divergence" },
		{ &shCurl, kCurl, "curl" }, { &shVort, kVorticity, "vorticity" }, { &shForce, kForce, "force" },
		{ &shPressure, kPressure, "pressure" }, { &shGrad, kGradient, "gradient" }, { &shScale, kScale, "scale" },
		{ &shEdge, kEdge, "edge" }, { &shShow, kShow, "show" },
	};
	for (const auto& it : items) {
		bool ok = it.sh->setupShaderFromSource(GL_VERTEX_SHADER, kVertex)
			&& it.sh->setupShaderFromSource(GL_FRAGMENT_SHADER, std::string(kHead) + it.body);
		if (ok) {
			it.sh->bindDefaults();
			ok = it.sh->linkProgram();
		}
		if (!ok) {
			error = std::string("No se pudo compilar el shader ") + it.name + " (ver gonxovisual.log)";
			ofLogError("FluidSim") << error;
			return false;
		}
	}
	// Un cuadrado que cubre toda la pantalla, en el atributo 0 ("position" en ofShader).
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
	return true;
}

void FluidSim::allocate(ofFbo& f, int w, int h) {
	ofFboSettings s;
	s.width = w;
	s.height = h;
	s.internalformat = GL_RGBA16F;
	s.textureTarget = GL_TEXTURE_2D;
	s.minFilter = GL_LINEAR;
	s.maxFilter = GL_LINEAR;
	s.wrapModeHorizontal = GL_CLAMP_TO_EDGE;
	s.wrapModeVertical = GL_CLAMP_TO_EDGE;
	s.useDepth = false;
	s.useStencil = false;
	s.numSamples = 0;
	f.allocate(s);
	clear(f);
}

void FluidSim::clear(ofFbo& f) {
	GLint prev = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev);
	glBindFramebuffer(GL_FRAMEBUFFER, f.getId());
	glClearColor(0, 0, 0, 0);
	glClear(GL_COLOR_BUFFER_BIT);
	glBindFramebuffer(GL_FRAMEBUFFER, prev);
}

bool FluidSim::setup(int outW, int outH, int quality) {
	ready = false;
	if (!shadersBuilt) {
		if (!buildShaders()) return false;
		shadersBuilt = true;
	}
	static const int kSim[] = { 112, 144, 192 };
	static const int kDye[] = { 640, 960, 1400 };
	quality = std::clamp(quality, 0, 2);
	float aspect = float(std::max(outW, 1)) / float(std::max(outH, 1));
	glm::ivec2 s = dims(kSim[quality], aspect), d = dims(kDye[quality], aspect);
	simW = s.x;
	simH = s.y;
	dyeW = d.x;
	dyeH = d.y;
	allocate(vel.a, simW, simH);
	allocate(vel.b, simW, simH);
	allocate(pres.a, simW, simH);
	allocate(pres.b, simW, simH);
	allocate(divergence, simW, simH);
	allocate(curlTex, simW, simH);
	allocate(dye.a, dyeW, dyeH);
	allocate(dye.b, dyeW, dyeH);
	ready = true;
	ofLogNotice("FluidSim") << "simulación " << simW << "x" << simH << ", tinta " << dyeW << "x" << dyeH;
	return true;
}

void FluidSim::reset(uint32_t seed, int sources) {
	rng.seed(seed);
	simTime = 0;
	std::mt19937 er(seed * 977u + uint32_t(sources));
	std::uniform_real_distribution<float> u(0.0f, 1.0f);
	emitters.assign(std::max(sources, 1), Emitter {});
	for (auto& e : emitters) {
		e.phase = u(er) * float(TWO_PI);
		e.timer = u(er);
		e.hue = u(er);
	}
	if (!ready) return;
	for (ofFbo* f : { &vel.a, &vel.b, &pres.a, &pres.b, &divergence, &curlTex, &dye.a, &dye.b }) clear(*f);
}

float FluidSim::rnd() {
	return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
}

void FluidSim::pass(ofShader& sh, ofFbo& target, const std::function<void(ofShader&)>& uniforms) {
	glBindFramebuffer(GL_FRAMEBUFFER, target.getId());
	glViewport(0, 0, GLsizei(target.getWidth()), GLsizei(target.getHeight()));
	sh.begin();
	uniforms(sh);
	glBindVertexArray(vao);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	sh.end();
}

void FluidSim::splat(float x, float y, float vx, float vy, const ofFloatColor& col, float amount, float radius) {
	const float aspect = float(dyeW) / float(dyeH);
	pass(shSplat, vel.write(), [&](ofShader& s) {
		s.setUniformTexture("uT", vel.read().getTexture(), 0);
		s.setUniform2f("texel", 1.0f / simW, 1.0f / simH);
		s.setUniform1f("aspect", aspect);
		s.setUniform1f("radius", radius);
		s.setUniform4f("color", vx, vy, 0.0f, 0.0f);
		s.setUniform2f("point", x, y);
	});
	vel.swap();
	pass(shSplat, dye.write(), [&](ofShader& s) {
		s.setUniformTexture("uT", dye.read().getTexture(), 0);
		s.setUniform2f("texel", 1.0f / dyeW, 1.0f / dyeH);
		s.setUniform1f("aspect", aspect);
		s.setUniform1f("radius", radius);
		s.setUniform4f("color", col.r * amount, col.g * amount, col.b * amount, amount);
		s.setUniform2f("point", x, y);
	});
	dye.swap();
}

void FluidSim::emit(float dt, const FluidParams& p) {
	if (int(emitters.size()) != std::max(p.sources, 1)) reset(p.seed, p.sources);
	const auto& pal = fluidPalettes()[std::clamp(p.palette, 0, int(fluidPalettes().size()) - 1)];
	const int dirIndex = std::clamp(p.direction, 0, 3);
	const glm::vec2 d = kDirections[dirIndex].d;
	const glm::vec2 perp(-d.y, d.x);
	const float n = float(emitters.size());
	for (size_t i = 0; i < emitters.size(); ++i) {
		Emitter& e = emitters[i];
		e.timer -= dt * p.rate;
		if (e.timer > 0) continue;
		e.timer += 0.5f + rnd();
		float u = (i + 0.5f) / n + std::sin(simTime * 0.45f + e.phase) * p.wander * 0.8f / n + (rnd() - 0.5f) * 0.03f;
		float x, y;
		if (dirIndex == 2) {
			x = 0.03f;
			y = ofClamp(u, 0.03f, 0.97f);
		} else if (dirIndex == 3) {
			x = ofClamp(u * 0.75f, 0.02f, 0.75f);
			y = 0.97f;
		} else {
			x = ofClamp(u, 0.03f, 0.97f);
			y = dirIndex == 0 ? 0.97f : 0.03f;
		}
		const float f = p.push * (0.6f + 0.8f * rnd());
		const float side = (rnd() - 0.5f) * p.push * 0.5f;
		ofFloatColor col(1, 1, 1);
		if (pal.sat > 0) col = hsv(std::fmod(e.hue + (rnd() - 0.5f) * 0.12f + 1.0f, 1.0f), pal.sat, 1.0f);
		const float amount = 1.0f + 0.5f * rnd();
		const float radius = p.dropSize * (0.6f + 0.8f * rnd()) * 0.0004f;
		splat(x, y, d.x * f + perp.x * side, d.y * f + perp.y * side, col, amount, radius);
	}
}

void FluidSim::update(float dt, const FluidParams& p) {
	if (!ready || dt <= 0) return;
	GLint prevFbo = 0, prevViewport[4];
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
	glGetIntegerv(GL_VIEWPORT, prevViewport);
	const GLboolean blend = glIsEnabled(GL_BLEND);
	glDisable(GL_BLEND);

	simTime += dt;
	emit(dt, p);
	const Direction& dir = kDirections[std::clamp(p.direction, 0, 3)];
	const glm::vec2 st(1.0f / simW, 1.0f / simH), dt2(1.0f / dyeW, 1.0f / dyeH);

	pass(shCurl, curlTex, [&](ofShader& s) {
		s.setUniformTexture("uV", vel.read().getTexture(), 0);
		s.setUniform2f("texel", st);
	});
	pass(shVort, vel.write(), [&](ofShader& s) {
		s.setUniformTexture("uV", vel.read().getTexture(), 0);
		s.setUniformTexture("uC", curlTex.getTexture(), 1);
		s.setUniform2f("texel", st);
		s.setUniform1f("curl", p.curl);
		s.setUniform1f("dt", dt);
	});
	vel.swap();
	pass(shForce, vel.write(), [&](ofShader& s) {
		s.setUniformTexture("uV", vel.read().getTexture(), 0);
		s.setUniformTexture("uD", dye.read().getTexture(), 1);
		s.setUniform2f("texel", st);
		s.setUniform2f("g", dir.d * p.gravity);
		s.setUniform1f("dt", dt);
	});
	vel.swap();
	pass(shDiv, divergence, [&](ofShader& s) {
		s.setUniformTexture("uV", vel.read().getTexture(), 0);
		s.setUniform2f("texel", st);
	});
	pass(shScale, pres.write(), [&](ofShader& s) {
		s.setUniformTexture("uT", pres.read().getTexture(), 0);
		s.setUniform2f("texel", st);
		s.setUniform1f("k", 0.8f);
	});
	pres.swap();
	for (int i = 0; i < 22; ++i) {
		pass(shPressure, pres.write(), [&](ofShader& s) {
			s.setUniformTexture("uP", pres.read().getTexture(), 0);
			s.setUniformTexture("uD", divergence.getTexture(), 1);
			s.setUniform2f("texel", st);
		});
		pres.swap();
	}
	pass(shGrad, vel.write(), [&](ofShader& s) {
		s.setUniformTexture("uP", pres.read().getTexture(), 0);
		s.setUniformTexture("uV", vel.read().getTexture(), 1);
		s.setUniform2f("texel", st);
	});
	vel.swap();
	pass(shAdvect, vel.write(), [&](ofShader& s) {
		s.setUniformTexture("uV", vel.read().getTexture(), 0);
		s.setUniformTexture("uS", vel.read().getTexture(), 1);
		s.setUniform2f("texel", st);
		s.setUniform2f("vTexel", st);
		s.setUniform1f("dt", dt);
		s.setUniform1f("diss", p.viscosity);
	});
	vel.swap();
	pass(shAdvect, dye.write(), [&](ofShader& s) {
		s.setUniformTexture("uV", vel.read().getTexture(), 0);
		s.setUniformTexture("uS", dye.read().getTexture(), 1);
		s.setUniform2f("texel", dt2);
		s.setUniform2f("vTexel", st);
		s.setUniform1f("dt", dt);
		s.setUniform1f("diss", p.fade);
	});
	dye.swap();
	pass(shEdge, dye.write(), [&](ofShader& s) {
		s.setUniformTexture("uT", dye.read().getTexture(), 0);
		s.setUniform2f("texel", dt2);
		s.setUniform4f("ex", dir.exits);
		s.setUniform1f("w", 0.07f);
	});
	dye.swap();

	glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
	glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
	if (blend) glEnable(GL_BLEND);
}

void FluidSim::render(ofFbo& target, const FluidParams& p) {
	if (!ready || !target.isAllocated()) return;
	GLint prevFbo = 0, prevViewport[4];
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
	glGetIntegerv(GL_VIEWPORT, prevViewport);
	const GLboolean blend = glIsEnabled(GL_BLEND);
	glDisable(GL_BLEND);

	const auto& pal = fluidPalettes()[std::clamp(p.palette, 0, int(fluidPalettes().size()) - 1)];
	// El color principal tiñe ligeramente la sombra de la paleta (c1).
	const glm::vec3 main(p.mainColor.r, p.mainColor.g, p.mainColor.b);
	const glm::vec3 c1 = glm::vec3(pal.c1.r, pal.c1.g, pal.c1.b) * 0.5f + main * 0.12f;
	pass(shShow, target, [&](ofShader& s) {
		s.setUniformTexture("uD", dye.read().getTexture(), 0);
		s.setUniform2f("texel", 1.0f / dyeW, 1.0f / dyeH);
		s.setUniform2f("dTexel", 1.0f / dyeW, 1.0f / dyeH);
		s.setUniform3f("bg", p.background.r, p.background.g, p.background.b);
		s.setUniform3f("c1", c1);
		s.setUniform3f("c2", main);
		s.setUniform3f("c3", pal.c3.r, pal.c3.g, pal.c3.b);
		s.setUniform1f("metal", p.metal);
		s.setUniform1f("shine", p.shine);
		s.setUniform1f("relief", p.relief);
		s.setUniform1f("edge", p.edge);
		s.setUniform1f("ink", pal.ink);
		s.setUniform1f("shadow", p.shadow);
	});

	glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
	glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
	if (blend) glEnable(GL_BLEND);
}

}
