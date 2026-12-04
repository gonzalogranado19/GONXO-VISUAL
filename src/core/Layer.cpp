#include "Layer.h"

namespace gv {

const std::vector<std::string>& blendModeNames() {
	static const std::vector<std::string> names { "Normal", "Añadir", "Pantalla", "Multiplicar", "Aclarar" };
	return names;
}

const char* blendModeHelp() {
	return "Cómo se junta con lo de debajo, como los modos de fusión de After Effects:\n"
		"Normal: tapa lo de debajo donde hay líquido.\n"
		"Añadir: suma la luz (bueno para tinta luminosa sobre negro).\n"
		"Pantalla: aclara, más suave que Añadir.\n"
		"Multiplicar: oscurece, como tinta sobre papel.\n"
		"Aclarar: se queda con el color más claro de los dos.";
}

}
