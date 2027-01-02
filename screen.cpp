// Colors, cells, gradients, the cell grid (Screen), and facts about the terminal.
#include "tui.hpp"
#include "enums.hpp"
#include <ftxui/component/app.hpp>
#include <ftxui/dom/linear_gradient.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/dom/requirement.hpp>
#include <ftxui/screen/color_info.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>
using namespace ymmlib;
using namespace ftxui;

Class *colorClass = nullptr, *gradientClass = nullptr, *screenClass = nullptr, *cellClass = nullptr, *colorInfoClass = nullptr, *terminalInfoClass = nullptr;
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

Value vec2(double x, double y) { return Value::Vector({Value::Float(x), Value::Float(y)}); }
static Value ivec2(long long x, long long y) { return Value::Vector({Value::Int(x), Value::Int(y)}); }
Value fieldOf(const Value &v, const char *name) {
	if (v.type != ValueType::INSTANCE)
		return Value::None();
	auto &f = static_cast<InstanceObject *>(v.ref.get())->fields;
	auto it = f.find(name);
	return it == f.end() ? Value::None() : it->second;
}
Value fieldsObject(Class *cls, const std::vector<std::pair<std::string, Value>> &kv) {
	Value v = cls->make(nullptr);
	auto &f = static_cast<InstanceObject *>(v.ref.get())->fields;
	for (const auto &p : kv)
		f[p.first] = p.second;
	return v;
}

// ------------------------------------------------------------------------------------------------ colors
// A Color object keeps what it was made from, and builds FTXUI's color at the moment it is used: FTXUI reduces a
// color to what the terminal supports when the color is made, and that can change (Terminal.set_color_support).
struct ColorV {
	int kind = 0; // 0 default, 1 palette of 16, 2 palette of 256, 3 true color
	int idx = 0;
	uint8_t r = 0, g = 0, b = 0, a = 255;
};
static Color toColor(const ColorV &c) {
	switch (c.kind) {
	case 1: return Color(Color::Palette16(c.idx));
	case 2: return Color(Color::Palette256(c.idx));
	case 3: return Color(c.r, c.g, c.b, c.a);
	}
	return Color();
}
static ColorV describe(const Color &c) {
	ColorV v;
	std::string p = c.Print(false);
	if (p == "39")
		return v;
	if (p.rfind("38;5;", 0) == 0) {
		v.kind = 2;
		v.idx = atoi(p.c_str() + 5);
		return v;
	}
	if (p.rfind("38;2;", 0) == 0) {
		int r = 0, g = 0, b = 0;
		sscanf(p.c_str() + 5, "%d;%d;%d", &r, &g, &b);
		v.kind = 3;
		v.r = (uint8_t)r;
		v.g = (uint8_t)g;
		v.b = (uint8_t)b;
		return v;
	}
	int code = atoi(p.c_str());
	v.kind = 1;
	v.idx = code >= 90 ? code - 90 + 8 : code - 30;
	return v;
}
static void rgbOf(const ColorV &c, int &r, int &g, int &b);
// a Color is a plain object with fields (kind, index, red, green, blue, alpha), so that two equal colors compare
// equal with === too
static Value wrapColorV(const ColorV &c) {
	int r, g, b;
	rgbOf(c, r, g, b);
	return fieldsObject(colorClass, {{"kind", Value::Int(c.kind)}, {"index", Value::Int(c.kind == 1 || c.kind == 2 ? c.idx : 0)}, {"red", Value::Int(r)}, {"green", Value::Int(g)}, {"blue", Value::Int(b)}, {"alpha", Value::Int(c.a)}});
}
Value wrapColor(Color c) { return wrapColorV(describe(c)); }
static bool numberOf(const Value &v, double &out) {
	if (v.type == ValueType::INT)
		out = (double)v.asInt();
	else if (v.type == ValueType::FLOAT)
		out = v.asFloat();
	else
		return false;
	return true;
}
static const std::vector<Value> *seqOf(const Value &v) {
	if (v.type == ValueType::LIST)
		return &static_cast<ListObject *>(v.ref.get())->elements;
	if (v.type == ValueType::VECTOR)
		return &static_cast<VectorObject *>(v.ref.get())->elements;
	if (v.type == ValueType::TUPLE)
		return &static_cast<TupleObject *>(v.ref.get())->elements;
	return nullptr;
}
static ColorV colorVOf(const Value &v, const std::string &fn, int l, int c) {
	if (isInstanceOf(v, "Color")) {
		ColorV r;
		long long f[6];
		const char *names[6] = {"kind", "index", "red", "green", "blue", "alpha"};
		for (int i = 0; i < 6; i++) {
			Value x = fieldOf(v, names[i]);
			if (x.type != ValueType::INT || x.asInt() < 0 || x.asInt() > 255)
				throw ValueError(fn + ": Color." + names[i] + " must be an int from 0 to 255", l, c);
			f[i] = x.asInt();
		}
		if (f[0] > 3 || (f[0] == 1 && f[1] > 15))
			throw ValueError(fn + ": Color.kind or Color.index is out of range", l, c);
		r.kind = (int)f[0];
		r.idx = (int)f[1];
		r.r = (uint8_t)f[2];
		r.g = (uint8_t)f[3];
		r.b = (uint8_t)f[4];
		r.a = (uint8_t)f[5];
		return r;
	}
	if (v.type == ValueType::INT) {
		if (v.asInt() < 0 || v.asInt() > 255)
			throw ValueError(fn + ": a palette index must be from 0 to 255, got " + std::to_string(v.asInt()), l, c);
		ColorV r;
		r.kind = 2;
		r.idx = (int)v.asInt();
		return r;
	}
	if (const auto *s = seqOf(v)) {
		if (s->size() != 3 && s->size() != 4)
			throw ValueError(fn + ": a color given as a vector or list needs 3 or 4 numbers (red, green, blue, alpha), got " + std::to_string(s->size()), l, c);
		ColorV r;
		r.kind = 3;
		uint8_t *dst[4] = {&r.r, &r.g, &r.b, &r.a};
		for (size_t i = 0; i < s->size(); i++) {
			double d;
			if (!numberOf((*s)[i], d) || d < 0 || d > 255 || d != (double)(long long)d)
				throw ValueError(fn + ": the numbers of a color must be ints from 0 to 255", l, c);
			*dst[i] = (uint8_t)d;
		}
		return r;
	}
	throw TypeError(fn + ": expected a Color, a Palette member or a vector <r, g, b>, got " + typeOf(v), l, c);
}
Color colorOf(const Value &v, const std::string &fn, int l, int c) { return toColor(colorVOf(v, fn, l, c)); }
static uint8_t byteArg(Args &a, size_t i, const char *fn, const char *what) {
	if (a.i(i) < 0 || a.i(i) > 255)
		throw ValueError(std::string(fn) + ": " + what + " must be from 0 to 255, got " + std::to_string(a.i(i)), a.line, a.col);
	return (uint8_t)a.i(i);
}
static ColorInfo infoOf(int index) { return GetColorInfo(Color::Palette256(index)); }
static void rgbOf(const ColorV &c, int &r, int &g, int &b) {
	if (c.kind == 3) {
		r = c.r, g = c.g, b = c.b;
	} else if (c.kind == 1) {
		ColorInfo i = GetColorInfo(Color::Palette16(c.idx));
		r = i.red, g = i.green, b = i.blue;
	} else if (c.kind == 2) {
		ColorInfo i = infoOf(c.idx);
		r = i.red, g = i.green, b = i.blue;
	} else
		r = g = b = 0;
}
static std::string colorText(const ColorV &c) {
	if (c.kind == 0)
		return "Color.DEFAULT";
	if (c.kind == 3)
		return "Color(" + std::to_string(c.r) + ", " + std::to_string(c.g) + ", " + std::to_string(c.b) + (c.a == 255 ? "" : ", " + std::to_string(c.a)) + ")";
	static const char *basic[16] = {"BLACK", "RED", "GREEN", "YELLOW", "BLUE", "MAGENTA", "CYAN", "GRAY_LIGHT", "GRAY_DARK", "RED_LIGHT", "GREEN_LIGHT", "YELLOW_LIGHT", "BLUE_LIGHT", "MAGENTA_LIGHT", "CYAN_LIGHT", "WHITE"};
	if (c.kind == 1)
		return std::string("Color.") + basic[c.idx & 15];
	return "Color.palette(" + std::to_string(c.idx) + ")";
}

// ------------------------------------------------------------------------------------------------ cells
static const char *BOOL_FIELDS[] = {"bold", "dim", "italic", "inverted", "underlined", "underlined_double", "blink", "strikethrough", "automerge"};
static void setFlag(Cell &c, const std::string &k, bool v) {
	if (k == "bold") c.bold = v;
	else if (k == "dim") c.dim = v;
	else if (k == "italic") c.italic = v;
	else if (k == "inverted") c.inverted = v;
	else if (k == "underlined") c.underlined = v;
	else if (k == "underlined_double") c.underlined_double = v;
	else if (k == "blink") c.blink = v;
	else if (k == "strikethrough") c.strikethrough = v;
	else c.automerge = v;
}
static bool getFlag(const Cell &c, const std::string &k) {
	if (k == "bold") return c.bold;
	if (k == "dim") return c.dim;
	if (k == "italic") return c.italic;
	if (k == "inverted") return c.inverted;
	if (k == "underlined") return c.underlined;
	if (k == "underlined_double") return c.underlined_double;
	if (k == "blink") return c.blink;
	if (k == "strikethrough") return c.strikethrough;
	return c.automerge;
}
static Value cellValue(const Cell &c, const std::string &link) {
	std::vector<std::pair<std::string, Value>> kv{{"character", Value::String(c.character)}, {"color", wrapColor(c.foreground_color)}, {"bgcolor", wrapColor(c.background_color)}, {"link", Value::String(link)}};
	for (const char *f : BOOL_FIELDS)
		kv.push_back({f, Value::Bool(getFlag(c, f))});
	return fieldsObject(cellClass, kv);
}
Cell cellOf(const Value &v, const std::string &fn, int l, int c) {
	if (!isInstanceOf(v, "Cell"))
		throw TypeError(fn + ": expected a Cell, got " + typeOf(v), l, c);
	Cell cell;
	Value ch = fieldOf(v, "character");
	if (ch.type != ValueType::STRING)
		throw TypeError(fn + ": the character of a Cell must be a str, got " + typeOf(ch), l, c);
	cell.character = ch.asString();
	cell.foreground_color = colorOf(fieldOf(v, "color"), fn + " (Cell.color)", l, c);
	cell.background_color = colorOf(fieldOf(v, "bgcolor"), fn + " (Cell.bgcolor)", l, c);
	for (const char *f : BOOL_FIELDS) {
		Value b = fieldOf(v, f);
		if (b.type != ValueType::BOOL)
			throw TypeError(fn + ": Cell." + f + " must be a bool, got " + typeOf(b), l, c);
		setFlag(cell, f, b.asBool());
	}
	return cell;
}
std::function<void(Cell &)> stylizerOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type != ValueType::DICT) {
		if (isInstanceOf(v, "Cell")) {
			Cell whole = cellOf(v, fn, l, c);
			return [whole](Cell &cell) {
				uint8_t link = cell.hyperlink;
				cell = whole;
				cell.hyperlink = link;
			};
		}
		Color col = colorOf(v, fn, l, c);
		return [col](Cell &cell) { cell.foreground_color = col; };
	}
	struct Style {
		bool hasFg = false, hasBg = false, hasChar = false;
		Color fg, bg;
		std::string ch;
		std::vector<std::pair<std::string, bool>> flags;
	};
	Style s;
	for (const auto &kv : static_cast<DictObject *>(v.ref.get())->items) {
		std::string k = kv.first.type == ValueType::STRING ? kv.first.asString() : "";
		const Value &x = kv.second;
		bool isFlag = false;
		for (const char *f : BOOL_FIELDS)
			isFlag = isFlag || k == f;
		if (k == "color") s.fg = colorOf(x, fn, l, c), s.hasFg = true;
		else if (k == "bgcolor") s.bg = colorOf(x, fn, l, c), s.hasBg = true;
		else if (k == "character" && x.type == ValueType::STRING) s.ch = x.asString(), s.hasChar = true;
		else if (isFlag && x.type == ValueType::BOOL)
			s.flags.push_back({k, x.asBool()});
		else
			throw ValueError(fn + ": bad style entry \"" + k + "\" (use \"color\", \"bgcolor\", \"character\": str, and the bools \"bold\", \"dim\", \"italic\", \"inverted\", \"underlined\", \"underlined_double\", \"blink\", \"strikethrough\", \"automerge\")", l, c);
	}
	return [s](Cell &cell) {
		if (s.hasFg) cell.foreground_color = s.fg;
		if (s.hasBg) cell.background_color = s.bg;
		if (s.hasChar) cell.character = s.ch;
		for (const auto &f : s.flags)
			setFlag(cell, f.first, f.second);
	};
}

// ------------------------------------------------------------------------------------------------ drawing
// lay an element out on a grid of the given size (0: as wide or tall as the element asks, at most the terminal)
Screen drawElement(Element e, long long w, long long h, const std::string &fn, int l, int c) {
	if (w < 0 || h < 0 || w > 2000 || h > 2000 || w * h > 1000000)
		throw ValueError(fn + ": width and height must be from 0 to 2000, and at most 1000000 cells together", l, c);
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
std::string plainText(const Screen &s) {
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
Value wrapScreen(Screen s) { return screenClass->make(new Screen(std::move(s))); }
Screen &screenHandle(const Value &v, int l, int c) { return *static_cast<Screen *>(screenClass->handleOf(v, l, c)); }

static Terminal::Color supportOf(long long v) { return (Terminal::Color)v; }

void registerScreen(Module &m) {
	callFn.reset(new Caller(m.caller()));

	// ---- Cell
	Class &L = m.cls("Cell", "One character cell of a Screen: its character, colors and attributes. All of them are fields, which you may change. A cell given where a style is asked replaces the whole cell; a dict {\"bold\": true, ...} changes only what it names (keys: color, bgcolor, character, bold, dim, italic, inverted, underlined, underlined_double, blink, strikethrough, automerge).");
	cellClass = &L;
	for (const char *p : {"character", "link"}) L.property(p, "str", "");
	for (const char *p : BOOL_FIELDS) L.property(p, "bool", "");
	L.ctor({{"character?", "str"}, {"color?", T_COLOR}, {"bgcolor?", T_COLOR}}, "A cell showing the character (default none) in the colors (default: the terminal's own). Fields: character, color, bgcolor, bold, dim, italic, inverted, underlined, underlined_double, blink, strikethrough, automerge (bools), link (str, set only on cells read from a Screen).", [](Args &a) -> void * {
		auto &f = a.self()->fields;
		f["character"] = Value::String(a.has(0) ? a.s(0) : "");
		f["color"] = a.has(1) ? wrapColorV(colorVOf(a.v(1), "Tui.Cell", a.line, a.col)) : wrapColor(Color());
		f["bgcolor"] = a.has(2) ? wrapColorV(colorVOf(a.v(2), "Tui.Cell", a.line, a.col)) : wrapColor(Color());
		f["link"] = Value::String("");
		for (const char *b : BOOL_FIELDS)
			f[b] = Value::Bool(false);
		return nullptr;
	});
	L.method("__to_string__", {}, "str", "Cell('x')", [](Args &a) { return Value::String("Cell('" + fieldOf(a.all[0], "character").asString() + "')"); });
	L.method("__equals__", {{"other", "any"}}, "bool", "Same character, colors and attributes.", [](Args &a) {
		if (!isInstanceOf(a.v(0), "Cell"))
			return Value::Bool(false);
		try {
			Cell x = cellOf(a.all[0], "Cell", a.line, a.col), y = cellOf(a.v(0), "Cell", a.line, a.col);
			bool same = x.character == y.character && x.foreground_color == y.foreground_color && x.background_color == y.background_color;
			for (const char *f : BOOL_FIELDS)
				same = same && getFlag(x, f) == getFlag(y, f);
			return Value::Bool(same);
		} catch (const LangError &) {
			return Value::Bool(false);
		}
	});

	// ---- Color
	Class &C = m.cls("Color", "A color: the terminal's own default, one of its 16, one of the 256 palette colors, or any red-green-blue value. Where a color is asked, a Color, a Palette member (or index 0 to 255), or a vector <r, g, b> / <r, g, b, a> works. Color.RED and the like are the 16 basic colors, which follow the terminal's theme.");
	colorClass = &C;
	C.ctor({{"red", "int"}, {"green", "int"}, {"blue", "int"}, {"alpha?", "int"}}, "A color from red, green and blue, each 0 to 255, and an alpha (0 clear to 255 solid, default) that blends it with what is under it. Fields: kind (ColorKind), index (the palette index of a BASIC or PALETTE color), red, green, blue, alpha; read them, or build a new color.", [](Args &a) -> void * {
		ColorV c;
		c.kind = 3;
		c.r = byteArg(a, 0, "Tui.Color", "red");
		c.g = byteArg(a, 1, "Tui.Color", "green");
		c.b = byteArg(a, 2, "Tui.Color", "blue");
		c.a = a.has(3) ? byteArg(a, 3, "Tui.Color", "alpha") : 255;
		Value v = wrapColorV(c);
		a.self()->fields = static_cast<InstanceObject *>(v.ref.get())->fields;
		return nullptr;
	});
	{
		const char *names[16] = {"BLACK", "RED", "GREEN", "YELLOW", "BLUE", "MAGENTA", "CYAN", "GRAY_LIGHT", "GRAY_DARK", "RED_LIGHT", "GREEN_LIGHT", "YELLOW_LIGHT", "BLUE_LIGHT", "MAGENTA_LIGHT", "CYAN_LIGHT", "WHITE"};
		for (int i = 0; i < 16; i++) {
			ColorV v;
			v.kind = 1;
			v.idx = i;
			C.constant(names[i], wrapColorV(v), "Color", std::string("The terminal's ") + names[i] + ".");
		}
		C.constant("DEFAULT", wrapColorV(ColorV()), "Color", "The terminal's own color (and a transparent one in a Screen).");
	}
	C.staticFn("palette", {{"index", "int | Palette"}}, "Color", "The palette color with an index from 0 to 255.", [](Args &a) {
		ColorV c;
		c.kind = 2;
		c.idx = byteArg(a, 0, "Tui.Color.palette", "index");
		return wrapColorV(c);
	});
	C.staticFn("from_hsv", {{"hue", "int"}, {"saturation", "int"}, {"value", "int"}, {"alpha?", "int"}}, "Color", "A color from hue, saturation and value, each 0 to 255 (and an alpha, default 255).", [](Args &a) {
		uint8_t h = byteArg(a, 0, "Tui.Color.from_hsv", "hue"), s = byteArg(a, 1, "Tui.Color.from_hsv", "saturation"), v = byteArg(a, 2, "Tui.Color.from_hsv", "value");
		return wrapColor(a.has(3) ? Color::HSVA(h, s, v, byteArg(a, 3, "Tui.Color.from_hsv", "alpha")) : Color::HSV(h, s, v));
	});
	C.staticFn("from_hex", {{"text", "str"}}, "Color", "A color from \"#rrggbb\" or \"#rgb\".", [](Args &a) {
		std::string s = a.s(0);
		std::string h = !s.empty() && s[0] == '#' ? s.substr(1) : "x";
		if (h.size() == 3)
			h = {h[0], h[0], h[1], h[1], h[2], h[2]};
		char *end = nullptr;
		unsigned long n = strtoul(h.c_str(), &end, 16);
		if (h.size() != 6 || *end)
			throw ValueError("Tui.Color.from_hex: '" + s + "' is not a color: write #rrggbb or #rgb", a.line, a.col);
		ColorV c;
		c.kind = 3;
		c.r = (uint8_t)(n >> 16);
		c.g = (uint8_t)(n >> 8);
		c.b = (uint8_t)n;
		return wrapColorV(c);
	});
	C.staticFn("palette_info", {{"index", "int | Palette"}}, "ColorInfo", "What FTXUI knows about a palette color.", [](Args &a) {
		ColorInfo i = infoOf(byteArg(a, 0, "Tui.Color.palette_info", "index"));
		return fieldsObject(colorInfoClass, {{"name", Value::String(i.name)}, {"index", Value::Int(i.index_256)}, {"index16", Value::Int(i.index_16)}, {"red", Value::Int(i.red)}, {"green", Value::Int(i.green)}, {"blue", Value::Int(i.blue)}, {"hue", Value::Int(i.hue)}, {"saturation", Value::Int(i.saturation)}, {"value", Value::Int(i.value)}});
	});
	C.method("mix", {{"other", T_COLOR}, {"t", "float"}}, "Color", "The color at t (0 to 1) on the way from this color to other.", [](Args &a) {
		return wrapColor(Color::Interpolate((float)a.f(1), toColor(colorVOf(a.all[0], "Tui.Color", a.line, a.col)), colorOf(a.v(0), "Tui.Color.mix", a.line, a.col)));
	});
	C.method("blend", {{"over", T_COLOR}}, "Color", "over laid on this color, using over's alpha.", [](Args &a) {
		return wrapColor(Color::Blend(toColor(colorVOf(a.all[0], "Tui.Color", a.line, a.col)), colorOf(a.v(0), "Tui.Color.blend", a.line, a.col)));
	});
	C.method("rgb", {}, "vector", "The color as <red, green, blue> (a palette color as FTXUI's table has it; the default color is <0, 0, 0>).", [](Args &a) {
		int r, g, b;
		rgbOf(colorVOf(a.all[0], "Tui.Color", a.line, a.col), r, g, b);
		return Value::Vector({Value::Int(r), Value::Int(g), Value::Int(b)});
	});
	C.method("is_default", {}, "bool", "True for the terminal's own color.", [](Args &a) { return Value::Bool(colorVOf(a.all[0], "Tui.Color", a.line, a.col).kind == 0); });
	C.method("escape", {{"background?", "bool"}}, "str", "The terminal code that selects this color (for text, or for the background).", [](Args &a) { return Value::String("\x1b[" + toColor(colorVOf(a.all[0], "Tui.Color", a.line, a.col)).Print(a.has(0) && a.b(0)) + "m"); });
	C.method("__equals__", {{"other", "any"}}, "bool", "True when both are the same color.", [](Args &a) {
		try {
			return Value::Bool(toColor(colorVOf(a.all[0], "Tui.Color", a.line, a.col)) == colorOf(a.v(0), "Tui.Color", a.line, a.col));
		} catch (const LangError &) {
			return Value::Bool(false);
		}
	});
	C.method("__to_string__", {}, "str", "Color(r, g, b), Color.palette(n) or Color.DEFAULT.", [](Args &a) { return Value::String(colorText(colorVOf(a.all[0], "Tui.Color", a.line, a.col))); });

	Class &I = m.cls("ColorInfo", "What FTXUI knows about a palette color. Fields: name, index, index16 (the nearest of the 16 basic colors), red, green, blue, hue, saturation, value.");
	colorInfoClass = &I;
	I.property("name", "str", "");
	for (const char *p : {"index", "index16", "red", "green", "blue", "hue", "saturation", "value"}) I.property(p, "int", "");
	I.method("__to_string__", {}, "str", "ColorInfo(name)", [](Args &a) { return Value::String("ColorInfo(" + fieldOf(a.all[0], "name").asString() + ")"); });

	// ---- Gradient
	Class &G = m.cls("Gradient", "A color that changes along a line, for Element.color and Element.bgcolor.");
	gradientClass = &G;
	G.resource([](void *p) { delete static_cast<LinearGradient *>(p); });
	G.ctor({{"colors?", "list"}, {"angle?", "float"}}, "A gradient through the given colors, evenly spread. angle in degrees: 0 goes left to right, 90 top to bottom.", [](Args &a) -> void * {
		auto *g = new LinearGradient();
		std::unique_ptr<LinearGradient> hold(g);
		if (a.has(1))
			g->Angle((float)a.f(1));
		if (a.has(0))
			for (const auto &e : static_cast<ListObject *>(a.v(0).ref.get())->elements)
				g->Stop(colorOf(e, "Tui.Gradient", a.line, a.col));
		return hold.release();
	});
	G.method("stop", {{"color", T_COLOR}, {"position?", "float"}}, "None", "Add a color, at a position from 0 to 1 (without one, the stops are spread evenly).", [](Args &a) {
		auto *g = a.handle<LinearGradient>();
		if (a.has(1) && (a.f(1) < 0 || a.f(1) > 1))
			throw ValueError("Tui.Gradient.stop: position must be from 0 to 1", a.line, a.col);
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

	// ---- Screen
	Class &S = m.cls("Screen", "A grid of character cells: what an element looks like once it is laid out (Element.to_screen), or a blank one to draw on.");
	screenClass = &S;
	S.resource([](void *p) { delete static_cast<Screen *>(p); });
	S.ctor({{"width", "int"}, {"height", "int"}}, "A blank grid of width x height cells (each from 1 to 2000).", [](Args &a) -> void * {
		if (a.i(0) < 1 || a.i(1) < 1 || a.i(0) > 2000 || a.i(1) > 2000 || a.i(0) * a.i(1) > 1000000)
			throw ValueError("Tui.Screen: width and height must be from 1 to 2000, and at most 1000000 cells together", a.line, a.col);
		return new Screen((int)a.i(0), (int)a.i(1));
	});
	S.method("width", {}, "int", "Number of columns.", [](Args &a) { return Value::Int(a.handle<Screen>()->dimx()); });
	S.method("height", {}, "int", "Number of rows.", [](Args &a) { return Value::Int(a.handle<Screen>()->dimy()); });
	S.method("size", {}, "vector", "<width, height> in cells.", [](Args &a) { return ivec2(a.handle<Screen>()->dimx(), a.handle<Screen>()->dimy()); });
	S.method("text", {}, "str", "The cells as plain text, one line per row.", [](Args &a) { return Value::String(plainText(*a.handle<Screen>())); });
	S.method("to_ansi", {}, "str", "The cells as text with color and style codes.", [](Args &a) { return Value::String(a.handle<Screen>()->ToString()); });
	S.method("show", {}, "None", "Print the cells on the terminal.", [](Args &a) {
		a.handle<Screen>()->Print();
		fflush(stdout);
		return Value::None();
	});
	S.method("reset_position", {{"clear?", "bool"}}, "str", "The terminal codes that move the cursor back to the top left of this screen after show(), so that printing the next frame overwrites it (with clear true the old frame is erased first): for animations without an App.", [](Args &a) {
		return Value::String(a.handle<Screen>()->ResetPosition(a.has(0) && a.b(0)));
	});
	S.method("clear", {}, "None", "Empty every cell.", [](Args &a) {
		a.handle<Screen>()->Clear();
		return Value::None();
	});
	auto inside = [](Args &a, Screen *s, const char *fn) {
		if (a.i(0) < 0 || a.i(0) >= s->dimx() || a.i(1) < 0 || a.i(1) >= s->dimy())
			throw IndexError(std::string(fn) + ": cell (" + std::to_string(a.i(0)) + ", " + std::to_string(a.i(1)) + ") is outside the " + std::to_string(s->dimx()) + " x " + std::to_string(s->dimy()) + " screen", a.line, a.col);
	};
	S.method("cell", {{"x", "int"}, {"y", "int"}}, "Cell", "A copy of one cell; changing it does not change the screen (use set_cell).", [inside](Args &a) {
		auto *s = a.handle<Screen>();
		inside(a, s, "Tui.Screen.cell");
		const Cell &c = s->CellAt((int)a.i(0), (int)a.i(1));
		return cellValue(c, s->Hyperlink(c.hyperlink));
	});
	S.method("set_cell", {{"x", "int"}, {"y", "int"}, {"style", "Cell | dict | Color | Palette | vector | list"}}, "None", "Change one cell: a Cell replaces it, a dict changes the attributes it names, a color sets the text color.", [inside](Args &a) {
		auto *s = a.handle<Screen>();
		inside(a, s, "Tui.Screen.set_cell");
		stylizerOf(a.v(2), "Tui.Screen.set_cell", a.line, a.col)(s->CellAt((int)a.i(0), (int)a.i(1)));
		return Value::None();
	});
	S.method("cursor_position", {}, "vector", "Where the terminal's cursor goes when this screen is printed, as <x, y>.", [](Args &a) { return ivec2(a.handle<Screen>()->cursor().x, a.handle<Screen>()->cursor().y); });
	S.method("cursor_shape", {}, "int", "The cursor's CursorShape (HIDDEN until set_cursor).", [](Args &a) { return Value::Int(a.handle<Screen>()->cursor().shape); });
	S.method("set_cursor", {{"x", "int"}, {"y", "int"}, {"shape", "CursorShape"}}, "None", "Put the terminal's cursor at a cell, in a shape.", [inside](Args &a) {
		auto *s = a.handle<Screen>();
		inside(a, s, "Tui.Screen.set_cursor");
		s->SetCursor({(int)a.i(0), (int)a.i(1), (Screen::Cursor::Shape)a.i(2)});
		return Value::None();
	});
	S.method("__to_string__", {}, "str", "The cells as plain text.", [](Args &a) { return Value::String(plainText(*a.handle<Screen>())); });

	// ---- Terminal facts
	Class &T = m.cls("Terminal", "Facts about the terminal and settings of how things are drawn. Used through the class: Terminal.size().");
	T.staticFn("size", {}, "vector", "The terminal's <width, height> in cells.", [](Args &) {
		Dimensions d = Terminal::Size();
		return ivec2(d.dimx, d.dimy);
	});
	T.staticFn("set_fallback_size", {{"width", "int"}, {"height", "int"}}, "None", "The size to assume when the output is not a terminal (a file, a pipe).", [](Args &a) {
		if (a.i(0) < 1 || a.i(1) < 1)
			throw ValueError("Tui.Terminal.set_fallback_size: width and height must be at least 1", a.line, a.col);
		Terminal::SetFallbackSize({(int)a.i(0), (int)a.i(1)});
		return Value::None();
	});
	T.staticFn("color_support", {}, "ColorSupport", "What the terminal can show.", [](Args &) { return Value::Int((long long)Terminal::ColorSupport()); });
	T.staticFn("set_color_support", {{"level", "ColorSupport"}}, "None", "Force the color level. Colors made afterwards are reduced to it.", [](Args &a) {
		Terminal::SetColorSupport(supportOf(a.i(0)));
		return Value::None();
	});
	T.staticFn("quirk", {{"quirk", "Quirk"}}, "bool", "Whether a setting of the terminal is on.", [](Args &a) {
		Terminal::Quirks q = Terminal::GetQuirks();
		return Value::Bool(a.i(0) == 0 ? q.BlockCharacters() : a.i(0) == 1 ? q.CursorHiding() : q.ComponentAscii());
	});
	T.staticFn("set_quirk", {{"quirk", "Quirk"}, {"on", "bool"}}, "None", "Change a setting of the terminal.", [](Args &a) {
		Terminal::Quirks q = Terminal::GetQuirks();
		if (a.i(0) == 0) q.SetBlockCharacters(a.b(1));
		else if (a.i(0) == 1) q.SetCursorHiding(a.b(1));
		else q.SetComponentAscii(a.b(1));
		Terminal::SetQuirks(q);
		return Value::None();
	});
	T.staticFn("string_width", {{"text", "str"}}, "int", "How many cells a text takes on the terminal (wide characters count 2, combining marks 0).", [](Args &a) { return Value::Int(string_width(a.s(0))); });
	T.staticFn("glyphs", {{"text", "str"}}, "list[str]", "The text split into what the terminal draws as one character each.", [](Args &a) {
		std::vector<Value> out;
		for (const auto &g : Utf8ToGlyphs(a.s(0)))
			if (!g.empty()) // the library adds an empty entry for the second cell of a wide character
				out.push_back(Value::String(g));
		return Value::List(out);
	});
	terminalInfoClass = &m.cls("TerminalInfo", "What the terminal said about itself once an App started (App.terminal_info). Fields: name, version, emulator, emulator_version, capabilities (list of str).");
	for (const char *p : {"name", "emulator", "emulator_version"}) terminalInfoClass->property(p, "str", "");
	terminalInfoClass->property("version", "int", "");
}
