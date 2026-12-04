#include "Animation.h"

#include <algorithm>
#include <cmath>

namespace gv {

void Timeline::clampAll() {
	fps = std::clamp(fps, 1, 240);
	duration = std::clamp(duration, 1, 1000000);
	workStart = std::clamp(workStart, 0, lastFrame());
	workEnd = std::clamp(workEnd, workStart, lastFrame());
}

const std::vector<int>& timelineFpsPresets() {
	static const std::vector<int> list { 12, 15, 24, 25, 30, 48, 50, 60 };
	return list;
}

// ---------------------------------------------------------------------------------------------- Track

NodeValue Track::evaluate(double frame) const {
	if (keys.empty()) return NodeValue(0.0f);
	if (frame <= keys.front().frame) return keys.front().value;
	if (frame >= keys.back().frame) return keys.back().value;
	// Primer keyframe que está después del fotograma.
	auto next = std::upper_bound(keys.begin(), keys.end(), frame,
		[](double f, const Keyframe& k) { return f < double(k.frame); });
	const Keyframe& b = *next;
	const Keyframe& a = *(next - 1);
	if (a.hold) return a.value;
	const double span = double(b.frame - a.frame);
	const double t = span > 0.0 ? (frame - a.frame) / span : 1.0;
	// Curva de Hermite: pendiente 1 = lineal, 0 = suavizado (empieza o llega despacio).
	const double m0 = a.easeOut ? 0.0 : 1.0;
	const double m1 = b.easeIn ? 0.0 : 1.0;
	const double t2 = t * t, t3 = t2 * t;
	const double f = (-2.0 * t3 + 3.0 * t2) + (t3 - 2.0 * t2 + t) * m0 + (t3 - t2) * m1;
	return a.value + (b.value - a.value) * float(f);
}

Keyframe* Track::find(int frame) {
	for (auto& k : keys) {
		if (k.frame == frame) return &k;
	}
	return nullptr;
}

const Keyframe* Track::find(int frame) const {
	for (const auto& k : keys) {
		if (k.frame == frame) return &k;
	}
	return nullptr;
}

void Track::sort() {
	std::stable_sort(keys.begin(), keys.end(), [](const Keyframe& a, const Keyframe& b) { return a.frame < b.frame; });
	// Uno por fotograma: si dos coinciden se queda el último.
	std::vector<Keyframe> unique;
	for (const auto& k : keys) {
		if (!unique.empty() && unique.back().frame == k.frame) unique.back() = k;
		else unique.push_back(k);
	}
	keys.swap(unique);
}

// ---------------------------------------------------------------------------------------------- Animation

Track* Animation::track(const std::string& path) {
	for (auto& t : tracks) {
		if (t.path == path) return &t;
	}
	return nullptr;
}

const Track* Animation::track(const std::string& path) const {
	for (const auto& t : tracks) {
		if (t.path == path) return &t;
	}
	return nullptr;
}

bool Animation::hasKey(const std::string& path, int frame) const {
	const Track* t = track(path);
	return t && t->find(frame);
}

void Animation::setKey(const std::string& path, int frame, const NodeValue& v) {
	Track* t = track(path);
	if (!t) {
		tracks.push_back({ path, {} });
		t = &tracks.back();
	}
	if (Keyframe* k = t->find(frame)) {
		k->value = v;
		return;
	}
	Keyframe k;
	k.frame = frame;
	k.value = v;
	t->keys.push_back(k);
	t->sort();
}

bool Animation::removeKey(const std::string& path, int frame) {
	Track* t = track(path);
	if (!t) return false;
	const auto it = std::find_if(t->keys.begin(), t->keys.end(), [&](const Keyframe& k) { return k.frame == frame; });
	if (it == t->keys.end()) return false;
	t->keys.erase(it);
	if (t->keys.empty()) removeTrack(path);
	return true;
}

bool Animation::removeTrack(const std::string& path) {
	const auto it = std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.path == path; });
	if (it == tracks.end()) return false;
	tracks.erase(it);
	return true;
}

bool Animation::removeTracks(const std::function<bool(const std::string&)>& unwanted) {
	const size_t before = tracks.size();
	tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [&](const Track& t) { return unwanted(t.path); }),
		tracks.end());
	return tracks.size() != before;
}

std::vector<int> Animation::keyFrames() const {
	std::vector<int> out;
	for (const auto& t : tracks) {
		for (const auto& k : t.keys) out.push_back(k.frame);
	}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return out;
}

void Animation::rescale(double factor) {
	for (auto& t : tracks) {
		for (auto& k : t.keys) k.frame = std::max(int(std::lround(k.frame * factor)), 0);
		t.sort();
	}
}

// ---------------------------------------------------------------------------------------------- JSON

ofJson timelineToJson(const Timeline& t) {
	return { { "fps", t.fps }, { "duration", t.duration }, { "workStart", t.workStart }, { "workEnd", t.workEnd },
		{ "loop", t.loop } };
}

Timeline timelineFromJson(const ofJson& j) {
	Timeline t;
	if (!j.is_object()) return t;
	t.fps = j.value("fps", t.fps);
	t.duration = j.value("duration", t.duration);
	t.workStart = j.value("workStart", t.workStart);
	t.workEnd = j.value("workEnd", t.workEnd);
	t.loop = j.value("loop", t.loop);
	t.clampAll();
	return t;
}

ofJson animationToJson(const Animation& a) {
	ofJson tracks = ofJson::array();
	for (const auto& t : a.tracks) {
		ofJson keys = ofJson::array();
		for (const auto& k : t.keys) {
			ofJson jk = { { "f", k.frame }, { "v", ofJson::array({ k.value.x, k.value.y, k.value.z }) } };
			if (k.easeIn) jk["easeIn"] = true;
			if (k.easeOut) jk["easeOut"] = true;
			if (k.hold) jk["hold"] = true;
			keys.push_back(jk);
		}
		tracks.push_back({ { "path", t.path }, { "keys", keys } });
	}
	return { { "tracks", tracks } };
}

Animation animationFromJson(const ofJson& j) {
	Animation a;
	if (!j.is_object() || !j.contains("tracks") || !j["tracks"].is_array()) return a;
	for (const auto& jt : j["tracks"]) {
		Track t;
		t.path = jt.value("path", std::string());
		if (t.path.empty() || !jt.contains("keys") || !jt["keys"].is_array()) continue;
		for (const auto& jk : jt["keys"]) {
			Keyframe k;
			k.frame = std::max(jk.value("f", 0), 0);
			const ofJson v = jk.value("v", ofJson());
			if (v.is_array() && v.size() >= 3) k.value = { v[0].get<float>(), v[1].get<float>(), v[2].get<float>() };
			k.easeIn = jk.value("easeIn", false);
			k.easeOut = jk.value("easeOut", false);
			k.hold = jk.value("hold", false);
			t.keys.push_back(k);
		}
		if (t.keys.empty() || a.track(t.path)) continue;
		t.sort();
		a.tracks.push_back(t);
	}
	return a;
}

// ---------------------------------------------------------------------------------------------- aplicar

void applyAnimation(const Animation& a, AnimHost& host, double frame) {
	for (const auto& t : a.tracks) host.write(t.path, t.evaluate(frame));
}

}
