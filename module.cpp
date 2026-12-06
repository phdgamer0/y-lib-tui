// Tui: terminal user interfaces on FTXUI.
#include "tui.hpp"

extern "C" void YlangLoadModule(std::shared_ptr<Env> env, const std::vector<std::string> &symbols) {
	ymmlib::Module m(env, symbols, "Tui", "Terminal user interfaces (FTXUI): elements laid out in boxes with styles, tables, a drawing canvas, and interactive components driven by keyboard and mouse, as objects with methods.");
	registerEnums(m);
	registerScreen(m);
	registerDom(m);
	registerTable(m);
	registerComponents(m);
	registerApp(m);
	m.finish();
}
