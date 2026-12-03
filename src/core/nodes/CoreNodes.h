#pragma once

#include "NodeGraph.h"

namespace gv {

// Nodos de control que no dependen de ningún módulo: Valor, Tiempo, Color, Oscilador, Aleatorio,
// Matemáticas, Mapear rango, Combinar HSV y Mezclar color.
std::vector<NodeType> coreNodeTypes();

// Ayudas para definir entradas y salidas.
SocketDef numberSocket(const std::string& key, const std::string& label, float def, float min, float max,
	const std::string& format = "%.2f", const std::string& help = "");
SocketDef freeSocket(const std::string& key, const std::string& label, float def, const std::string& help = "");
SocketDef colorSocket(const std::string& key, const std::string& label, const NodeValue& def, const std::string& help = "");
SocketDef outputSocket(const std::string& key, const std::string& label, SocketKind kind);

}
