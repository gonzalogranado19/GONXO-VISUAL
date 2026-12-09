#include "FluidSim.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

ofFloatColor hex(int h) {
	return ofFloatColor(((h >> 16) & 255) / 255.0f, ((h >> 8) & 255) / 255.0f, (h & 255) / 255.0f);
}

// Vector unitario para un ángulo en grados (0 = derecha, 90 = arriba).
glm::vec2 angleDir(float deg) {
	const float r = glm::radians(deg);
	return { std::cos(r), std::sin(r) };
}

// Bordes por los que sale el líquido (izq, der, abajo, arriba) según hacia dónde cae.
glm::vec4 exitsFor(const glm::vec2& g) {
	return glm::clamp(glm::vec4(-g.x, g.x, -g.y, g.y) * 2.5f - 0.25f, 0.0f, 1.0f);
}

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

// Mancha gaussiana: suma color (replace = 0) o lleva el valor hacia color (replace = 1, chorro constante).
// A lo largo del segmento point-point2 (chorro de un emisor línea); con point2 = point es una mancha redonda.
// strength multiplica la mancha (1 = normal; el Arrastre de la Cometa lleva el líquido solo en parte).
// wrapX = 1 (Unir bordes): las distancias en horizontal van por el lado más corto, cruzando el borde.
// radial = 1 (onda expansiva de una Explosión): la velocidad apunta hacia fuera desde el centro, con color.x como
// fuerza; es más fuerte en un anillo alrededor del centro (en el centro no empuja a ningún lado).
const char* kSplat = R"(
uniform sampler2D uT; uniform float aspect; uniform float radius; uniform vec4 color; uniform vec2 point; uniform vec2 point2;
uniform float replace; uniform float strength; uniform float wrapX; uniform float radial;
void main(){
	vec2 ab = point2 - point; ab.x -= wrapX * floor(ab.x + 0.5); ab.x *= aspect;
	vec2 p = vUv - point; p.x -= wrapX * floor(p.x + 0.5); p.x *= aspect;
	p -= ab * clamp(dot(p, ab) / max(dot(ab, ab), 1e-12), 0.0, 1.0);
	float w = exp(-dot(p, p) / radius) * strength;
	vec4 c = radial > 0.5 ? vec4(p / sqrt(radius) * color.x * 2.33, 0.0, 0.0) : color;
	vec4 s = texture(uT, vUv);
	fragColor = mix(s + c * w, mix(s, c, w), replace);
})";

// Muchas manchas redondas en una pasada (los rayos de una Explosión, hasta 48). replace = 1: donde se pisan varias, el
// campo va hacia su media (en el centro de la explosión los rayos se compensan, en vez de ganar el último).
const char* kSplatMany = R"(
uniform sampler2D uT; uniform float aspect; uniform float replace; uniform float wrapX; uniform int count;
uniform vec2 pts[48]; uniform vec4 vals[48]; uniform float rads[48];
void main(){
	vec4 s = texture(uT, vUv);
	vec4 acc = vec4(0.0);
	float wsum = 0.0;
	for (int i = 0; i < 48; ++i) {
		if (i >= count) break;
		vec2 p = vUv - pts[i]; p.x -= wrapX * floor(p.x + 0.5); p.x *= aspect;
		float w = exp(-dot(p, p) / rads[i]);
		acc += vals[i] * w;
		wsum += w;
	}
	fragColor = replace > 0.5 ? mix(s, acc / max(wsum, 1e-6), min(wsum, 1.0)) : s + acc;
})";

// Colisión: suma los cuerpos de un Fluido por grupo (un canal de la salida por grupo). Cada canal de uB es el líquido de
// un emisor que choca (chanGroup: su grupo, -1 = libre); wholeGroup: el grupo del Fluido entero (su tinta, uD).
const char* kBodies = R"(
uniform sampler2D uB; uniform sampler2D uD; uniform vec4 chanGroup; uniform float wholeGroup;
void main(){
	vec4 b = min(texture(uB, vUv), vec4(1.5));
	vec4 t = vec4(0.0);
	for (int c = 0; c < 4; ++c) {
		if (chanGroup[c] >= 0.0) t[int(chanGroup[c] + 0.5)] += b[c];
	}
	if (wholeGroup >= 0.0) t[int(wholeGroup + 0.5)] += min(texture(uD, vUv).a, 1.5);
	fragColor = t;
})";

// Colisión: cada cuerpo de este Fluido choca con el resto de su grupo (el total del grupo, uT, menos lo suyo). Donde
// tiene delante líquido de los otros deja de avanzar hacia él (se frena y, como no se puede comprimir, se abre de
// lado) y además se aparta con un empujón de tamaño fijo. Las dos cosas están acotadas: con Fuerza alta el choque es
// más brusco, pero no puede ganar velocidad sin fin (antes, un empuje proporcional al borde se descontrolaba).
const char* kCollide = R"(
uniform sampler2D uV; uniform sampler2D uB; uniform sampler2D uD; uniform sampler2D uT; uniform vec2 texel;
uniform vec2 totalSize;
uniform vec4 chanGroup; uniform float wholeGroup; uniform vec4 strength; uniform float accel; uniform float dt;
float pick(vec4 v, float g) { return g < 0.5 ? v.x : (g < 1.5 ? v.y : (g < 2.5 ? v.z : v.w)); }
// Lo propio leído igual que se sumó en el total (en los centros de sus píxeles y mezclado entre ellos): si no, los
// detalles finos de la tinta, que el total no tiene, parecerían líquido de los otros y rasgarían los bordes.
void ownAt(vec2 uv, out vec4 b, out float d) {
	vec2 p = uv * totalSize - 0.5;
	vec2 f = fract(p);
	vec2 c0 = (floor(p) + 0.5) / totalSize;
	vec2 ex = vec2(1.0 / totalSize.x, 0.0), ey = vec2(0.0, 1.0 / totalSize.y);
	vec4 b00 = min(texture(uB, c0), vec4(1.5)), b10 = min(texture(uB, c0 + ex), vec4(1.5));
	vec4 b01 = min(texture(uB, c0 + ey), vec4(1.5)), b11 = min(texture(uB, c0 + ex + ey), vec4(1.5));
	b = mix(mix(b00, b10, f.x), mix(b01, b11, f.x), f.y);
	d = 0.0;
	if (wholeGroup >= 0.0) {
		float d00 = min(texture(uD, c0).a, 1.5), d10 = min(texture(uD, c0 + ex).a, 1.5);
		float d01 = min(texture(uD, c0 + ey).a, 1.5), d11 = min(texture(uD, c0 + ex + ey).a, 1.5);
		d = mix(mix(d00, d10, f.x), mix(d01, d11, f.x), f.y);
	}
}
// Lo de los otros en cada vecino: el total del grupo menos lo propio (canales 0-3 = cuerpos; aparte, el Fluido entero).
vec4 othersAt(vec2 uv, out float wholeOthers) {
	vec4 b; float d;
	ownAt(uv, b, d);
	vec4 t = texture(uT, uv);
	vec4 o = vec4(0.0);
	for (int c = 0; c < 4; ++c) {
		if (chanGroup[c] >= 0.0) o[c] = max(pick(t, chanGroup[c]) - b[c], 0.0);
	}
	wholeOthers = wholeGroup >= 0.0 ? max(pick(t, wholeGroup) - d, 0.0) : 0.0;
	return o;
}
// grad: hacia dónde hay más líquido de los otros (por celda). s: fuerza del grupo por lo que hay de este cuerpo aquí.
void hit(inout vec2 v, vec2 grad, float s) {
	float m = length(grad);
	if (m < 1e-4 || s <= 0.0) return;
	vec2 n = grad / m;
	float w = smoothstep(0.0, 0.15, m);           // 1 en el borde del otro líquido
	float vn = dot(v, n);
	if (vn > 0.0) v -= n * vn * min(s, 1.0) * w;  // no se mete en el otro
	v -= n * (s * w * accel * dt);                // y se aparta
}
void main(){
	vec2 v = texture(uV, vUv).xy;
	// Pendiente suavizada (Sobel a 1,5 celdas): el borde sale redondo, sin escalones de la rejilla.
	const float r = 1.5;
	vec2 d = texel * r;
	float w0, w1, w2, w3, w5, w6, w7, w8;
	vec4 o0 = othersAt(vUv + vec2(-d.x,  d.y), w0), o1 = othersAt(vUv + vec2(0.0,  d.y), w1), o2 = othersAt(vUv + vec2(d.x,  d.y), w2);
	vec4 o3 = othersAt(vUv + vec2(-d.x, 0.0), w3),                                            o5 = othersAt(vUv + vec2(d.x, 0.0), w5);
	vec4 o6 = othersAt(vUv + vec2(-d.x, -d.y), w6), o7 = othersAt(vUv + vec2(0.0, -d.y), w7), o8 = othersAt(vUv + vec2(d.x, -d.y), w8);
	vec4 gx = ((o2 + 2.0 * o5 + o8) - (o0 + 2.0 * o3 + o6)) / (8.0 * r);
	vec4 gy = ((o0 + 2.0 * o1 + o2) - (o6 + 2.0 * o7 + o8)) / (8.0 * r);
	vec4 bC = min(texture(uB, vUv), vec4(1.5));
	for (int c = 0; c < 4; ++c) {
		float g = chanGroup[c];
		if (g < 0.0) continue;
		hit(v, vec2(gx[c], gy[c]), pick(strength, g) * min(bC[c] * 2.0, 1.0));
	}
	if (wholeGroup >= 0.0) {
		vec2 grad = vec2((w2 + 2.0 * w5 + w8) - (w0 + 2.0 * w3 + w6), (w0 + 2.0 * w1 + w2) - (w6 + 2.0 * w7 + w8)) / (8.0 * r);
		hit(v, grad, pick(strength, wholeGroup) * min(min(texture(uD, vUv).a, 1.5) * 2.0, 1.0));
	}
	fragColor = vec4(v, 0.0, 1.0);
})";

// Bolas de las Cometas, hasta 16, encima de la tinta. Cada una es una cúpula (más tinta en el centro que en el
// borde): así el estilo le da volumen, reflejos y relieve como a una gota, y en Tinta luminosa brilla más en el centro.
const char* kBall = R"(
uniform sampler2D uT; uniform float aspect; uniform int count; uniform float wrapX;
uniform vec2 pos[16]; uniform float rad[16]; uniform vec4 col[16];
void main(){
	vec4 s = texture(uT, vUv);
	for (int i = 0; i < 16; ++i) {
		if (i >= count) break;
		vec2 p = vUv - pos[i]; p.x -= wrapX * floor(p.x + 0.5); p.x *= aspect;
		float q = length(p) / max(rad[i], 1e-5);
		float h = sqrt(clamp(1.0 - q * q, 0.0, 1.0));
		s = s * (1.0 - h) + col[i] * h;
	}
	fragColor = s;
})";

const char* kAdvect = R"(
uniform sampler2D uV; uniform sampler2D uS; uniform vec2 vTexel; uniform float dt; uniform float diss;
void main(){ vec2 c = vUv - dt * texture(uV, vUv).xy * vTexel; fragColor = texture(uS, c) / (1.0 + diss * dt); })";

// Bordes: el líquido rebota (con Unir bordes, a izquierda y derecha no hay borde: sigue por el otro lado).
const char* kDivergence = R"(
uniform sampler2D uV; uniform float wrapX;
void main(){
	float L = texture(uV, vL).x, R = texture(uV, vR).x, T = texture(uV, vT).y, B = texture(uV, vB).y;
	vec2 C = texture(uV, vUv).xy;
	if (wrapX < 0.5) { if (vL.x < 0.0) L = -C.x; if (vR.x > 1.0) R = -C.x; }
	if (vT.y > 1.0) T = -C.y; if (vB.y < 0.0) B = -C.y;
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

// Material líquido: relieve a partir de la densidad, brillo especular, reflejo de estudio y sombra. El color es el
// de los emisores (la tinta lleva el color de cada gota); el estilo solo da la textura: lo oscuro de las sombras
// (dark), lo blancos que son los reflejos (highlight) y el metalizado.
// Tinta luminosa (emissive = 1): el color de las gotas brilla tal cual, con relieve suave.
// Al final se suma el resplandor (uGlow), calculado aparte a resolución de tinta.
// Sale con transparencia y color premultiplicado: fuera del líquido, nada; la sombra, negro a medias. Sobre un
// fondo (rgb + fondo × (1 - alfa)) da exactamente lo mismo que antes de la v0.7.
const char* kShow = R"(
uniform sampler2D uD; uniform sampler2D uGlow; uniform vec2 dTexel;
uniform float dark; uniform float highlight;
uniform float metal; uniform float shine; uniform float relief; uniform float edge; uniform float shadow;
uniform float emissive; uniform float inkGain; uniform float inkRelief; uniform float glow;
uniform vec4 view; // parte de la imagen que se dibuja (x, y, ancho, alto): el zoom del visor
vec2 uv;
float h(vec2 p){ return texture(uD, p).a; }
float lum(vec2 p){ vec3 t = texture(uD, p).rgb; return max(t.r, max(t.g, t.b)); }
vec3 inkColor(vec4 c){
	float sx = lum(uv + vec2(dTexel.x, 0.0)) - lum(uv - vec2(dTexel.x, 0.0));
	float sy = lum(uv + vec2(0.0, dTexel.y)) - lum(uv - vec2(0.0, dTexel.y));
	vec3 n = normalize(vec3(-sx * inkRelief * 6.0, -sy * inkRelief * 6.0, 1.0));
	vec3 L = normalize(vec3(-0.35, 0.55, 1.0));
	float dif = mix(1.0, clamp(dot(n, L) * 1.2, 0.45, 1.3), min(inkRelief, 1.0));
	float sp = pow(max(dot(n, normalize(L + vec3(0.0, 0.0, 1.0))), 0.0), 60.0) * inkRelief * 0.35;
	vec3 col = c.rgb * inkGain;
	return col * dif + sp * min(max(col.r, max(col.g, col.b)), 1.0);
}
void main(){
	uv = view.xy + vUv * view.zw;
	vec4 c = texture(uD, uv); float a = c.a;
	vec3 g = texture(uGlow, uv).rgb * glow;
	if (emissive > 0.5) {
		// La tinta tapa lo de debajo según lo que brilla; el resplandor se suma.
		vec3 ink = inkColor(c);
		fragColor = vec4(ink + g, clamp(max(ink.r, max(ink.g, ink.b)), 0.0, 1.0));
		return;
	}
	float hx = h(uv + vec2(dTexel.x, 0.0)) - h(uv - vec2(dTexel.x, 0.0));
	float hy = h(uv + vec2(0.0, dTexel.y)) - h(uv - vec2(0.0, dTexel.y));
	vec3 n = normalize(vec3(-hx * relief, -hy * relief, 1.0));
	vec3 L = normalize(vec3(-0.45, 0.65, 0.9));
	float dif = max(dot(n, L), 0.0);
	float sp = pow(max(dot(n, normalize(L + vec3(0.0, 0.0, 1.0))), 0.0), 70.0) * shine;
	vec3 r = reflect(vec3(0.0, 0.0, -1.0), n);
	float b1 = (r.y - 0.45) * 7.0, b2 = (r.x + 0.55) * 6.0;
	float env = smoothstep(-0.5, 0.9, r.y) * 0.8 + 0.9 * exp(-b1 * b1) + 0.45 * exp(-b2 * b2);
	vec3 ic = c.rgb / max(a, 1e-3);            // el color de los emisores que hay aquí
	vec3 c1 = ic * dark;                       // sombra
	vec3 c3 = mix(ic, vec3(1.0), highlight);   // reflejo
	vec3 base = mix(c1, ic, smoothstep(0.0, 0.8, a));
	vec3 mc = mix(c1 * 0.4, mix(c3, ic, 0.35), clamp(env, 0.0, 1.0)) + c3 * max(env - 1.0, 0.0);
	float rim = 1.0 - n.z;
	vec3 col = mix(base * (0.3 + 0.8 * dif), mc, metal) + sp * c3 + rim * rim * 0.35 * c3;
	float cov = smoothstep(edge * 0.45, edge, a);
	float s = smoothstep(0.0, edge, texture(uD, uv + vec2(-0.006, 0.01)).a);
	float sh = shadow * s * (1.0 - cov);       // sombra sobre lo de debajo
	fragColor = vec4(col * cov + g, cov + sh * (1.0 - cov));
})";

// Resplandor: se queda con lo que pasa del umbral (con rodilla suave) y lo reduce a la mitad.
const char* kGlowPre = R"(
uniform sampler2D uT; uniform vec2 srcTexel; uniform float threshold;
void main(){
	vec3 c = 0.25 * (texture(uT, vUv + srcTexel * vec2(-1.0, -1.0)).rgb + texture(uT, vUv + srcTexel * vec2(1.0, -1.0)).rgb
		+ texture(uT, vUv + srcTexel * vec2(-1.0, 1.0)).rgb + texture(uT, vUv + srcTexel * vec2(1.0, 1.0)).rgb);
	float br = max(c.r, max(c.g, c.b));
	float knee = max(threshold * 0.5, 1e-4);
	float rq = clamp(br - threshold + knee, 0.0, 2.0 * knee);
	rq = rq * rq / (4.0 * knee);
	fragColor = vec4(c * max(rq, br - threshold) / max(br, 1e-4), 1.0);
})";

// Reducir a la mitad (media de 4x4 píxeles con 4 lecturas filtradas).
const char* kGlowDown = R"(
uniform sampler2D uT; uniform vec2 srcTexel;
void main(){
	fragColor = 0.25 * (texture(uT, vUv + srcTexel * vec2(-1.0, -1.0)) + texture(uT, vUv + srcTexel * vec2(1.0, -1.0))
		+ texture(uT, vUv + srcTexel * vec2(-1.0, 1.0)) + texture(uT, vUv + srcTexel * vec2(1.0, 1.0)));
})";

// Ampliar el nivel pequeño y sumarlo (con mezcla aditiva) al nivel de encima.
const char* kGlowUp = R"(
uniform sampler2D uT; uniform vec2 srcTexel; uniform float k;
void main(){
	vec4 s = 0.25 * (texture(uT, vUv + srcTexel * vec2(-0.5, -0.5)) + texture(uT, vUv + srcTexel * vec2(0.5, -0.5))
		+ texture(uT, vUv + srcTexel * vec2(-0.5, 0.5)) + texture(uT, vUv + srcTexel * vec2(0.5, 0.5)));
	fragColor = vec4(s.rgb * k, 1.0);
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

void rgbToHsv(const ofFloatColor& c, float& h, float& s, float& v) {
	const float mx = std::max({ c.r, c.g, c.b }), mn = std::min({ c.r, c.g, c.b }), d = mx - mn;
	v = mx;
	s = mx > 0.0f ? d / mx : 0.0f;
	h = 0.0f;
	if (d <= 0.0f) return;
	if (mx == c.r) h = std::fmod((c.g - c.b) / d, 6.0f);
	else if (mx == c.g) h = (c.b - c.r) / d + 2.0f;
	else h = (c.r - c.g) / d + 4.0f;
	h /= 6.0f;
	if (h < 0.0f) h += 1.0f;
}

float fract01(float x) {
	return x - std::floor(x);
}

// Número al azar fijo de 0 a 1 para (a, b): el mismo siempre (la irregularidad de cada rayo de un chorro).
float hash01(uint32_t a, uint32_t b) {
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return float(h & 0xFFFFFFu) / float(0x1000000);
}

// Colisión: el empujón con el que se apartan dos cuerpos que se tocan, con Fuerza 1 (altos de imagen por segundo²).
constexpr float kCollideAccel = 2.0f;

}

bool FluidCollision::hasBodies() const {
	for (int g : channelGroup) {
		if (g >= 0) return true;
	}
	return false;
}

bool FluidCollision::active() const {
	return wholeGroup >= 0 || hasBodies();
}

ofFloatColor scaleSaturation(const ofFloatColor& c, float k) {
	float h, s, v;
	rgbToHsv(c, h, s, v);
	return hsv(h, std::clamp(s * k, 0.0f, 1.0f), v);
}

float legacyGravityAngle(int direction) {
	static const float k[] = { 270.0f, 90.0f, 0.0f, 306.8699f }; // abajo, arriba, lado, diagonal
	return k[std::clamp(direction, 0, 3)];
}

Emitter makeEmitter(int type, glm::vec2 pos, float angle, float aspect, uint32_t seed) {
	Emitter e;
	e.type = type == Emitter::Line ? Emitter::Line : Emitter::Point;
	e.angle = std::fmod(std::fmod(angle, 360.0f) + 360.0f, 360.0f);
	e.seed = seed;
	// Cada emisor nuevo con un tono distinto (se nota en los estilos de color por gota).
	e.color = hsv(float(std::fmod(0.08 + 0.618034 * double(seed % 1000u), 1.0)), 1.0f, 1.0f);
	pos = glm::clamp(pos, glm::vec2(0.0f), glm::vec2(1.0f));
	if (e.type == Emitter::Line) {
		// Línea perpendicular a la dirección, de 0.4 altos de imagen.
		const glm::vec2 d = angleDir(e.angle);
		const glm::vec2 perp(-d.y, d.x);
		const glm::vec2 off(perp.x * 0.2f / std::max(aspect, 0.01f), perp.y * 0.2f);
		e.a = glm::clamp(pos - off, glm::vec2(0.0f), glm::vec2(1.0f));
		e.b = glm::clamp(pos + off, glm::vec2(0.0f), glm::vec2(1.0f));
		e.rate = 4.0f;
	} else {
		e.a = pos;
		e.b = pos;
	}
	return e;
}

Emitter makeShotEmitter(glm::vec2 pos, float aspect, uint32_t seed) {
	Emitter e = makeEmitter(Emitter::Point, pos, 90.0f, aspect, seed);
	e.mode = Emitter::Shots;
	e.spread = 360.0f;
	e.push = 300.0f;
	e.rate = 1.0f;
	e.interval = 1.0f;
	e.irregularity = 0.0f;
	e.dropSize = 3.0f;
	e.sizeVariation = 0.3f;
	e.shotLength = 0.3f;
	e.scatter = 0.7f;
	e.colorMode = Emitter::RandomColor;
	return e;
}

Emitter makeEmitterOfMode(int mode, int type, glm::vec2 pos, float angle, float aspect, uint32_t seed) {
	if (mode == Emitter::Comet) {
		// Una bola que ya se mueve (Recorrido de lado a lado): se ve la estela sin poner keyframes.
		Emitter e = makeEmitter(Emitter::Point, pos, 0.0f, aspect, seed);
		e.mode = Emitter::Comet;
		e.dropSize = 3.0f;      // tamaño de la bola
		e.wanderAmount = 0.6f;
		e.wanderSpeed = 2.5f;
		e.spread = 0.0f;
		return e;
	}
	if (mode == Emitter::Shots) {
		Emitter e = makeShotEmitter(pos, aspect, seed);
		if (type == Emitter::Line) {
			const Emitter line = makeEmitter(Emitter::Line, pos, e.angle, aspect, seed);
			e.type = Emitter::Line;
			e.a = line.a;
			e.b = line.b;
		}
		return e;
	}
	Emitter e = makeEmitter(type, pos, angle, aspect, seed);
	if (mode == Emitter::Stream) {
		// Una manguera: sale seguido, recto y con fuerza.
		e.mode = Emitter::Stream;
		e.push = 220.0f;
		e.rate = 1.0f;          // caudal
		e.dropSize = 2.5f;      // grosor
		e.spread = 10.0f;
		e.streamLength = 0.0f;  // sin fin
	} else if (mode == Emitter::Single) {
		// Un golpe de líquido, recto y fuerte, en cuanto empieza la simulación.
		e.mode = Emitter::Single;
		e.push = 400.0f;        // fuerza
		e.dropSize = 4.0f;      // grosor
		e.shotLength = 0.5f;    // duración
		e.spread = 0.0f;
		e.sizeVariation = 0.0f;
	}
	return e;
}

void setEmitterMode(Emitter& e, int mode) {
	e.mode = std::clamp(mode, 0, int(Emitter::Comet));
	if (e.mode == Emitter::Comet && e.type == Emitter::Line) {
		e.a = (e.a + e.b) * 0.5f;
		e.b = e.a;
		e.type = Emitter::Point;
	}
}

glm::vec2 cometPosition(const Emitter& e, float t, float aspect) {
	const float wander = glm::clamp(e.wanderAmount, 0.0f, 1.0f);
	if (wander <= 0.0f) return e.a;
	// Va y viene en la Dirección, empezando en el emisor (distancias en altos de imagen, como el resto).
	const glm::vec2 d = angleDir(e.angle);
	const float off = std::sin(t * e.wanderSpeed) * wander * kWanderRange;
	return e.a + glm::vec2(d.x * off / std::max(aspect, 0.01f), d.y * off);
}

float cometRadius(const Emitter& e) {
	return std::sqrt(std::max(e.dropSize, 0.01f) * kDropScale);
}

const std::vector<int>& emitterModeOrder() {
	static const std::vector<int> order { Emitter::Drops, Emitter::Stream, Emitter::Shots, Emitter::Single, Emitter::Comet };
	return order;
}

const char* emitterModeLabel(int mode) {
	switch (mode) {
	case Emitter::Shots: return "Disparos";
	case Emitter::Stream: return "Chorro continuo";
	case Emitter::Single: return "Disparo único";
	case Emitter::Comet: return "Cometa";
	default: return "Gotas";
	}
}

const std::vector<EmitterAddKind>& emitterAddKinds() {
	static const std::vector<EmitterAddKind> kinds {
		{ Emitter::Drops, Emitter::Point, "Gotas", "Suelta gotas sueltas sin parar." },
		{ Emitter::Drops, Emitter::Line, "Gotas en línea", "Gotas repartidas a lo largo de una línea." },
		{ Emitter::Stream, Emitter::Point, "Chorro continuo",
			"Sale líquido seguido, como una manguera. Eliges cuándo empieza y cuánto dura." },
		{ Emitter::Shots, Emitter::Point, "Disparos",
			"Un chorro rápido de un color nuevo cada cierto tiempo (Separación), en cualquier dirección." },
		{ Emitter::Single, Emitter::Point, "Disparo único", "Un solo golpe de líquido en el momento que elijas." },
		{ Emitter::Comet, Emitter::Point, "Cometa",
			"Una bola que se mueve (con keyframes de posición, un oscilador o Recorrido) y deja una estela: "
			"cuanto más rápido va, más estela." },
	};
	return kinds;
}

const char* emitterModeBaseName(int mode) {
	switch (mode) {
	case Emitter::Shots: return "Disparos";
	case Emitter::Stream: return "Chorro";
	case Emitter::Single: return "Disparo";
	case Emitter::Comet: return "Cometa";
	default: return "Gotas";
	}
}

std::vector<Emitter> legacyEmitters(int direction, int sources, float rate, float dropSize, float push, float wander, float aspect) {
	direction = std::clamp(direction, 0, 3);
	aspect = std::max(aspect, 0.01f);
	const int n = std::clamp(sources, 1, 64);
	// Longitud del borde por el que se movían las fuentes, en altos de imagen.
	const float edge = direction == 2 ? 1.0f : direction == 3 ? 0.75f * aspect : aspect;
	std::vector<Emitter> out;
	for (int i = 0; i < n; ++i) {
		const float u = (i + 0.5f) / n;
		glm::vec2 pos;
		switch (direction) {
		case 0: pos = { u, 0.97f }; break;
		case 1: pos = { u, 0.03f }; break;
		case 2: pos = { 0.03f, u }; break;
		default: pos = { ofClamp(u * 0.75f, 0.02f, 0.75f), 0.97f }; break;
		}
		Emitter e = makeEmitter(Emitter::Point, pos, legacyGravityAngle(direction), aspect, uint32_t(i + 1));
		e.name = "Emisor " + std::to_string(i + 1);
		e.rate = rate;
		e.dropSize = dropSize;
		e.push = push;
		e.wanderAmount = std::clamp(0.8f * wander / n * edge / kWanderRange, 0.0f, 1.0f);
		out.push_back(e);
	}
	return out;
}

std::vector<Emitter> defaultEmitters() {
	std::vector<Emitter> out = legacyEmitters(0, 3, 1.2f, 3.5f, 120.0f, 0.5f, 16.0f / 9.0f);
	// Dorados: un proyecto nuevo se ve como siempre (el oro líquido de la v0.1).
	for (auto& e : out) e.color = hex(0xc98a1d);
	return out;
}

// Los números (sombra y reflejo) salen de los colores que tenía cada estilo antes de la v0.7: con un emisor del
// color de antes se ven igual.
const std::vector<FluidPalette>& fluidPalettes() {
	static const std::vector<FluidPalette> p = {
		//  nombre            metal  sombra reflejo luminosa resplandor (saturación antigua)
		{ "Metal líquido",   0.80f, 0.22f, 0.80f, 0.0f, 0.0f, 0.0f },
		{ "Mercurio",        0.95f, 0.20f, 1.00f, 0.0f, 0.0f, 0.0f },
		{ "Miel",            0.30f, 0.25f, 0.75f, 0.0f, 0.0f, 0.0f },
		{ "Iridiscente",     0.35f, 0.15f, 1.00f, 0.0f, 0.0f, 0.85f },
		{ "Lava",            0.20f, 0.18f, 0.60f, 0.0f, 0.0f, 0.0f },
		{ "Perla",           0.55f, 0.42f, 1.00f, 0.0f, 0.0f, 0.35f },
		{ "Tinta luminosa",  0.00f, 1.00f, 1.00f, 1.0f, 0.8f, 1.0f },
	};
	return p;
}

void applyStyle(FluidParams& f, int palette) {
	const auto& pals = fluidPalettes();
	f.palette = std::clamp(palette, 0, int(pals.size()) - 1);
	f.metal = pals[f.palette].metal;
	f.glow = pals[f.palette].glow;
}

bool emissiveStyle(const FluidParams& f) {
	const auto& pals = fluidPalettes();
	return pals[std::clamp(f.palette, 0, int(pals.size()) - 1)].emissive > 0.5f;
}

void inkShotsExample(float aspect, FluidParams& f, std::vector<Emitter>& emitters) {
	const auto& pals = fluidPalettes();
	for (int i = 0; i < int(pals.size()); ++i) {
		if (pals[i].emissive > 0.5f) applyStyle(f, i);
	}
	f.glowRadius = 0.6f;
	f.glowThreshold = 0.3f;
	f.inkGain = 1.4f;
	f.inkRelief = 0.5f;
	f.gravity = 0.0f;
	f.closedWalls = true;
	f.viscosity = 0.2f;
	f.curl = 14.0f;
	f.fade = 0.4f;
	f.quality = 2;
	Emitter e = makeShotEmitter({ 0.5f, 0.5f }, aspect, 1);
	e.name = "Disparos";
	emitters = { e };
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
		{ &shGlowPre, kGlowPre, "glow-pre" }, { &shGlowDown, kGlowDown, "glow-down" }, { &shGlowUp, kGlowUp, "glow-up" },
		{ &shBall, kBall, "ball" }, { &shSplatMany, kSplatMany, "splat-many" }, { &shCollide, kCollide, "collide" },
		{ &shBodies, kBodies, "bodies" },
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
	static const int kSim[] = { 112, 144, 192, 256 };
	static const int kDye[] = { 640, 960, 1400, 1920 };
	quality = std::clamp(quality, 0, 3);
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
	allocate(bodies.a, simW, simH);
	allocate(bodies.b, simW, simH);
	bodiesUsed = false;
	// Resplandor: la imagen a resolución de tinta y hasta 6 niveles, cada uno la mitad del anterior.
	allocate(look, dyeW, dyeH);
	glowLevels.clear();
	glowLevels.reserve(6);
	for (int w = dyeW / 2, h = dyeH / 2; glowLevels.size() < 6 && w >= 4 && h >= 4; w /= 2, h /= 2) {
		glowLevels.emplace_back();
		allocate(glowLevels.back(), w, h);
	}
	wrapped = false; // las texturas nuevas no repiten
	ready = true;
	ofLogNotice("FluidSim") << "simulación " << simW << "x" << simH << ", tinta " << dyeW << "x" << dyeH;
	return true;
}

void FluidSim::reset(uint32_t seed) {
	baseSeed = seed;
	simTime = 0;
	stepCount = 0;
	states.clear();
	if (!ready) return;
	for (ofFbo* f : { &vel.a, &vel.b, &pres.a, &pres.b, &divergence, &curlTex, &dye.a, &dye.b, &bodies.a, &bodies.b }) clear(*f);
	bodiesUsed = false;
}

void FluidSim::setWrap(bool on) {
	if (!ready || on == wrapped) return;
	wrapped = on;
	const GLint h = on ? GL_REPEAT : GL_CLAMP_TO_EDGE;
	for (ofFbo* f : { &vel.a, &vel.b, &pres.a, &pres.b, &divergence, &curlTex, &dye.a, &dye.b, &bodies.a, &bodies.b, &look }) {
		f->getTexture().setTextureWrap(h, GL_CLAMP_TO_EDGE);
	}
	for (auto& f : glowLevels) f.getTexture().setTextureWrap(h, GL_CLAMP_TO_EDGE);
}

glm::vec2 FluidSim::wrapPos(glm::vec2 p) const {
	if (wrapped) p.x -= std::floor(p.x);
	return p;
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

void FluidSim::splat(float x, float y, float vx, float vy, const ofFloatColor& col, float amount, float radius, bool replaceVel) {
	splatSegment({ x, y }, { x, y }, { vx, vy }, col, amount, radius, replaceVel);
}

void FluidSim::splatSegment(glm::vec2 a, glm::vec2 b, glm::vec2 v, const ofFloatColor& col, float amount, float radius, bool replaceVel) {
	splatField(vel, a, b, glm::vec4(v.x, v.y, 0.0f, 0.0f), radius, replaceVel ? 1.0f : 0.0f, 1.0f);
	splatDye(a, b, glm::vec4(col.r * amount, col.g * amount, col.b * amount, amount), radius);
}

void FluidSim::splatDye(glm::vec2 a, glm::vec2 b, const glm::vec4& value, float radius, float strength) {
	splatField(dye, a, b, value, radius, 0.0f, strength);
	if (bodyChannel < 0) return;
	glm::vec4 body(0.0f);
	body[bodyChannel] = value.a;
	splatField(bodies, a, b, body, radius, 0.0f, strength);
}

void FluidSim::splatMany(Pair& field, const std::vector<Blob>& blobs, bool replace) {
	const float aspect = float(dyeW) / float(dyeH);
	for (size_t start = 0; start < blobs.size(); start += kMaxBurstRays) {
		const int n = int(std::min(blobs.size() - start, size_t(kMaxBurstRays)));
		float pts[2 * kMaxBurstRays], vals[4 * kMaxBurstRays], rads[kMaxBurstRays];
		for (int i = 0; i < n; ++i) {
			const Blob& b = blobs[start + i];
			pts[2 * i] = b.pos.x;
			pts[2 * i + 1] = b.pos.y;
			for (int c = 0; c < 4; ++c) vals[4 * i + c] = b.value[c];
			rads[i] = std::max(b.radius, 1e-7f);
		}
		ofFbo& src = field.read();
		pass(shSplatMany, field.write(), [&](ofShader& s) {
			s.setUniformTexture("uT", src.getTexture(), 0);
			s.setUniform2f("texel", 1.0f / src.getWidth(), 1.0f / src.getHeight());
			s.setUniform1f("aspect", aspect);
			s.setUniform1f("replace", replace ? 1.0f : 0.0f);
			s.setUniform1f("wrapX", wrapped ? 1.0f : 0.0f);
			s.setUniform1i("count", n);
			s.setUniform2fv("pts", pts, n);
			s.setUniform4fv("vals", vals, n);
			s.setUniform1fv("rads", rads, n);
		});
		field.swap();
	}
}

void FluidSim::dyeMany(const std::vector<Blob>& blobs) {
	splatMany(dye, blobs, false);
	if (bodyChannel < 0 || blobs.empty()) return;
	std::vector<Blob> b = blobs;
	for (auto& x : b) {
		const float a = x.value.a;
		x.value = glm::vec4(0.0f);
		x.value[bodyChannel] = a;
	}
	splatMany(bodies, b, false);
}

void FluidSim::shockwave(glm::vec2 pos, float magnitude, float radius) {
	const float aspect = float(dyeW) / float(dyeH);
	ofFbo& src = vel.read();
	pass(shSplat, vel.write(), [&](ofShader& s) {
		s.setUniformTexture("uT", src.getTexture(), 0);
		s.setUniform2f("texel", 1.0f / src.getWidth(), 1.0f / src.getHeight());
		s.setUniform1f("aspect", aspect);
		s.setUniform1f("radius", radius);
		s.setUniform4f("color", glm::vec4(magnitude, 0.0f, 0.0f, 0.0f));
		s.setUniform2f("point", pos.x, pos.y);
		s.setUniform2f("point2", pos.x, pos.y);
		s.setUniform1f("replace", 0.0f);
		s.setUniform1f("strength", 1.0f);
		s.setUniform1f("wrapX", wrapped ? 1.0f : 0.0f);
		s.setUniform1f("radial", 1.0f);
	});
	vel.swap();
}

void FluidSim::addBodies(ofFbo& total, const FluidCollision& c) {
	if (!ready || !c.active() || !total.isAllocated()) return;
	GLint prevFbo = 0, prevViewport[4], src = 0, dst = 0, srcA = 0, dstA = 0, eq = 0, eqA = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
	glGetIntegerv(GL_VIEWPORT, prevViewport);
	glGetIntegerv(GL_BLEND_SRC_RGB, &src);
	glGetIntegerv(GL_BLEND_DST_RGB, &dst);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcA);
	glGetIntegerv(GL_BLEND_DST_ALPHA, &dstA);
	glGetIntegerv(GL_BLEND_EQUATION_RGB, &eq);
	glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eqA);
	const GLboolean blend = glIsEnabled(GL_BLEND);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE);
	pass(shBodies, total, [&](ofShader& s) {
		s.setUniformTexture("uB", bodies.read().getTexture(), 0);
		s.setUniformTexture("uD", dye.read().getTexture(), 1);
		s.setUniform2f("texel", 1.0f / total.getWidth(), 1.0f / total.getHeight());
		s.setUniform4f("chanGroup", glm::vec4(c.channelGroup[0], c.channelGroup[1], c.channelGroup[2], c.channelGroup[3]));
		s.setUniform1f("wholeGroup", float(c.wholeGroup));
	});
	glBlendEquationSeparate(GLenum(eq), GLenum(eqA));
	glBlendFuncSeparate(GLenum(src), GLenum(dst), GLenum(srcA), GLenum(dstA));
	if (!blend) glDisable(GL_BLEND);
	glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
	glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
}

void FluidSim::splatField(Pair& field, glm::vec2 a, glm::vec2 b, const glm::vec4& value, float radius, float replace, float strength) {
	const float aspect = float(dyeW) / float(dyeH);
	ofFbo& src = field.read();
	pass(shSplat, field.write(), [&](ofShader& s) {
		s.setUniformTexture("uT", src.getTexture(), 0);
		s.setUniform2f("texel", 1.0f / src.getWidth(), 1.0f / src.getHeight());
		s.setUniform1f("aspect", aspect);
		s.setUniform1f("radius", radius);
		s.setUniform4f("color", value);
		s.setUniform2f("point", a.x, a.y);
		s.setUniform2f("point2", b.x, b.y);
		s.setUniform1f("replace", replace);
		s.setUniform1f("strength", strength);
		s.setUniform1f("wrapX", wrapped ? 1.0f : 0.0f);
		s.setUniform1f("radial", 0.0f);
	});
	field.swap();
}

void FluidSim::emit(float dt, const std::vector<Emitter>& emitters, const FluidCollision* collision) {
	// Si algún emisor visible está en «Solo», solo sueltan líquido esos.
	bool anySolo = false;
	for (const auto& e : emitters) anySolo |= e.enabled && e.solo;
	for (const auto& e : emitters) {
		if (!e.enabled || (anySolo && !e.solo)) continue;
		// Colisión: su líquido también va a su canal de la textura de cuerpos.
		bodyChannel = -1;
		if (collision) {
			const auto ch = collision->channel.find(e.seed);
			if (ch != collision->channel.end() && ch->second >= 0 && ch->second < 4 && collision->channelGroup[ch->second] >= 0) {
				bodyChannel = ch->second;
			}
		}
		auto it = states.find(e.seed);
		if (it == states.end()) {
			EmitterState st;
			std::seed_seq seq { baseSeed, e.seed };
			st.rng.seed(seq);
			st.phase = st.rnd() * float(TWO_PI);
			// La primera gota sale enseguida. En Disparos, con Irregularidad 0, justo al empezar.
			const float jitter = e.mode == Emitter::Shots ? glm::clamp(e.irregularity, 0.0f, 1.0f) : 1.0f;
			st.timer = st.rnd() * 0.3f * jitter;
			// Cometa: su tono en el modo de color Al azar (un aleatorio más, solo en las Cometas).
			if (e.mode == Emitter::Comet) st.streamHue = st.rnd();
			it = states.emplace(e.seed, std::move(st)).first;
		}
		EmitterState& st = it->second;
		if (e.mode != Emitter::Stream) st.streaming = false;
		if (e.mode == Emitter::Shots || e.mode == Emitter::Single) {
			emitShots(e, st, dt);
			continue;
		}
		st.shotLeft = 0.0f; // al pasar de Disparos a otro tipo, el disparo en curso se corta
		st.rays.clear();
		if (e.mode == Emitter::Stream) {
			emitStream(e, st, dt);
			continue;
		}
		if (e.mode == Emitter::Comet) {
			emitComet(e, st, dt);
			continue;
		}
		// Gotas: de media «Gotas por segundo», con algo de variación al azar. Con Explosión, cada gota es un anillo.
		st.timer -= dt * std::max(e.rate, 0.0f);
		for (int guard = 0; st.timer <= 0.0f && guard < 16; ++guard) {
			st.timer += 0.5f + st.rnd();
			if (e.burstRays > 0) burstDrops(e, st);
			else spawnDrop(e, st);
		}
		st.timer = std::max(st.timer, 0.0f);
	}
	bodyChannel = -1;
}

// Disparos: esperan al primer disparo, salen cada «Separación» segundos (con Irregularidad, más o menos) y se
// paran al llegar a «Número de disparos». Disparo único: uno solo, justo en su Momento.
void FluidSim::emitShots(const Emitter& e, EmitterState& st, float dt) {
	if (e.mode == Emitter::Single) {
		if (st.shotsFired == 0 && simTime >= e.shotStart) {
			if (e.burstRays > 0) startBurst(e, st);
			else startShot(e, st);
			++st.shotsFired;
		}
		advanceShot(st, dt);
		advanceRays(st, dt);
		return;
	}
	if (simTime < e.shotStart) {
		st.timer = 0.0f; // el primero sale justo al llegar a ese segundo
	} else {
		const float irr = glm::clamp(e.irregularity, 0.0f, 1.0f);
		// El contador va en «separaciones»: llega a 0 cuando toca disparar. Con Separación exacta, un margen
		// mínimo evita que un redondeo retrase un disparo un paso.
		const float margin = (1.0f - irr) * 1e-4f;
		st.timer -= dt / std::max(e.interval, 0.02f);
		for (int guard = 0; st.timer <= margin && guard < 2; ++guard) {
			if (e.shotCount > 0 && st.shotsFired >= e.shotCount) break;
			// Siguiente: 1 separación exacta; con Irregularidad 1, entre 0,5 y 1,5 al azar (como antes de la v0.6).
			st.timer += (1.0f - irr * 0.5f) + irr * st.rnd();
			if (e.burstRays > 0) startBurst(e, st);
			else startShot(e, st);
			++st.shotsFired;
		}
		st.timer = std::max(st.timer, 0.0f);
	}
	advanceShot(st, dt);
	advanceRays(st, dt);
}

// Chorro continuo: mientras dura, empuja líquido desde el emisor en cada paso, como una manguera.
// En Línea sale a lo largo de toda la línea; con Recorrido se concentra en un punto que va y viene.
void FluidSim::emitStream(const Emitter& e, EmitterState& st, float dt) {
	const bool on = simTime >= e.shotStart && (e.streamLength <= 0.0f || simTime < e.shotStart + e.streamLength);
	if (!on) {
		st.streaming = false;
		return;
	}
	const bool started = !st.streaming;
	if (started) {
		st.streaming = true;
		st.streamStart = simTime;
		st.streamHue = st.rnd(); // Al azar: un tono nuevo cada vez que empieza
	}
	const float aspect = float(dyeW) / float(dyeH);
	const glm::vec2 dir = angleDir(e.angle);
	const glm::vec2 perp(-dir.y, dir.x);
	const float wander = glm::clamp(e.wanderAmount, 0.0f, 1.0f);
	const float t = simTime * e.wanderSpeed + st.phase;
	glm::vec2 a, b;
	if (e.type == Emitter::Line) {
		const float sweep = 0.5f + 0.5f * std::sin(t);
		a = glm::mix(e.a, e.b, glm::mix(0.0f, sweep, wander));
		b = glm::mix(e.a, e.b, glm::mix(1.0f, sweep, wander));
	} else {
		const float off = std::sin(t) * wander * kWanderRange;
		a = e.a + glm::vec2(perp.x * off / aspect, perp.y * off);
		b = a;
	}
	if (wrapped) {
		// Con los bordes unidos, la x sigue por el otro lado (la mancha cruza el borde sola).
		a.y = glm::clamp(a.y, 0.002f, 0.998f);
		b.y = glm::clamp(b.y, 0.002f, 0.998f);
	} else {
		a = glm::clamp(a, glm::vec2(0.002f), glm::vec2(0.998f));
		b = glm::clamp(b, glm::vec2(0.002f), glm::vec2(0.998f));
	}

	// La dirección se mece suavemente dentro de la Apertura (sin saltos, igual a cualquier fps).
	const float u = simTime - st.streamStart;
	const float wobble = 0.6f * std::sin(u * 2.3f + st.phase) + 0.4f * std::sin(u * 5.9f + 1.7f * st.phase);
	const float th = glm::radians(e.angle + 0.5f * glm::clamp(e.spread, 0.0f, 360.0f) * wobble);

	ofFloatColor col;
	{
		float h, s, v;
		rgbToHsv(e.color, h, s, v);
		if (e.colorMode == Emitter::RandomColor) h = st.streamHue;
		else if (e.colorMode == Emitter::WheelColor) h = std::fmod(h + e.hueStep / 360.0f * u, 1.0f); // grados por segundo
		if (h < 0.0f) h += 1.0f;
		col = hsv(h, s, v);
	}
	// La tinta depende del tiempo, no de los fps: el mismo chorro a 25 o a 60 fps.
	const float amount = 0.6f * dt * 60.0f * std::max(e.rate, 0.0f);
	const float radius = std::max(e.dropSize, 0.01f) * kDropScale;
	if (e.burstRays <= 0) {
		splatSegment(a, b, glm::vec2(std::cos(th), std::sin(th)) * e.push, col, amount, radius, true);
		return;
	}

	// Explosión: un chorro por rayo, todos a la vez desde el centro, como un aspersor. Cada rayo tiene su dirección
	// fija (con Irregularidad, apartada siempre lo mismo) y su color: Al azar, uno distinto por rayo; Rueda, los rayos
	// dan la vuelta a la rueda de color. Los rayos son más finos que el chorro, nacen en un círculo con hueco entre uno
	// y otro (por ahí entra el líquido que se llevan) y se reparten el líquido (entre todos, como mucho el de 3
	// chorros): si se tocan, se funden en una bola saturada y no se ven los rayos.
	const glm::vec2 c = wrapPos((a + b) * 0.5f);
	if (started) burstShock(e, c);
	const int n = std::clamp(e.burstRays, 1, kMaxBurstRays);
	float h0, s0, v0;
	rgbToHsv(e.color, h0, s0, v0);
	const float rayRadius = radius * 0.36f; // el ancho, al 60 %
	const float off = std::max(1.5f * std::sqrt(radius), 3.0f * std::sqrt(rayRadius) * float(n) / 6.2831853f);
	const float rayAmount = amount * std::min(1.0f, 3.0f / float(n));
	std::vector<Blob> vb, db;
	vb.reserve(n);
	db.reserve(n);
	for (int k = 0; k < n; ++k) {
		const float rth = glm::radians(rayAngle(e, k, n, hash01(e.seed, uint32_t(k))));
		const glm::vec2 dir(std::cos(rth), std::sin(rth));
		float h = h0;
		if (e.colorMode == Emitter::RandomColor) h = fract01(st.streamHue + 0.618034f * float(k));
		else if (e.colorMode == Emitter::WheelColor) h = fract01(h0 + e.hueStep / 360.0f * u + float(k) / float(n));
		const ofFloatColor rc = e.colorMode == Emitter::FixedColor ? e.color : hsv(h, s0, v0);
		const glm::vec2 pos = wrapPos(c + glm::vec2(dir.x * off / aspect, dir.y * off));
		vb.push_back({ pos, glm::vec4(dir * e.push, 0.0f, 0.0f), rayRadius });
		db.push_back({ pos, glm::vec4(rc.r * rayAmount, rc.g * rayAmount, rc.b * rayAmount, rayAmount), rayRadius });
	}
	splatMany(vel, vb, true);
	dyeMany(db);
}

// Cometa: la bola no se suelta en el líquido (se dibuja encima en render). En cada paso deja tinta a lo largo de lo
// que ha recorrido desde el paso anterior (sin huecos aunque vaya muy rápido), más cuanto más rápido va, y arrastra
// el líquido que toca. La velocidad sale de dónde estaba y dónde está, que dependen solo de la animación y el
// tiempo: el mismo fotograma sale siempre igual.
void FluidSim::emitComet(const Emitter& e, EmitterState& st, float dt) {
	const float aspect = float(dyeW) / float(dyeH);
	const glm::vec2 pos = cometPosition(e, simTime, aspect);
	const bool hadPrev = stepCount > 0 && st.cometStep + 1 == stepCount;
	const glm::vec2 prev = hadPrev ? st.cometPos : pos;
	st.cometPos = pos;
	st.cometStep = stepCount;
	glm::vec2 move = pos - prev;
	if (wrapped) move.x -= std::floor(move.x + 0.5f); // con los bordes unidos, por el lado más corto
	const float dist = glm::length(glm::vec2(move.x * aspect, move.y)); // en altos de imagen
	// Un salto (keyframe Mantener, o el emisor llevado a otro sitio de golpe) no deja raya ni empuja.
	if (dist > 0.25f || dt <= 0.0f) {
		st.cometSpeed = 0.0f;
		return;
	}
	const float speed = dist / dt;
	const float lo = std::max(e.trailMinSpeed, 0.0f);
	const float hi = std::max(e.trailMaxSpeed, lo + 0.01f);
	const float f = glm::clamp((speed - lo) / (hi - lo), 0.0f, 1.0f);
	st.cometSpeed = f;
	const float r = cometRadius(e);

	// Arrastre: el líquido que toca la bola se mueve con ella (en parte). Quieta, lo frena, como un objeto.
	const float drag = glm::clamp(e.drag, 0.0f, 1.0f);
	if (drag > 0.0f) {
		// La velocidad del líquido va en celdas de simulación por segundo.
		const glm::vec2 v = move / dt * glm::vec2(float(simW), float(simH));
		splatField(vel, prev, pos, glm::vec4(v.x, v.y, 0.0f, 0.0f), r * r, 1.0f, drag);
	}
	// Estela: más rápido = más tinta y más ancha. La cantidad va por distancia recorrida (con muchos pasos cortos
	// las manchas se pisan): así sale igual a 25 que a 60 fps.
	if (f > 0.0f && e.trailAmount > 0.0f) {
		const float half = r * std::max(e.trailWidth, 0.01f) * (0.5f + 0.5f * f);
		const float amount = e.trailAmount * f * dist / (dist + 1.77f * half);
		const ofFloatColor c = cometColor(e, &st);
		splatDye(prev, pos, glm::vec4(c.r * amount, c.g * amount, c.b * amount, amount), half * half);
	}
}

// Color de la bola y de la estela ahora: Fijo (tal cual), Al azar (un tono para toda la simulación), Rueda (el tono
// gira «Paso de color» grados por segundo) o Según velocidad (del Color al Color rápido).
ofFloatColor FluidSim::cometColor(const Emitter& e, const EmitterState* st) const {
	if (e.colorMode == Emitter::SpeedColor) {
		const float f = st ? st->cometSpeed : 0.0f;
		return ofFloatColor(glm::mix(e.color.r, e.color2.r, f), glm::mix(e.color.g, e.color2.g, f), glm::mix(e.color.b, e.color2.b, f));
	}
	if (e.colorMode == Emitter::FixedColor) return e.color;
	float h, s, v;
	rgbToHsv(e.color, h, s, v);
	if (e.colorMode == Emitter::RandomColor) h = st ? st->streamHue : h;
	else if (e.colorMode == Emitter::WheelColor) h = std::fmod(h + e.hueStep / 360.0f * simTime, 1.0f);
	if (h < 0.0f) h += 1.0f;
	return hsv(h, s, v);
}

// De dónde sale una gota o un disparo. Gasta un aleatorio (y dos más si hay Zona): con Zona 0 las gotas
// salen exactamente igual que en la v0.2.
glm::vec2 FluidSim::spawnPos(const Emitter& e, EmitterState& st) {
	const float aspect = float(dyeW) / float(dyeH);
	const glm::vec2 dir = angleDir(e.angle);
	const glm::vec2 perp(-dir.y, dir.x);
	const float wander = glm::clamp(e.wanderAmount, 0.0f, 1.0f);
	const float t = simTime * e.wanderSpeed + st.phase;
	glm::vec2 pos;
	if (e.type == Emitter::Line) {
		// Gotas repartidas por el segmento; con recorrido se concentran en un punto que va y viene.
		const float sweep = 0.5f + 0.5f * std::sin(t);
		pos = glm::mix(e.a, e.b, glm::mix(st.rnd(), sweep, wander));
	} else {
		// Punto: se balancea de lado a lado respecto a su dirección (distancia en altos de imagen).
		const float off = std::sin(t) * wander * kWanderRange + (st.rnd() - 0.5f) * 0.03f;
		pos = e.a + glm::vec2(perp.x * off / aspect, perp.y * off);
	}
	// Zona: un sitio al azar dentro de una elipse; con 1 y el emisor en el centro abarca toda la imagen.
	const float zone = glm::clamp(e.scatter, 0.0f, 1.0f);
	if (zone > 0.0f) {
		const float ang = st.rnd() * float(TWO_PI), r = std::sqrt(st.rnd()) * zone * 0.5f;
		pos += glm::vec2(std::cos(ang), std::sin(ang)) * r;
	}
	if (wrapped) return { pos.x - std::floor(pos.x), glm::clamp(pos.y, 0.002f, 0.998f) };
	return glm::clamp(pos, glm::vec2(0.002f), glm::vec2(0.998f));
}

ofFloatColor FluidSim::pickColor(const Emitter& e, EmitterState& st) {
	float h, s, v;
	rgbToHsv(e.color, h, s, v);
	if (e.colorMode == Emitter::RandomColor) {
		h = st.rnd();
	} else if (e.colorMode == Emitter::WheelColor) {
		st.hue = st.hue < 0.0f ? h : std::fmod(st.hue + e.hueStep / 360.0f + 1.0f, 1.0f);
		h = st.hue;
	} else {
		h = std::fmod(h + (st.rnd() - 0.5f) * 0.12f + 1.0f, 1.0f); // Fijo: un poco de variación
	}
	return hsv(h, s, v);
}

void FluidSim::spawnDrop(const Emitter& e, EmitterState& st) {
	const glm::vec2 pos = spawnPos(e, st);
	const float th = glm::radians(e.angle + (st.rnd() - 0.5f) * e.spread);
	const float f = e.push * (0.6f + 0.8f * st.rnd());
	const ofFloatColor col = pickColor(e, st);
	const float amount = 1.0f + 0.5f * st.rnd();
	const float variation = 1.0f + (2.0f * st.rnd() - 1.0f) * glm::clamp(e.sizeVariation, 0.0f, 1.0f);
	const float radius = std::max(e.dropSize, 0.01f) * std::max(variation, 0.05f) * kDropScale;
	splat(pos.x, pos.y, std::cos(th) * f, std::sin(th) * f, col, amount, radius);
}

// Un disparo: durante shotLength segundos la fuente avanza en su dirección dejando un chorro de tinta,
// como un cometa. Si llega otro disparo antes de acabar, el nuevo sustituye al anterior.
void FluidSim::startShot(const Emitter& e, EmitterState& st) {
	st.rays.clear(); // lo que quedara de una explosión anterior
	st.shotPos = spawnPos(e, st);
	const float th = glm::radians(e.angle + (st.rnd() - 0.5f) * e.spread);
	st.shotDir = { std::cos(th), std::sin(th) };
	st.shotPush = e.push * (0.8f + 0.4f * st.rnd());
	st.shotColor = pickColor(e, st);
	const float variation = 1.0f + (2.0f * st.rnd() - 1.0f) * glm::clamp(e.sizeVariation, 0.0f, 1.0f);
	st.shotRadius = std::max(e.dropSize, 0.01f) * std::max(variation, 0.05f) * kDropScale;
	st.shotLeft = std::max(e.shotLength, 0.02f);
}

void FluidSim::advanceShot(EmitterState& st, float dt) {
	if (st.shotLeft <= 0.0f) return;
	const float step = std::min(dt, st.shotLeft);
	st.shotLeft -= dt;
	// La tinta por fotograma depende del tiempo, no de los fps: el mismo disparo a 30 o a 60 fps.
	const float amount = 0.6f * step * 60.0f;
	splat(st.shotPos.x, st.shotPos.y, st.shotDir.x * st.shotPush, st.shotDir.y * st.shotPush, st.shotColor, amount,
		st.shotRadius, true);
	// La fuente avanza algo más despacio que el chorro: la cabeza del cometa va cargada de tinta.
	// La velocidad va en celdas de simulación por segundo; se pasa a fracción de la imagen.
	st.shotPos += st.shotDir * st.shotPush * 0.85f * step * glm::vec2(1.0f / simW, 1.0f / simH);
	st.shotPos = wrapPos(st.shotPos); // con los bordes unidos sigue por el otro lado
	if (st.shotPos.x < 0.0f || st.shotPos.x > 1.0f || st.shotPos.y < 0.0f || st.shotPos.y > 1.0f) st.shotLeft = 0.0f;
}

// Explosión. Con Apertura 360° los rayos dan la vuelta entera, repartidos por igual desde la Dirección; con menos,
// forman un abanico de borde a borde de la Apertura. Irregularidad: cada rayo se aparta al azar (jitter, de 0 a 1)
// hasta media separación entre rayos.
float FluidSim::rayAngle(const Emitter& e, int k, int n, float jitter) const {
	const float spread = glm::clamp(e.spread, 0.0f, 360.0f);
	const float irr = glm::clamp(e.burstIrregularity, 0.0f, 1.0f);
	const bool full = spread >= 359.5f;
	float a = e.angle, gap = 0.0f;
	if (full) {
		gap = 360.0f / float(n);
		a += gap * float(k);
	} else if (n > 1) {
		gap = spread / float(n - 1);
		a += -0.5f * spread + gap * float(k);
	}
	return a + (jitter - 0.5f) * irr * gap;
}

// Color de un rayo: Al azar, uno distinto por rayo (como fuegos artificiales); Rueda, los rayos dan la vuelta a la rueda
// de color empezando en baseHue; Fijo, el del emisor con un poco de variación (como las gotas).
ofFloatColor FluidSim::rayColor(const Emitter& e, EmitterState& st, int k, int n, float baseHue) {
	float h, s, v;
	rgbToHsv(e.color, h, s, v);
	if (e.colorMode == Emitter::RandomColor) h = st.rnd();
	else if (e.colorMode == Emitter::WheelColor) h = fract01(baseHue + float(k) / float(std::max(n, 1)));
	else h = fract01(h + (st.rnd() - 0.5f) * 0.12f);
	return hsv(h, s, v);
}

namespace {
// Rueda: el tono de partida de esta explosión (avanza «Paso de color» en cada una).
float wheelStart(const Emitter& e, float& hue) {
	if (e.colorMode != Emitter::WheelColor) return 0.0f;
	float h, s, v;
	rgbToHsv(e.color, h, s, v);
	hue = hue < 0.0f ? h : fract01(hue + e.hueStep / 360.0f);
	return hue;
}
}

// Gotas con Explosión: cada gota sale como un anillo de gotas, todas a la vez.
void FluidSim::burstDrops(const Emitter& e, EmitterState& st) {
	const float aspect = float(dyeW) / float(dyeH);
	const glm::vec2 c = spawnPos(e, st);
	const int n = std::clamp(e.burstRays, 1, kMaxBurstRays);
	const float irr = glm::clamp(e.burstIrregularity, 0.0f, 1.0f);
	const float baseHue = wheelStart(e, st.hue);
	std::vector<Blob> vb, db;
	vb.reserve(n);
	db.reserve(n);
	for (int k = 0; k < n; ++k) {
		const float th = glm::radians(rayAngle(e, k, n, st.rnd()));
		const glm::vec2 dir(std::cos(th), std::sin(th));
		const float f = e.push * ((1.0f - 0.4f * irr) + 0.8f * irr * st.rnd());
		const ofFloatColor col = rayColor(e, st, k, n, baseHue);
		// Como en el chorro: gotas más finas, en un círculo con hueco entre una y otra y repartiéndose el líquido.
		const float amount = (1.0f + 0.5f * irr * st.rnd()) * std::min(1.0f, 6.0f / float(n));
		const float variation = 1.0f + (2.0f * st.rnd() - 1.0f) * glm::clamp(e.sizeVariation, 0.0f, 1.0f);
		const float full = std::max(e.dropSize, 0.01f) * kDropScale;
		const float radius = full * std::max(variation, 0.05f) * 0.36f;
		const float off = std::max(1.5f * std::sqrt(full), 3.0f * std::sqrt(full * 0.36f) * float(n) / 6.2831853f);
		const glm::vec2 pos = wrapPos(c + glm::vec2(dir.x * off / aspect, dir.y * off));
		vb.push_back({ pos, glm::vec4(dir * f, 0.0f, 0.0f), radius });
		db.push_back({ pos, glm::vec4(col.r * amount, col.g * amount, col.b * amount, amount), radius });
	}
	splatMany(vel, vb, false);
	dyeMany(db);
	burstShock(e, c);
}

// Disparo con Explosión: todos los rayos salen a la vez del mismo sitio y cada uno avanza como un disparo. Uno nuevo
// sustituye a lo que quedara del anterior.
void FluidSim::startBurst(const Emitter& e, EmitterState& st) {
	st.shotLeft = 0.0f;
	st.rays.clear();
	const float aspect = float(dyeW) / float(dyeH);
	const glm::vec2 c = spawnPos(e, st);
	const int n = std::clamp(e.burstRays, 1, kMaxBurstRays);
	const float irr = glm::clamp(e.burstIrregularity, 0.0f, 1.0f);
	const float baseHue = wheelStart(e, st.hue);
	const float len = std::max(e.shotLength, 0.02f);
	st.rays.reserve(n);
	for (int k = 0; k < n; ++k) {
		EmitterState::Ray r;
		const float th = glm::radians(rayAngle(e, k, n, st.rnd()));
		r.dir = { std::cos(th), std::sin(th) };
		r.push = e.push * ((1.0f - 0.4f * irr) + 0.8f * irr * st.rnd());
		r.color = rayColor(e, st, k, n, baseHue);
		const float variation = 1.0f + (2.0f * st.rnd() - 1.0f) * glm::clamp(e.sizeVariation, 0.0f, 1.0f);
		r.radius = std::max(e.dropSize, 0.01f) * std::max(variation, 0.05f) * kDropScale;
		r.left = len * ((1.0f - 0.3f * irr) + 0.6f * irr * st.rnd());
		const float off = std::sqrt(r.radius);
		r.pos = wrapPos(c + glm::vec2(r.dir.x * off / aspect, r.dir.y * off));
		st.rays.push_back(r);
	}
	burstShock(e, c);
}

// Los rayos de una explosión, como advanceShot pero todos en una pasada.
void FluidSim::advanceRays(EmitterState& st, float dt) {
	if (st.rays.empty()) return;
	std::vector<Blob> vb, db;
	vb.reserve(st.rays.size());
	db.reserve(st.rays.size());
	for (auto& r : st.rays) {
		if (r.left <= 0.0f) continue;
		const float step = std::min(dt, r.left);
		r.left -= dt;
		const float amount = 0.6f * step * 60.0f;
		vb.push_back({ r.pos, glm::vec4(r.dir * r.push, 0.0f, 0.0f), r.radius });
		db.push_back({ r.pos, glm::vec4(r.color.r * amount, r.color.g * amount, r.color.b * amount, amount), r.radius });
		r.pos += r.dir * r.push * 0.85f * step * glm::vec2(1.0f / simW, 1.0f / simH);
		r.pos = wrapPos(r.pos);
		if (r.pos.x < 0.0f || r.pos.x > 1.0f || r.pos.y < 0.0f || r.pos.y > 1.0f) r.left = 0.0f;
	}
	st.rays.erase(std::remove_if(st.rays.begin(), st.rays.end(), [](const EmitterState::Ray& r) { return r.left <= 0.0f; }),
		st.rays.end());
	splatMany(vel, vb, true);
	dyeMany(db);
}

// Onda expansiva: aparta el líquido de alrededor, unas cinco veces más lejos que el grosor de los rayos.
void FluidSim::burstShock(const Emitter& e, glm::vec2 pos) {
	if (e.burstShock <= 0.0f || e.push <= 0.0f) return;
	shockwave(pos, e.push * e.burstShock, std::max(e.dropSize, 0.01f) * kDropScale * 25.0f);
}

void FluidSim::update(float dt, const FluidParams& p, const std::vector<Emitter>& emitters,
	const FluidCollision* collision, const ofTexture* total) {
	if (!ready || dt <= 0) return;
	GLint prevFbo = 0, prevViewport[4];
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
	glGetIntegerv(GL_VIEWPORT, prevViewport);
	const GLboolean blend = glIsEnabled(GL_BLEND);
	glDisable(GL_BLEND);

	setWrap(p.wrapX);
	simTime += dt;
	++stepCount;
	const glm::vec2 g = angleDir(p.gravityAngle);
	const glm::vec2 st(1.0f / simW, 1.0f / simH), dt2(1.0f / dyeW, 1.0f / dyeH);

	// Colisión, antes de soltar líquido nuevo: los cuerpos de ahora son los que se sumaron en total.
	const bool useBodies = collision && collision->hasBodies();
	if (!useBodies && bodiesUsed) {
		clear(bodies.a);
		clear(bodies.b);
		bodiesUsed = false;
	}
	if (useBodies) bodiesUsed = true;
	if (collision && collision->active() && total) {
		const FluidCollision& c = *collision;
		// El empujón va en altos de imagen por segundo²; la velocidad, en celdas por segundo.
		const float accel = kCollideAccel * float(simH);
		pass(shCollide, vel.write(), [&](ofShader& s) {
			s.setUniformTexture("uV", vel.read().getTexture(), 0);
			s.setUniformTexture("uB", bodies.read().getTexture(), 1);
			s.setUniformTexture("uD", dye.read().getTexture(), 2);
			s.setUniformTexture("uT", *total, 3);
			s.setUniform2f("texel", st);
			s.setUniform2f("totalSize", glm::vec2(total->getWidth(), total->getHeight()));
			s.setUniform4f("chanGroup", glm::vec4(c.channelGroup[0], c.channelGroup[1], c.channelGroup[2], c.channelGroup[3]));
			s.setUniform1f("wholeGroup", float(c.wholeGroup));
			s.setUniform4f("strength", glm::vec4(c.strength[0], c.strength[1], c.strength[2], c.strength[3]));
			s.setUniform1f("accel", accel);
			s.setUniform1f("dt", dt);
		});
		vel.swap();
	}
	emit(dt, emitters, useBodies ? collision : nullptr);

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
		s.setUniform2f("g", g * p.gravity);
		s.setUniform1f("dt", dt);
	});
	vel.swap();
	pass(shDiv, divergence, [&](ofShader& s) {
		s.setUniformTexture("uV", vel.read().getTexture(), 0);
		s.setUniform2f("texel", st);
		s.setUniform1f("wrapX", wrapped ? 1.0f : 0.0f);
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
		// Con los bordes unidos, por los lados no se sale: se sigue por el otro.
		glm::vec4 ex = p.closedWalls ? glm::vec4(0.0f) : exitsFor(g);
		if (wrapped) ex.x = ex.y = 0.0f;
		s.setUniform4f("ex", ex);
		s.setUniform1f("w", 0.07f);
	});
	dye.swap();
	// Colisión: el líquido de cada emisor que choca se mueve, se borra y sale por los bordes igual que la tinta.
	if (bodiesUsed) {
		pass(shAdvect, bodies.write(), [&](ofShader& s) {
			s.setUniformTexture("uV", vel.read().getTexture(), 0);
			s.setUniformTexture("uS", bodies.read().getTexture(), 1);
			s.setUniform2f("texel", st);
			s.setUniform2f("vTexel", st);
			s.setUniform1f("dt", dt);
			s.setUniform1f("diss", p.fade);
		});
		bodies.swap();
		pass(shEdge, bodies.write(), [&](ofShader& s) {
			s.setUniformTexture("uT", bodies.read().getTexture(), 0);
			s.setUniform2f("texel", st);
			glm::vec4 ex = p.closedWalls ? glm::vec4(0.0f) : exitsFor(g);
			if (wrapped) ex.x = ex.y = 0.0f;
			s.setUniform4f("ex", ex);
			s.setUniform1f("w", 0.07f);
		});
		bodies.swap();
	}

	glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
	glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
	if (blend) glEnable(GL_BLEND);
}

void FluidSim::render(ofFbo& target, const FluidParams& p, const glm::vec4& view, const std::vector<Emitter>* emitters) {
	if (!ready || !target.isAllocated()) return;
	GLint prevFbo = 0, prevViewport[4], blendFunc[4];
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
	glGetIntegerv(GL_VIEWPORT, prevViewport);
	glGetIntegerv(GL_BLEND_SRC_RGB, &blendFunc[0]);
	glGetIntegerv(GL_BLEND_DST_RGB, &blendFunc[1]);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendFunc[2]);
	glGetIntegerv(GL_BLEND_DST_ALPHA, &blendFunc[3]);
	const GLboolean blend = glIsEnabled(GL_BLEND);
	glDisable(GL_BLEND);
	setWrap(p.wrapX);

	// Las bolas de las Cometas, encima de la tinta: toman la textura del estilo y su resplandor.
	shownDye = emitters && drawBalls(*emitters) ? &dye.write() : &dye.read();
	// El resplandor se calcula a resolución de tinta: se ve igual en el visor y en el PNG 6K.
	const float glowAmount = p.glow > 0.0f ? p.glow * buildGlow(p) : 0.0f;
	show(target, p, glowAmount, view);
	shownDye = nullptr;

	glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
	glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
	glBlendFuncSeparate(blendFunc[0], blendFunc[1], blendFunc[2], blendFunc[3]);
	if (blend) glEnable(GL_BLEND);
	else glDisable(GL_BLEND);
}

bool FluidSim::drawBalls(const std::vector<Emitter>& emitters) {
	constexpr int kMax = 16; // como en el shader
	float pos[kMax * 2], rad[kMax], col[kMax * 4];
	int n = 0;
	const float aspect = float(dyeW) / float(dyeH);
	bool anySolo = false;
	for (const auto& e : emitters) anySolo |= e.enabled && e.solo;
	for (const auto& e : emitters) {
		if (n >= kMax) break;
		if (e.mode != Emitter::Comet || !e.enabled || (anySolo && !e.solo) || e.ballAmount <= 0.0f) continue;
		const auto it = states.find(e.seed);
		const ofFloatColor c = cometColor(e, it == states.end() ? nullptr : &it->second);
		const glm::vec2 p = cometPosition(e, simTime, aspect);
		const float k = std::min(e.ballAmount, 3.0f);
		pos[n * 2] = p.x;
		pos[n * 2 + 1] = p.y;
		rad[n] = cometRadius(e);
		col[n * 4] = c.r * k;
		col[n * 4 + 1] = c.g * k;
		col[n * 4 + 2] = c.b * k;
		col[n * 4 + 3] = k;
		++n;
	}
	if (n == 0) return false;
	// dye.write() no se usa entre un paso y el siguiente: sirve de hoja para dibujar encima sin tocar la tinta.
	pass(shBall, dye.write(), [&](ofShader& s) {
		s.setUniformTexture("uT", dye.read().getTexture(), 0);
		s.setUniform2f("texel", 1.0f / dyeW, 1.0f / dyeH);
		s.setUniform1f("aspect", aspect);
		s.setUniform1f("wrapX", wrapped ? 1.0f : 0.0f);
		s.setUniform1i("count", n);
		s.setUniform2fv("pos", pos, n);
		s.setUniform1fv("rad", rad, n);
		s.setUniform4fv("col", col, n);
	});
	return true;
}

void FluidSim::show(ofFbo& target, const FluidParams& p, float glowAmount, const glm::vec4& view) {
	const auto& pal = fluidPalettes()[std::clamp(p.palette, 0, int(fluidPalettes().size()) - 1)];
	ofFbo& glowTex = glowLevels.empty() ? look : glowLevels.front();
	ofFbo& ink = shownDye ? *shownDye : dye.read();
	pass(shShow, target, [&](ofShader& s) {
		s.setUniformTexture("uD", ink.getTexture(), 0);
		s.setUniformTexture("uGlow", glowTex.getTexture(), 1);
		s.setUniform2f("texel", 1.0f / dyeW, 1.0f / dyeH);
		s.setUniform2f("dTexel", 1.0f / dyeW, 1.0f / dyeH);
		s.setUniform1f("dark", pal.dark);
		s.setUniform1f("highlight", pal.highlight);
		s.setUniform1f("metal", p.metal);
		s.setUniform1f("shine", p.shine);
		s.setUniform1f("relief", p.relief);
		s.setUniform1f("edge", p.edge);
		s.setUniform1f("shadow", p.shadow);
		s.setUniform1f("emissive", pal.emissive);
		s.setUniform1f("inkGain", p.inkGain);
		s.setUniform1f("inkRelief", p.inkRelief);
		s.setUniform1f("glow", glowAmount);
		s.setUniform4f("view", view);
	});
}

float FluidSim::buildGlow(const FluidParams& p) {
	if (glowLevels.empty()) return 0.0f;
	// 1. La imagen sin resplandor, a resolución de tinta.
	show(look, p, 0.0f);
	// 2. Solo lo que pasa del umbral, a la mitad de tamaño.
	pass(shGlowPre, glowLevels[0], [&](ofShader& s) {
		s.setUniformTexture("uT", look.getTexture(), 0);
		s.setUniform2f("texel", 1.0f / glowLevels[0].getWidth(), 1.0f / glowLevels[0].getHeight());
		s.setUniform2f("srcTexel", 1.0f / look.getWidth(), 1.0f / look.getHeight());
		s.setUniform1f("threshold", glm::clamp(p.glowThreshold, 0.0f, 1.0f));
	});
	// 3. Cada nivel, la mitad del anterior: cuanto más pequeño, más ancho se ve el halo.
	for (size_t i = 1; i < glowLevels.size(); ++i) {
		ofFbo& src = glowLevels[i - 1];
		pass(shGlowDown, glowLevels[i], [&](ofShader& s) {
			s.setUniformTexture("uT", src.getTexture(), 0);
			s.setUniform2f("texel", 1.0f / glowLevels[i].getWidth(), 1.0f / glowLevels[i].getHeight());
			s.setUniform2f("srcTexel", 1.0f / src.getWidth(), 1.0f / src.getHeight());
		});
	}
	// 4. De abajo arriba, cada nivel suma el siguiente (más pequeño) multiplicado por k.
	//    k pequeño = halo corto; k = 1 = halo muy ancho. Radio 0..1 -> k 0.25..1.
	const float k = glm::mix(0.25f, 1.0f, glm::clamp(p.glowRadius, 0.0f, 1.0f));
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE);
	for (int i = int(glowLevels.size()) - 2; i >= 0; --i) {
		ofFbo& src = glowLevels[i + 1];
		pass(shGlowUp, glowLevels[i], [&](ofShader& s) {
			s.setUniformTexture("uT", src.getTexture(), 0);
			s.setUniform2f("texel", 1.0f / glowLevels[i].getWidth(), 1.0f / glowLevels[i].getHeight());
			s.setUniform2f("srcTexel", 1.0f / src.getWidth(), 1.0f / src.getHeight());
			s.setUniform1f("k", k);
		});
	}
	glDisable(GL_BLEND);
	// El nivel 0 lleva 1 + k + k² + ...: se divide para que el radio no cambie la intensidad.
	float sum = 0.0f, w = 1.0f;
	for (size_t i = 0; i < glowLevels.size(); ++i, w *= k) sum += w;
	return 1.0f / sum;
}

}
