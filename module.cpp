// Tui: terminal user interfaces on FTXUI.
#include "tui.hpp"
#include <ftxui/screen/terminal.hpp>

extern "C" void YlangLoadModule(std::shared_ptr<Env> env, const std::vector<std::string> &symbols) {
	ymmlib::Module m(env, symbols, "Tui", "Terminal user interfaces (FTXUI): elements laid out in boxes with styles, tables, a drawing canvas, and interactive components driven by keyboard and mouse, as objects with methods.");
#ifdef _WIN32
	// FTXUI assumes an old console there (no box characters, ASCII components); a terminal of today and the UTF-8 output show them
	ftxui::Terminal::Quirks q = ftxui::Terminal::GetQuirks();
	q.SetBlockCharacters(true);
	q.SetCursorHiding(true);
	q.SetComponentAscii(false);
	ftxui::Terminal::SetQuirks(q);
#endif
	registerEnums(m);
	registerScreen(m);
	registerDom(m);
	registerTable(m);
	registerComponents(m);
	registerApp(m);
	m.finish();
}
