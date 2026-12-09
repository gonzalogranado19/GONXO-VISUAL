#include "NodeGraph.h"

#include <algorithm>
#include <deque>

namespace gv {

namespace {

bool isData(SocketKind k) {
	return k == SocketKind::Float || k == SocketKind::Color;
}

ofJson valueToJson(const NodeValue& v) {
	if (v.x == v.y && v.y == v.z) return v.x;
	return ofJson::array({ v.x, v.y, v.z });
}

NodeValue valueFromJson(const ofJson& j) {
	if (j.is_number()) return NodeValue(j.get<float>());
	if (j.is_array() && j.size() >= 3) return { j[0].get<float>(), j[1].get<float>(), j[2].get<float>() };
	return NodeValue(0.0f);
}

}

bool socketsCompatible(SocketKind from, SocketKind to) {
	if (isData(from) && isData(to)) return true;
	return from == to;
}

NodeValue convertValue(const NodeValue& v, SocketKind from, SocketKind to) {
	if (from == SocketKind::Color && to == SocketKind::Float) {
		return NodeValue(0.2126f * v.x + 0.7152f * v.y + 0.0722f * v.z);
	}
	if (from == SocketKind::Float && to == SocketKind::Color) return NodeValue(v.x);
	return v;
}

//--------------------------------------------------------------
int Node::option(const OptionDef& o) const {
	const int v = option(o.key, o.def);
	if (o.items.empty()) return v ? 1 : 0;
	return std::clamp(v, 0, int(o.items.size()) - 1);
}

int Node::option(const std::string& key, int def) const {
	const auto it = options.find(key);
	return it != options.end() ? it->second : def;
}

//--------------------------------------------------------------
Node* NodeGraph::find(int id) {
	for (auto& n : nodes) {
		if (n.id == id) return &n;
	}
	return nullptr;
}

const Node* NodeGraph::find(int id) const {
	for (const auto& n : nodes) {
		if (n.id == id) return &n;
	}
	return nullptr;
}

Node* NodeGraph::findType(const std::string& type) {
	for (auto& n : nodes) {
		if (n.type == type) return &n;
	}
	return nullptr;
}

const Node* NodeGraph::findType(const std::string& type) const {
	for (const auto& n : nodes) {
		if (n.type == type) return &n;
	}
	return nullptr;
}

const Node* NodeGraph::findBound(const std::string& type, uint32_t bound) const {
	for (const auto& n : nodes) {
		if (n.type == type && n.bound == bound) return &n;
	}
	return nullptr;
}

Node& NodeGraph::add(const std::string& type, glm::vec2 pos) {
	Node n;
	n.id = nextId++;
	n.type = type;
	n.pos = pos;
	nodes.push_back(n);
	return nodes.back();
}

void NodeGraph::remove(int id) {
	nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const Node& n) { return n.id == id; }), nodes.end());
	links.erase(std::remove_if(links.begin(), links.end(), [&](const Link& l) { return l.fromNode == id || l.toNode == id; }), links.end());
}

std::vector<const Link*> NodeGraph::linksInto(int node, const std::string& socket) const {
	std::vector<const Link*> out;
	for (const auto& l : links) {
		if (l.toNode == node && l.toSocket == socket) out.push_back(&l);
	}
	return out;
}

bool NodeGraph::hasLinkInto(int node, const std::string& socket) const {
	for (const auto& l : links) {
		if (l.toNode == node && l.toSocket == socket) return true;
	}
	return false;
}

bool NodeGraph::hasLink(int fromNode, const std::string& fromSocket, int toNode, const std::string& toSocket) const {
	for (const auto& l : links) {
		if (l.fromNode == fromNode && l.fromSocket == fromSocket && l.toNode == toNode && l.toSocket == toSocket) return true;
	}
	return false;
}

bool NodeGraph::reaches(int from, int to) const {
	std::set<int> seen { from };
	std::deque<int> todo { from };
	while (!todo.empty()) {
		const int cur = todo.front();
		todo.pop_front();
		if (cur == to) return true;
		for (const auto& l : links) {
			if (l.fromNode == cur && seen.insert(l.toNode).second) todo.push_back(l.toNode);
		}
	}
	return false;
}

bool NodeGraph::removeDanglingLinks() {
	const size_t before = links.size();
	links.erase(std::remove_if(links.begin(), links.end(), [&](const Link& l) { return !find(l.fromNode) || !find(l.toNode); }), links.end());
	return links.size() != before;
}

//--------------------------------------------------------------
ofJson graphToJson(const NodeGraph& g) {
	ofJson nodes = ofJson::array();
	for (const auto& n : g.nodes) {
		ofJson j;
		j["id"] = n.id;
		j["type"] = n.type;
		j["pos"] = ofJson::array({ n.pos.x, n.pos.y });
		if (!n.values.empty()) {
			ofJson v = ofJson::object();
			for (const auto& kv : n.values) v[kv.first] = valueToJson(kv.second);
			j["values"] = v;
		}
		if (!n.options.empty()) {
			ofJson o = ofJson::object();
			for (const auto& kv : n.options) o[kv.first] = kv.second;
			j["options"] = o;
		}
		if (n.muted) j["muted"] = true;
		if (n.collapsed) j["collapsed"] = true;
		if (n.bound) j["bound"] = n.bound;
		if (!n.data.empty()) j["data"] = n.data;
		nodes.push_back(j);
	}
	ofJson links = ofJson::array();
	for (const auto& l : g.links) {
		ofJson j;
		j["from"] = l.fromNode;
		j["out"] = l.fromSocket;
		j["to"] = l.toNode;
		j["in"] = l.toSocket;
		links.push_back(j);
	}
	ofJson j;
	j["nodes"] = nodes;
	j["links"] = links;
	j["nextId"] = g.nextId;
	return j;
}

NodeGraph graphFromJson(const ofJson& j) {
	NodeGraph g;
	if (!j.is_object()) return g;
	std::set<int> ids;
	if (j.contains("nodes") && j["nodes"].is_array()) {
		for (const auto& jn : j["nodes"]) {
			if (!jn.is_object()) continue;
			Node n;
			n.id = jn.value("id", 0);
			n.type = jn.value("type", std::string());
			if (n.id <= 0 || n.type.empty() || !ids.insert(n.id).second) continue;
			if (jn.contains("pos") && jn["pos"].is_array() && jn["pos"].size() >= 2) {
				n.pos = { jn["pos"][0].get<float>(), jn["pos"][1].get<float>() };
			}
			if (jn.contains("values") && jn["values"].is_object()) {
				for (auto it = jn["values"].begin(); it != jn["values"].end(); ++it) n.values[it.key()] = valueFromJson(it.value());
			}
			if (jn.contains("options") && jn["options"].is_object()) {
				for (auto it = jn["options"].begin(); it != jn["options"].end(); ++it) {
					if (it.value().is_number()) n.options[it.key()] = it.value().get<int>();
				}
			}
			n.muted = jn.value("muted", false);
			n.collapsed = jn.value("collapsed", false);
			n.bound = jn.value("bound", 0u);
			if (jn.contains("data") && jn["data"].is_array()) {
				for (const auto& x : jn["data"]) {
					if (x.is_number()) n.data.push_back(x.get<float>());
				}
			}
			g.nodes.push_back(n);
		}
	}
	if (j.contains("links") && j["links"].is_array()) {
		for (const auto& jl : j["links"]) {
			if (!jl.is_object()) continue;
			Link l;
			l.fromNode = jl.value("from", 0);
			l.fromSocket = jl.value("out", std::string());
			l.toNode = jl.value("to", 0);
			l.toSocket = jl.value("in", std::string());
			if (!ids.count(l.fromNode) || !ids.count(l.toNode) || l.fromNode == l.toNode) continue;
			if (g.hasLink(l.fromNode, l.fromSocket, l.toNode, l.toSocket)) continue;
			g.links.push_back(l);
		}
	}
	int maxId = 0;
	for (int id : ids) maxId = std::max(maxId, id);
	g.nextId = std::max(j.value("nextId", 1), maxId + 1);
	return g;
}

//--------------------------------------------------------------
int NodeType::inputIndex(const std::string& k) const {
	for (int i = 0; i < int(inputs.size()); ++i) {
		if (inputs[i].key == k) return i;
	}
	return -1;
}

int NodeType::outputIndex(const std::string& k) const {
	for (int i = 0; i < int(outputs.size()); ++i) {
		if (outputs[i].key == k) return i;
	}
	return -1;
}

void NodeRegistry::add(const std::vector<NodeType>& list) {
	for (const auto& t : list) {
		bool replaced = false;
		for (auto& existing : types) {
			if (existing.key == t.key) {
				existing = t;
				replaced = true;
			}
		}
		if (!replaced) types.push_back(t);
	}
}

const NodeType* NodeRegistry::find(const std::string& key) const {
	for (const auto& t : types) {
		if (t.key == key) return &t;
	}
	return nullptr;
}

const std::vector<std::string>& nodeCategories() {
	static const std::vector<std::string> c = { "Entrada", "Control", "Animación", "Conversor", "Color", "Generador",
		"Efectos", "Composición", "Opciones de salida" };
	return c;
}

//--------------------------------------------------------------
NodeEval::NodeEval(const NodeGraph& graph, const NodeRegistry& r, const EvalContext& c, const NodeHost* h)
	: g(graph), reg(r), ctx(c), host(h) {
}

const Link* NodeEval::activeLink(const Node& n, const std::string& socket) const {
	const Link* found = nullptr;
	for (const auto& l : g.links) {
		if (l.toNode != n.id || l.toSocket != socket) continue;
		const Node* src = g.find(l.fromNode);
		if (src && !src->muted) found = &l;
	}
	return found;
}

NodeValue NodeEval::own(const Node& n, const SocketDef& s) const {
	NodeValue v;
	if (host && host->getValue(n, s, v)) return v;
	const auto it = n.values.find(s.key);
	return it != n.values.end() ? it->second : s.def;
}

NodeValue NodeEval::input(const Node& n, const SocketDef& s) {
	if (const Link* l = activeLink(n, s.key)) {
		const Node* src = g.find(l->fromNode);
		const NodeType* t = src ? reg.find(src->type) : nullptr;
		const int i = t ? t->outputIndex(l->fromSocket) : -1;
		if (i >= 0) return convertValue(outputs(*src)[i], t->outputs[i].kind, s.kind);
	}
	return own(n, s);
}

NodeValue NodeEval::output(const Node& n, int index) {
	const auto& out = outputs(n);
	return index >= 0 && index < int(out.size()) ? out[index] : NodeValue(0.0f);
}

const std::vector<NodeValue>& NodeEval::outputs(const Node& n) {
	const auto it = cache.find(n.id);
	if (it != cache.end()) return it->second;
	const NodeType* t = reg.find(n.type);
	std::vector<NodeValue> out(t ? t->outputs.size() : 0, NodeValue(0.0f));
	if (t && t->eval && !visiting.count(n.id)) {
		visiting.insert(n.id);
		std::vector<NodeValue> in;
		in.reserve(t->inputs.size());
		for (const auto& s : t->inputs) in.push_back(input(n, s));
		t->eval(ctx, n, in, out);
		visiting.erase(n.id);
	}
	cache[n.id] = out;
	return cache[n.id];
}

}
