// Colors, gradients, rendering to text, the cell grid, and facts about the terminal.
#include "tui.hpp"
#include <ftxui/component/app.hpp>
#include <ftxui/dom/linear_gradient.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/dom/requirement.hpp>
#include <ftxui/screen/color_info.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>
using namespace ymmlib;
using namespace ftxui;

Class *colorClass = nullptr, *gradientClass = nullptr, *surfaceClass = nullptr;
std::unique_ptr<Caller> callFn;

static std::string pendingType, pendingMessage;
static bool pending = false;
Value safeCall(const Value &fn, const std::vector<Value> &args) {
	try {
		return (*callFn)(fn, args, 0, 0);
	} catch (const LangError &e) {
		if (!pending) {
			pending = true;
			pendingType = e.type;
			pendingMessage = e.message;
		}
		if (ftxui::App *app = ftxui::App::Active()) // an error ends the running loop; loop() raises it
			app->Exit();
		return Value::None();
	}
}
void raisePending() {
	if (!pending)
		return;
	pending = false;
	throw LangError(pendingType, pendingMessage, -3000000, 0, 0);
}

static std::unordered_map<std::string, Color> &palette() {
	static std::unordered_map<std::string, Color> p;
	if (p.empty()) {
		for (int i = 0; i < 256; i++)
			p[lowerCase(GetColorInfo(Color::Palette256(i)).name)] = Color(Color::Palette256(i));
		for (int i = 0; i < 16; i++) // the 16 basic names win: they follow the terminal's own theme
			p[lowerCase(GetColorInfo(Color::Palette16(i)).name)] = Color(Color::Palette16(i));
		p["default"] = Color();
	}
	return p;
}
Value wrapColor(Color c) { return colorClass->make(new Color(c)); }
Color colorOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type == ValueType::INSTANCE)
		return *static_cast<Color *>(colorClass->handleOf(v, l, c));
	std::string s = v.asString();
	if (!s.empty() && s[0] == '#') {
		std::string h = s.substr(1);
		if (h.size() == 3)
			h = {h[0], h[0], h[1], h[1], h[2], h[2]};
		char *end = nullptr;
		unsigned long n = strtoul(h.c_str(), &end, 16);
		if (h.size() != 6 || *end)
			throw ValueError(fn + ": '" + s + "' is not a color: write #rrggbb or #rgb", l, c);
		return Color::RGB((uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n);
	}
	auto it = palette().find(lowerCase(s));
	if (it == palette().end())
		throw ValueError(fn + ": unknown color '" + s + "'; use a name from Tui.colorNames(), \"#rrggbb\", or Tui.rgb(r, g, b)", l, c);
	return it->second;
}
static uint8_t byteArg(Args &a, size_t i, const char *fn, const char *what) {
	if (a.i(i) < 0 || a.i(i) > 255)
		throw ValueError(std::string(fn) + ": " + what + " must be from 0 to 255, got " + std::to_string(a.i(i)), a.line, a.col);
	return (uint8_t)a.i(i);
}
std::function<void(Cell &)> stylizerOf(const Value &dict, const std::string &fn, int l, int c) {
	struct Style {
		bool hasFg = false, hasBg = false, hasChar = false;
		Color fg, bg;
		std::string ch;
		std::vector<std::pair<std::string, bool>> flags;
	};
	Style s;
	for (const auto &kv : static_cast<DictObject *>(dict.ref.get())->items) {
		std::string k = kv.first.type == ValueType::STRING ? kv.first.asString() : "";
		const Value &x = kv.second;
		if (k == "color") s.fg = colorOf(x, fn, l, c), s.hasFg = true;
		else if (k == "bgcolor") s.bg = colorOf(x, fn, l, c), s.hasBg = true;
		else if (k == "char" && x.type == ValueType::STRING) s.ch = x.asString(), s.hasChar = true;
		else if (x.type == ValueType::BOOL && (k == "bold" || k == "dim" || k == "italic" || k == "inverted" || k == "underlined" || k == "underlinedDouble" || k == "blink" || k == "strikethrough"))
			s.flags.push_back({k, x.asBool()});
		else
			throw ValueError(fn + ": bad style entry \"" + k + "\" (use \"color\", \"bgcolor\", \"char\": str, and the bools \"bold\", \"dim\", \"italic\", \"inverted\", \"underlined\", \"underlinedDouble\", \"blink\", \"strikethrough\")", l, c);
	}
	return [s](Cell &cell) {
		if (s.hasFg) cell.foreground_color = s.fg;
		if (s.hasBg) cell.background_color = s.bg;
		if (s.hasChar) cell.character = s.ch;
		for (const auto &f : s.flags) {
			if (f.first == "bold") cell.bold = f.second;
			else if (f.first == "dim") cell.dim = f.second;
			else if (f.first == "italic") cell.italic = f.second;
			else if (f.first == "inverted") cell.inverted = f.second;
			else if (f.first == "underlined") cell.underlined = f.second;
			else if (f.first == "underlinedDouble") cell.underlined_double = f.second;
			else if (f.first == "blink") cell.blink = f.second;
			else cell.strikethrough = f.second;
		}
	};
}
// lay an element out on a grid of the given size (0: as wide or tall as the element asks, at most the terminal)
static Screen draw(Args &a, const std::string &fn, size_t ei, size_t wi, size_t hi) {
	Element e = elementOf(a.v(ei), fn, a.line, a.col);
	long long w = a.has(wi) ? a.i(wi) : 0, h = a.has(hi) ? a.i(hi) : 0;
	if (w < 0 || h < 0 || w > 2000 || h > 2000)
		throw ValueError(fn + ": width and height must be from 0 to 2000", a.line, a.col);
	int rows = h ? (int)h : Dimension::Fit(e).dimy;
	if (w && !h) {
		// text that wraps needs more rows in a narrow width than it asks for by itself: lay it out once at this
		// width, then read how high it wants to be
		Screen probe(static_cast<int>(w), 1);
		Render(probe, e);
		rows = std::max(1, std::min(e->requirement().min_y, 2000));
	}
	Screen s = Screen::Create(w ? Dimension::Fixed((int)w) : Dimension::Fit(e), Dimension::Fixed(rows));
	Render(s, e);
	raisePending();
	return s;
}
static std::string plainText(const Screen &s) {
	std::string out;
	for (int y = 0; y < s.dimy(); y++) {
		std::string line;
		for (int x = 0; x < s.dimx(); x++)
			line += s.CellAt(x, y).character.empty() ? " " : s.CellAt(x, y).character;
		size_t end = line.find_last_not_of(' ');
		out += (end == std::string::npos ? "" : line.substr(0, end + 1)) + "\n";
	}
	return out;
}
static const char *colorSupportName(Terminal::Color c) {
	return c == Terminal::Palette1 ? "none" : c == Terminal::Palette16 ? "16" : c == Terminal::Palette256 ? "256" : "truecolor";
}

void registerScreen(Module &m) {
	callFn.reset(new Caller(m.caller()));
	Class &C = m.cls("Color", "A color: one of the terminal's 16, one of the 256 palette colors, or any red-green-blue value. Where a color is asked, a str also works: a name (\"Red\", \"DarkOliveGreen1\", \"default\") or \"#rrggbb\".");
	colorClass = &C;
	C.resource([](void *p) { delete static_cast<Color *>(p); });
	m.fn("rgb", {{"red", "int"}, {"green", "int"}, {"blue", "int"}}, "Color", "A color from red, green and blue, each 0 to 255.", [](Args &a) {
		return wrapColor(Color::RGB(byteArg(a, 0, "Tui.rgb", "red"), byteArg(a, 1, "Tui.rgb", "green"), byteArg(a, 2, "Tui.rgb", "blue")));
	});
	m.fn("rgba", {{"red", "int"}, {"green", "int"}, {"blue", "int"}, {"alpha", "int"}}, "Color", "A color with an alpha (0 clear to 255 solid), blended with what is under it.", [](Args &a) {
		return wrapColor(Color::RGBA(byteArg(a, 0, "Tui.rgba", "red"), byteArg(a, 1, "Tui.rgba", "green"), byteArg(a, 2, "Tui.rgba", "blue"), byteArg(a, 3, "Tui.rgba", "alpha")));
	});
	m.fn("hsv", {{"hue", "int"}, {"saturation", "int"}, {"value", "int"}}, "Color", "A color from hue, saturation and value, each 0 to 255.", [](Args &a) {
		return wrapColor(Color::HSV(byteArg(a, 0, "Tui.hsv", "hue"), byteArg(a, 1, "Tui.hsv", "saturation"), byteArg(a, 2, "Tui.hsv", "value")));
	});
	m.fn("hsva", {{"hue", "int"}, {"saturation", "int"}, {"value", "int"}, {"alpha", "int"}}, "Color", "hsv with an alpha.", [](Args &a) {
		return wrapColor(Color::HSVA(byteArg(a, 0, "Tui.hsva", "hue"), byteArg(a, 1, "Tui.hsva", "saturation"), byteArg(a, 2, "Tui.hsva", "value"), byteArg(a, 3, "Tui.hsva", "alpha")));
	});
	m.fn("color", {{"name", "str"}}, "Color", "A color by name (\"Red\", \"GrayDark\", \"DarkOliveGreen1\", \"default\") or \"#rrggbb\".", [](Args &a) { return wrapColor(colorOf(a.v(0), "Tui.color", a.line, a.col)); });
	m.fn("color256", {{"index", "int"}}, "Color", "The palette color with an index from 0 to 255.", [](Args &a) { return wrapColor(Color(Color::Palette256(byteArg(a, 0, "Tui.color256", "index")))); });
	m.fn("colorNames", {}, "list[str]", "Every color name, sorted.", [](Args &) {
		std::vector<std::string> names;
		for (const auto &kv : palette())
			names.push_back(kv.first);
		std::sort(names.begin(), names.end());
		std::vector<Value> out;
		for (const auto &n : names)
			out.push_back(Value::String(n));
		return Value::List(out);
	});
	m.fn("colorInfo", {{"index", "int"}}, "dict", "The palette color with an index from 0 to 255: {\"name\", \"red\", \"green\", \"blue\", \"hue\", \"saturation\", \"value\", \"index16\"} (index16 is the nearest of the 16 basic colors).", [](Args &a) {
		ColorInfo i = GetColorInfo(Color::Palette256(byteArg(a, 0, "Tui.colorInfo", "index")));
		return dictOf({{"name", Value::String(i.name)}, {"red", Value::Int(i.red)}, {"green", Value::Int(i.green)}, {"blue", Value::Int(i.blue)}, {"hue", Value::Int(i.hue)}, {"saturation", Value::Int(i.saturation)}, {"value", Value::Int(i.value)}, {"index16", Value::Int(i.index_16)}});
	});
	m.fn("interpolate", {{"t", "float"}, {"from", "Color | str"}, {"to", "Color | str"}}, "Color", "The color at t (0 to 1) on the way from one color to another.", [](Args &a) {
		return wrapColor(Color::Interpolate((float)a.f(0), colorOf(a.v(1), "Tui.interpolate", a.line, a.col), colorOf(a.v(2), "Tui.interpolate", a.line, a.col)));
	});
	m.fn("blend", {{"under", "Color | str"}, {"over", "Color | str"}}, "Color", "over laid on under, using over's alpha.", [](Args &a) {
		return wrapColor(Color::Blend(colorOf(a.v(0), "Tui.blend", a.line, a.col), colorOf(a.v(1), "Tui.blend", a.line, a.col)));
	});

	Class &G = m.cls("Gradient", "A color that changes along a line, for Element.color and Element.bgcolor. Made by Tui.gradient.");
	gradientClass = &G;
	G.resource([](void *p) { delete static_cast<LinearGradient *>(p); });
	Class *gp = &G;
	m.fn("gradient", {{"colors?", "list"}, {"angle?", "float"}}, "Gradient", "A gradient through the given colors, evenly spread. angle in degrees: 0 goes left to right, 90 top to bottom.", [gp](Args &a) {
		auto *g = new LinearGradient();
		std::unique_ptr<LinearGradient> hold(g);
		if (a.has(1))
			g->Angle((float)a.f(1));
		if (a.has(0))
			for (const auto &e : static_cast<ListObject *>(a.v(0).ref.get())->elements)
				g->Stop(colorOf(e, "Tui.gradient", a.line, a.col));
		return gp->make(hold.release());
	});
	G.method("stop", {{"color", "Color | str"}, {"position?", "float"}}, "None", "Add a color, at a position from 0 to 1 (without one, the stops are spread evenly).", [](Args &a) {
		auto *g = a.handle<LinearGradient>();
		Color col = colorOf(a.v(0), "Tui.Gradient.stop", a.line, a.col);
		if (a.has(1))
			g->Stop(col, (float)a.f(1));
		else
			g->Stop(col);
		return Value::None();
	});
	G.method("angle", {{"degrees", "float"}}, "None", "Turn the gradient.", [](Args &a) {
		a.handle<LinearGradient>()->Angle((float)a.f(0));
		return Value::None();
	});

	Class &S = m.cls("Surface", "A grid of character cells: what an element looks like once it is laid out. Made by Tui.draw.");
	surfaceClass = &S;
	S.resource([](void *p) { delete static_cast<Screen *>(p); });
	Class *sp = &S;
	m.fn("draw", {{"element", "Element | str"}, {"width?", "int"}, {"height?", "int"}}, "Surface", "Lay an element out. Without a width or height it takes the room it asks for, at most the terminal's.", [sp](Args &a) {
		return sp->make(new Screen(draw(a, "Tui.draw", 0, 1, 2)));
	});
	m.fn("render", {{"element", "Element | str"}, {"width?", "int"}, {"height?", "int"}}, "str", "The element as text with the terminal's color and style codes, ready to print.", [](Args &a) {
		return Value::String(draw(a, "Tui.render", 0, 1, 2).ToString());
	});
	m.fn("renderText", {{"element", "Element | str"}, {"width?", "int"}, {"height?", "int"}}, "str", "The element as plain text, one line per row, without colors or styles.", [](Args &a) {
		return Value::String(plainText(draw(a, "Tui.renderText", 0, 1, 2)));
	});
	m.fn("show", {{"element", "Element | str"}}, "None", "Print the element on the terminal, in the room it asks for.", [](Args &a) {
		Screen s = draw(a, "Tui.show", 0, 1, 2);
		s.Print();
		printf("\n");
		fflush(stdout);
		return Value::None();
	});
	S.method("width", {}, "int", "Number of columns.", [](Args &a) { return Value::Int(a.handle<Screen>()->dimx()); });
	S.method("height", {}, "int", "Number of rows.", [](Args &a) { return Value::Int(a.handle<Screen>()->dimy()); });
	S.method("text", {}, "str", "The cells as plain text.", [](Args &a) { return Value::String(plainText(*a.handle<Screen>())); });
	S.method("toString", {}, "str", "The cells as text with color and style codes.", [](Args &a) { return Value::String(a.handle<Screen>()->ToString()); });
	S.method("print", {}, "None", "Print the cells on the terminal.", [](Args &a) {
		a.handle<Screen>()->Print();
		fflush(stdout);
		return Value::None();
	});
	S.method("resetPosition", {{"clear?", "bool"}}, "str", "The terminal codes that move the cursor back to the top left of this surface after print(), so that printing the next frame overwrites it (with clear true the old frame is erased first): for animations without an App.", [](Args &a) {
		return Value::String(a.handle<Screen>()->ResetPosition(a.has(0) && a.b(0)));
	});
	S.method("clear", {}, "None", "Empty every cell.", [](Args &a) {
		a.handle<Screen>()->Clear();
		return Value::None();
	});
	auto inside = [](Args &a, Screen *s, const char *fn) {
		if (a.i(0) < 0 || a.i(0) >= s->dimx() || a.i(1) < 0 || a.i(1) >= s->dimy())
			throw IndexError(std::string(fn) + ": cell (" + std::to_string(a.i(0)) + ", " + std::to_string(a.i(1)) + ") is outside the " + std::to_string(s->dimx()) + " x " + std::to_string(s->dimy()) + " surface", a.line, a.col);
	};
	S.method("cell", {{"x", "int"}, {"y", "int"}}, "dict", "One cell: {\"char\", \"color\", \"bgcolor\" (Color objects), \"bold\", \"dim\", \"italic\", \"inverted\", \"underlined\", \"underlinedDouble\", \"blink\", \"strikethrough\", \"link\"}.", [inside](Args &a) {
		auto *s = a.handle<Screen>();
		inside(a, s, "Tui.Surface.cell");
		const Cell &c = s->CellAt((int)a.i(0), (int)a.i(1));
		return dictOf({{"char", Value::String(c.character)}, {"color", wrapColor(c.foreground_color)}, {"bgcolor", wrapColor(c.background_color)}, {"bold", Value::Bool(c.bold)}, {"dim", Value::Bool(c.dim)}, {"italic", Value::Bool(c.italic)}, {"inverted", Value::Bool(c.inverted)}, {"underlined", Value::Bool(c.underlined)}, {"underlinedDouble", Value::Bool(c.underlined_double)}, {"blink", Value::Bool(c.blink)}, {"strikethrough", Value::Bool(c.strikethrough)}, {"link", Value::String(s->Hyperlink(c.hyperlink))}});
	});
	S.method("setCell", {{"x", "int"}, {"y", "int"}, {"style", "dict"}}, "None", "Change one cell: a dict with any of \"char\", \"color\", \"bgcolor\", \"bold\", \"dim\", \"italic\", \"inverted\", \"underlined\", \"underlinedDouble\", \"blink\", \"strikethrough\".", [inside](Args &a) {
		auto *s = a.handle<Screen>();
		inside(a, s, "Tui.Surface.setCell");
		stylizerOf(a.v(2), "Tui.Surface.setCell", a.line, a.col)(s->CellAt((int)a.i(0), (int)a.i(1)));
		return Value::None();
	});
	C.method("equals", {{"other", "Color | str"}}, "bool", "True when both are the same color.", [](Args &a) { return Value::Bool(*a.handle<Color>() == colorOf(a.v(0), "Tui.Color.equals", a.line, a.col)); });

	m.fn("terminalSize", {}, "dict", "The terminal's {\"width\", \"height\"} in cells.", [](Args &) {
		Dimensions d = Terminal::Size();
		return dictOf({{"width", Value::Int(d.dimx)}, {"height", Value::Int(d.dimy)}});
	});
	m.fn("setFallbackSize", {{"width", "int"}, {"height", "int"}}, "None", "The size to assume when the output is not a terminal (a file, a pipe).", [](Args &a) {
		if (a.i(0) < 1 || a.i(1) < 1)
			throw ValueError("Tui.setFallbackSize: width and height must be at least 1", a.line, a.col);
		Terminal::SetFallbackSize({(int)a.i(0), (int)a.i(1)});
		return Value::None();
	});
	m.fn("colorSupport", {}, "str", "What the terminal can show: \"none\", \"16\", \"256\" or \"truecolor\".", [](Args &) { return Value::String(colorSupportName(Terminal::ColorSupport())); });
	m.fn("setColorSupport", {{"level", "str"}}, "None", "Force the color level: \"none\", \"16\", \"256\" or \"truecolor\". Colors are then reduced to it.", [](Args &a) {
		std::string l = a.s(0);
		if (l != "none" && l != "16" && l != "256" && l != "truecolor")
			throw ValueError("Tui.setColorSupport: level must be \"none\", \"16\", \"256\" or \"truecolor\", got '" + l + "'", a.line, a.col);
		Terminal::SetColorSupport(l == "none" ? Terminal::Palette1 : l == "16" ? Terminal::Palette16 : l == "256" ? Terminal::Palette256 : Terminal::TrueColor);
		return Value::None();
	});
	m.fn("quirk", {{"name", "str"}}, "bool", "A setting of the terminal: \"blockCharacters\" (it draws the half-block characters), \"cursorHiding\" (it can hide the cursor), \"componentAscii\" (components use plain ASCII).", [](Args &a) {
		Terminal::Quirks q = Terminal::GetQuirks();
		std::string n = a.s(0);
		if (n == "blockCharacters") return Value::Bool(q.BlockCharacters());
		if (n == "cursorHiding") return Value::Bool(q.CursorHiding());
		if (n == "componentAscii") return Value::Bool(q.ComponentAscii());
		throw ValueError("Tui.quirk: unknown name '" + n + "', use \"blockCharacters\", \"cursorHiding\" or \"componentAscii\"", a.line, a.col);
	});
	m.fn("setQuirk", {{"name", "str"}, {"on", "bool"}}, "None", "Change a setting of the terminal (see quirk).", [](Args &a) {
		Terminal::Quirks q = Terminal::GetQuirks();
		std::string n = a.s(0);
		if (n == "blockCharacters") q.SetBlockCharacters(a.b(1));
		else if (n == "cursorHiding") q.SetCursorHiding(a.b(1));
		else if (n == "componentAscii") q.SetComponentAscii(a.b(1));
		else throw ValueError("Tui.setQuirk: unknown name '" + n + "', use \"blockCharacters\", \"cursorHiding\" or \"componentAscii\"", a.line, a.col);
		Terminal::SetQuirks(q);
		return Value::None();
	});
	m.fn("stringWidth", {{"text", "str"}}, "int", "How many cells a text takes on the terminal (wide characters count 2, combining marks 0).", [](Args &a) { return Value::Int(string_width(a.s(0))); });
	m.fn("glyphs", {{"text", "str"}}, "list[str]", "The text split into what the terminal draws as one character each.", [](Args &a) {
		std::vector<Value> out;
		for (const auto &g : Utf8ToGlyphs(a.s(0)))
			if (!g.empty()) // the library adds an empty entry for the second cell of a wide character
				out.push_back(Value::String(g));
		return Value::List(out);
	});
}
