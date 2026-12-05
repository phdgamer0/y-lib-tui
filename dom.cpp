// Elements: text, separators, gauges, borders, layout boxes, and the styles applied to them.
#include "tui.hpp"
#include <ftxui/dom/flexbox_config.hpp>
#include <ftxui/dom/linear_gradient.hpp>
#include <ftxui/dom/node.hpp>
using namespace ymmlib;
using namespace ftxui;

Class *elementClass = nullptr, *boxClass = nullptr;

Value wrapElement(Element e) { return elementClass->make(new Element(std::move(e))); }
Element elementOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type == ValueType::STRING)
		return text(v.asString());
	if (isInstanceOf(v, "Element"))
		return *static_cast<Element *>(elementClass->handleOf(v, l, c));
	if (isInstanceOf(v, "Component")) // a component shows as what it renders now
		return (*static_cast<Component *>(componentClass->handleOf(v, l, c)))->Render();
	throw TypeError(fn + ": expected an Element or a str, got " + typeOf(v), l, c);
}
Elements elementsOf(const Value &list, const std::string &fn, int l, int c) {
	Elements out;
	for (const auto &e : static_cast<ListObject *>(list.ref.get())->elements)
		out.push_back(elementOf(e, fn, l, c));
	return out;
}
BorderStyle borderStyleOf(const std::string &name, const std::string &fn, int l, int c) {
	static const std::unordered_map<std::string, BorderStyle> m{{"light", LIGHT}, {"dashed", DASHED}, {"heavy", HEAVY}, {"double", DOUBLE}, {"rounded", ROUNDED}, {"empty", EMPTY}};
	auto it = m.find(name);
	if (it == m.end())
		throw ValueError(fn + ": unknown border style '" + name + "', use \"light\", \"dashed\", \"heavy\", \"double\", \"rounded\" or \"empty\"", l, c);
	return it->second;
}
Direction directionOf(const std::string &name, const std::string &fn, int l, int c) {
	static const std::unordered_map<std::string, Direction> m{{"up", Direction::Up}, {"down", Direction::Down}, {"left", Direction::Left}, {"right", Direction::Right}};
	auto it = m.find(name);
	if (it == m.end())
		throw ValueError(fn + ": unknown direction '" + name + "', use \"up\", \"down\", \"left\" or \"right\"", l, c);
	return it->second;
}

// the styles that take no argument: name -> function, with the doc line of the method
struct Plain {
	const char *name;
	Element (*fn)(Element);
	const char *doc;
};
static const std::vector<Plain> &plains() {
	static const std::vector<Plain> p{
		{"bold", bold, "Bold text."},
		{"dim", dim, "Faint text."},
		{"italic", italic, "Italic text."},
		{"inverted", inverted, "Text and background colors swapped."},
		{"underlined", underlined, "Underlined text."},
		{"underlinedDouble", underlinedDouble, "Text with a double underline."},
		{"blink", blink, "Blinking text."},
		{"strikethrough", strikethrough, "Text struck through."},
		{"flex", flex, "Grow and shrink with the room in the surrounding box, both ways."},
		{"flexGrow", flex_grow, "Grow into spare room."},
		{"flexShrink", flex_shrink, "Shrink when room is short."},
		{"xflex", xflex, "flex, across only."},
		{"xflexGrow", xflex_grow, "flexGrow, across only."},
		{"xflexShrink", xflex_shrink, "flexShrink, across only."},
		{"yflex", yflex, "flex, down only."},
		{"yflexGrow", yflex_grow, "flexGrow, down only."},
		{"yflexShrink", yflex_shrink, "flexShrink, down only."},
		{"notflex", notflex, "Keep the size the element asks for."},
		{"frame", frame, "Show the element through a window that scrolls to the focused part, both ways."},
		{"xframe", xframe, "frame, across only."},
		{"yframe", yframe, "frame, down only."},
		{"focus", focus, "Mark the element as the one a frame scrolls to."},
		{"vscrollIndicator", vscroll_indicator, "A scroll bar on the right of a frame."},
		{"hscrollIndicator", hscroll_indicator, "A scroll bar under a frame."},
		{"clearUnder", clear_under, "Erase what was drawn under the element (for layers of a dbox)."},
		{"hcenter", hcenter, "Center across."},
		{"vcenter", vcenter, "Center down."},
		{"center", center, "Center both ways."},
		{"alignRight", align_right, "Push to the right."},
		{"automerge", automerge, "Let the element's border characters join the borders next to them."},
		{"selectionStyleReset", selectionStyleReset, "Show selected text here with the default look."},
		{"nothing", nothing, "No change."},
	};
	return p;
}
Decorator decoratorOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type == ValueType::STRING) {
		for (const auto &p : plains())
			if (v.asString() == p.name)
				return p.fn;
		throw ValueError(fn + ": unknown style name '" + v.asString() + "'; use a method name of Element that takes no argument (\"bold\", \"center\", ...) or a function", l, c);
	}
	Value f = v;
	return [f, fn](Element e) -> Element {
		Value r = safeCall(f, {wrapElement(e)});
		if (!isInstanceOf(r, "Element") && r.type != ValueType::STRING)
			return e; // an error was kept by safeCall, or the function gave nothing usable
		return elementOf(r, fn, 0, 0);
	};
}

// like FTXUI's reflect, but the box is shared: it stays alive as long as the element or the y-- Box object does
class SharedReflect : public Node {
	std::shared_ptr<Box> box;
  public:
	SharedReflect(Element child, std::shared_ptr<Box> b) : Node(Elements{std::move(child)}), box(std::move(b)) {}
	void ComputeRequirement() final {
		Node::ComputeRequirement();
		requirement_ = children_[0]->requirement();
	}
	void SetBox(Box b) final {
		*box = b;
		Node::SetBox(b);
		children_[0]->SetBox(b);
	}
	void Render(Screen &screen) final {
		*box = Box::Intersection(screen.stencil, *box);
		Node::Render(screen);
	}
};

template <class E> static E nameArg(Args &a, size_t i, const std::string &fn, const char *what, const std::vector<std::pair<const char *, E>> &names, E fallback) {
	if (!a.has(i))
		return fallback;
	std::string all;
	for (const auto &n : names) {
		if (a.s(i) == n.first)
			return n.second;
		all += std::string(all.empty() ? "" : ", ") + "\"" + n.first + "\"";
	}
	throw ValueError(fn + ": unknown " + what + " '" + a.s(i) + "', use " + all, a.line, a.col);
}
static FlexboxConfig flexConfig(Args &a, size_t i, const std::string &fn) {
	FlexboxConfig cfg;
	if (!a.has(i))
		return cfg;
	using F = FlexboxConfig;
	for (const auto &kv : static_cast<DictObject *>(a.v(i).ref.get())->items) {
		std::string k = kv.first.type == ValueType::STRING ? kv.first.asString() : "", v = kv.second.type == ValueType::STRING ? kv.second.asString() : "";
		auto pick = [&](const std::vector<std::pair<const char *, int>> &names) {
			std::string all;
			for (const auto &n : names) {
				if (v == n.first)
					return n.second;
				all += std::string(all.empty() ? "" : ", ") + "\"" + n.first + "\"";
			}
			throw ValueError(fn + ": \"" + k + "\" must be one of " + all, a.line, a.col);
		};
		if (k == "direction") cfg.direction = (F::Direction)pick({{"row", 0}, {"rowInversed", 1}, {"column", 2}, {"columnInversed", 3}});
		else if (k == "wrap") cfg.wrap = (F::Wrap)pick({{"noWrap", 0}, {"wrap", 1}, {"wrapInversed", 2}});
		else if (k == "justify") cfg.justify_content = (F::JustifyContent)pick({{"start", 0}, {"end", 1}, {"center", 2}, {"stretch", 3}, {"spaceBetween", 4}, {"spaceAround", 5}, {"spaceEvenly", 6}});
		else if (k == "alignItems") cfg.align_items = (F::AlignItems)pick({{"start", 0}, {"end", 1}, {"center", 2}, {"stretch", 3}});
		else if (k == "alignContent") cfg.align_content = (F::AlignContent)pick({{"start", 0}, {"end", 1}, {"center", 2}, {"stretch", 3}, {"spaceBetween", 4}, {"spaceAround", 5}, {"spaceEvenly", 6}});
		else if (k == "gapX" && kv.second.type == ValueType::INT) cfg.gap_x = (int)kv.second.asInt();
		else if (k == "gapY" && kv.second.type == ValueType::INT) cfg.gap_y = (int)kv.second.asInt();
		else throw ValueError(fn + ": bad entry \"" + k + "\" (use \"direction\", \"wrap\", \"justify\", \"alignItems\", \"alignContent\": str, and \"gapX\", \"gapY\": int)", a.line, a.col);
	}
	return cfg;
}

void registerDom(Module &m) {
	Class &E = m.cls("Element", "A piece of what is shown: text, a box of other elements, a border around one. A style method returns a new element, so they chain: Tui.text(\"hi\").bold().color(\"Red\").border(). Use each element in one place only; build another one for a second place.");
	elementClass = &E;
	E.resource([](void *p) { delete static_cast<Element *>(p); });
	auto self = [](Args &a) { return *a.handle<Element>(); };

	// ---- leaves
	m.fn("text", {{"text", "str"}}, "Element", "One line of text.", [](Args &a) { return wrapElement(text(a.s(0))); });
	m.fn("vtext", {{"text", "str"}}, "Element", "Text written top to bottom, one character per row.", [](Args &a) { return wrapElement(vtext(a.s(0))); });
	m.fn("paragraph", {{"text", "str"}, {"align?", "str"}}, "Element", "Text that wraps at the width it gets. align is \"left\" (default), \"right\", \"center\" or \"justify\".", [](Args &a) {
		std::string al = a.has(1) ? a.s(1) : "left";
		if (al == "left") return wrapElement(paragraphAlignLeft(a.s(0)));
		if (al == "right") return wrapElement(paragraphAlignRight(a.s(0)));
		if (al == "center") return wrapElement(paragraphAlignCenter(a.s(0)));
		if (al == "justify") return wrapElement(paragraphAlignJustify(a.s(0)));
		throw ValueError("Tui.paragraph: unknown align '" + al + "', use \"left\", \"right\", \"center\" or \"justify\"", a.line, a.col);
	});
	m.fn("separator", {{"style?", "str | dict"}}, "Element", "A line between the neighbours in a box. style is a border style (\"light\" default, \"dashed\", \"heavy\", \"double\", \"empty\", \"rounded\"), or a cell style dict with \"char\" for a custom line.", [](Args &a) {
		if (!a.has(0))
			return wrapElement(separator());
		if (a.v(0).type == ValueType::DICT) {
			Cell cell;
			stylizerOf(a.v(0), "Tui.separator", a.line, a.col)(cell);
			return wrapElement(separator(cell));
		}
		return wrapElement(separatorStyled(borderStyleOf(a.s(0), "Tui.separator", a.line, a.col)));
	});
	m.fn("separatorCharacter", {{"character", "str"}}, "Element", "A separator made of one repeated character.", [](Args &a) { return wrapElement(separatorCharacter(a.s(0))); });
	m.fn("separatorHSelector", {{"left", "float"}, {"right", "float"}, {"unselected", "Color | str"}, {"selected", "Color | str"}}, "Element", "A horizontal bar with the part from left to right (in cells) drawn in the selected color: the moving underline of a tab row.", [](Args &a) {
		return wrapElement(separatorHSelector((float)a.f(0), (float)a.f(1), colorOf(a.v(2), "Tui.separatorHSelector", a.line, a.col), colorOf(a.v(3), "Tui.separatorHSelector", a.line, a.col)));
	});
	m.fn("separatorVSelector", {{"up", "float"}, {"down", "float"}, {"unselected", "Color | str"}, {"selected", "Color | str"}}, "Element", "The vertical form of separatorHSelector.", [](Args &a) {
		return wrapElement(separatorVSelector((float)a.f(0), (float)a.f(1), colorOf(a.v(2), "Tui.separatorVSelector", a.line, a.col), colorOf(a.v(3), "Tui.separatorVSelector", a.line, a.col)));
	});
	m.fn("gauge", {{"progress", "float"}, {"direction?", "str"}}, "Element", "A progress bar filled to progress (0 to 1). direction is where it grows to: \"right\" (default), \"left\", \"up\" or \"down\".", [](Args &a) {
		return wrapElement(gaugeDirection((float)a.f(0), a.has(1) ? directionOf(a.s(1), "Tui.gauge", a.line, a.col) : Direction::Right));
	});
	m.fn("spinner", {{"style", "int"}, {"frame", "int"}}, "Element", "One frame of a waiting animation. style picks one of the built-in animations (0 to 21); raise frame on every redraw.", [](Args &a) {
		if (a.i(1) < 0)
			throw ValueError("Tui.spinner: frame must not be negative", a.line, a.col);
		return wrapElement(spinner((int)a.i(0), (size_t)a.i(1)));
	});
	m.fn("graph", {{"points", "function"}}, "Element", "A filled graph. points(width, height) is called when the graph is drawn and returns a list of width ints, each from 0 to height.", [](Args &a) {
		Value f = a.v(0);
		return wrapElement(graph([f](int w, int h) {
			std::vector<int> out;
			Value r = safeCall(f, {Value::Int(w), Value::Int(h)});
			if (r.type == ValueType::LIST)
				for (const auto &e : static_cast<ListObject *>(r.ref.get())->elements)
					out.push_back(e.type == ValueType::INT ? (int)e.asInt() : e.type == ValueType::FLOAT ? (int)e.asFloat() : 0);
			out.resize((size_t)w, 0);
			return out;
		}));
	});
	m.fn("emptyElement", {}, "Element", "An element that takes no room.", [](Args &) { return wrapElement(emptyElement()); });
	m.fn("filler", {}, "Element", "Blank room that takes whatever is spare: put it between two elements to push them apart.", [](Args &) { return wrapElement(filler()); });

	// ---- boxes
	m.fn("hbox", {{"children", "list"}}, "Element", "The children side by side. A str in the list is shown as text.", [](Args &a) { return wrapElement(hbox(elementsOf(a.v(0), "Tui.hbox", a.line, a.col))); });
	m.fn("vbox", {{"children", "list"}}, "Element", "The children one under the other.", [](Args &a) { return wrapElement(vbox(elementsOf(a.v(0), "Tui.vbox", a.line, a.col))); });
	m.fn("dbox", {{"children", "list"}}, "Element", "The children on top of each other, the last one in front.", [](Args &a) { return wrapElement(dbox(elementsOf(a.v(0), "Tui.dbox", a.line, a.col))); });
	m.fn("hflow", {{"children", "list"}}, "Element", "The children side by side, wrapping to the next row when the width is used up.", [](Args &a) { return wrapElement(hflow(elementsOf(a.v(0), "Tui.hflow", a.line, a.col))); });
	m.fn("vflow", {{"children", "list"}}, "Element", "The children one under the other, wrapping to the next column.", [](Args &a) { return wrapElement(vflow(elementsOf(a.v(0), "Tui.vflow", a.line, a.col))); });
	m.fn("flexbox", {{"children", "list"}, {"config?", "dict"}}, "Element", "The children laid out like a CSS flexbox. config: \"direction\" (\"row\", \"rowInversed\", \"column\", \"columnInversed\"), \"wrap\" (\"wrap\", \"noWrap\", \"wrapInversed\"), \"justify\" and \"alignContent\" (\"start\", \"end\", \"center\", \"stretch\", \"spaceBetween\", \"spaceAround\", \"spaceEvenly\"), \"alignItems\" (\"start\", \"end\", \"center\", \"stretch\"), \"gapX\", \"gapY\".", [](Args &a) {
		return wrapElement(flexbox(elementsOf(a.v(0), "Tui.flexbox", a.line, a.col), flexConfig(a, 1, "Tui.flexbox")));
	});
	m.fn("gridbox", {{"rows", "list[list]"}}, "Element", "A grid: a list of rows, each a list of elements. Columns line up.", [](Args &a) {
		std::vector<Elements> rows;
		for (const auto &r : static_cast<ListObject *>(a.v(0).ref.get())->elements)
			rows.push_back(elementsOf(r, "Tui.gridbox", a.line, a.col));
		return wrapElement(gridbox(rows));
	});
	m.fn("window", {{"title", "Element | str"}, {"content", "Element | str"}, {"border?", "str"}}, "Element", "The content in a border with a title on its top line. border is a border style (default \"rounded\").", [](Args &a) {
		return wrapElement(window(elementOf(a.v(0), "Tui.window", a.line, a.col), elementOf(a.v(1), "Tui.window", a.line, a.col), a.has(2) ? borderStyleOf(a.s(2), "Tui.window", a.line, a.col) : ROUNDED));
	});

	// ---- styles without an argument
	for (const auto &p : plains()) {
		auto fn = p.fn;
		E.method(p.name, {}, "Element", p.doc, [fn, self](Args &a) { return wrapElement(fn(self(a))); });
	}
	// ---- styles with arguments
	E.method("color", {{"color", "Color | str | Gradient"}}, "Element", "Text color: a Color, a name, \"#rrggbb\", or a Gradient.", [self](Args &a) {
		if (isInstanceOf(a.v(0), "Gradient"))
			return wrapElement(color(*a.handle<LinearGradient>(0, *gradientClass), self(a)));
		return wrapElement(color(colorOf(a.v(0), "Tui.Element.color", a.line, a.col), self(a)));
	});
	E.method("bgcolor", {{"color", "Color | str | Gradient"}}, "Element", "Background color: a Color, a name, \"#rrggbb\", or a Gradient.", [self](Args &a) {
		if (isInstanceOf(a.v(0), "Gradient"))
			return wrapElement(bgcolor(*a.handle<LinearGradient>(0, *gradientClass), self(a)));
		return wrapElement(bgcolor(colorOf(a.v(0), "Tui.Element.bgcolor", a.line, a.col), self(a)));
	});
	E.method("border", {{"style?", "str | dict"}, {"color?", "Color | str"}}, "Element", "A border around the element. style is \"light\" (default), \"dashed\", \"heavy\", \"double\", \"rounded\" or \"empty\"; or a cell style dict with \"char\" to draw the border with one character.", [self](Args &a) {
		if (a.has(0) && a.v(0).type == ValueType::DICT) {
			Cell cell;
			stylizerOf(a.v(0), "Tui.Element.border", a.line, a.col)(cell);
			return wrapElement(self(a) | borderWith(cell));
		}
		BorderStyle st = a.has(0) ? borderStyleOf(a.s(0), "Tui.Element.border", a.line, a.col) : LIGHT;
		return wrapElement(self(a) | (a.has(1) ? borderStyled(st, colorOf(a.v(1), "Tui.Element.border", a.line, a.col)) : borderStyled(st)));
	});
	E.method("size", {{"axis", "str"}, {"constraint", "str"}, {"cells", "int"}}, "Element", "Limit the size: axis \"width\" or \"height\"; constraint \"equal\", \"lessThan\" (at most) or \"greaterThan\" (at least).", [self](Args &a) {
		auto ax = nameArg<WidthOrHeight>(a, 0, "Tui.Element.size", "axis", {{"width", WIDTH}, {"height", HEIGHT}}, WIDTH);
		auto co = nameArg<Constraint>(a, 1, "Tui.Element.size", "constraint", {{"equal", EQUAL}, {"lessThan", LESS_THAN}, {"greaterThan", GREATER_THAN}}, EQUAL);
		if (a.i(2) < 0)
			throw ValueError("Tui.Element.size: cells must not be negative", a.line, a.col);
		return wrapElement(self(a) | size(ax, co, (int)a.i(2)));
	});
	E.method("width", {{"cells", "int"}}, "Element", "Exactly this many cells wide.", [self](Args &a) { return wrapElement(self(a) | size(WIDTH, EQUAL, (int)a.i(0))); });
	E.method("height", {{"cells", "int"}}, "Element", "Exactly this many cells high.", [self](Args &a) { return wrapElement(self(a) | size(HEIGHT, EQUAL, (int)a.i(0))); });
	auto factor = [&E, self](const char *name, const char *doc, int axis, int kind) {
		std::vector<Param> ps = kind == 0 ? std::vector<Param>{{"grow", "int"}, {"shrink", "int"}} : std::vector<Param>{{kind == 1 ? "grow" : "shrink", "int"}};
		E.method(name, ps, "Element", doc, [self, axis, kind](Args &a) {
			int x = (int)a.i(0), y = kind == 0 ? (int)a.i(1) : 0;
			Decorator d = axis == 0 ? (kind == 0 ? flex_factor(x, y) : kind == 1 ? flex_grow_factor(x) : flex_shrink_factor(x))
								: axis == 1 ? (kind == 0 ? xflex_factor(x, y) : kind == 1 ? xflex_grow_factor(x) : xflex_shrink_factor(x))
												: (kind == 0 ? yflex_factor(x, y) : kind == 1 ? yflex_grow_factor(x) : yflex_shrink_factor(x));
			return wrapElement(self(a) | d);
		});
	};
	factor("flexFactor", "How strongly the element grows into spare room and shrinks when room is short, against its neighbours (1 is the weight of flex).", 0, 0);
	factor("flexGrowFactor", "How strongly the element grows into spare room.", 0, 1);
	factor("flexShrinkFactor", "How strongly the element shrinks when room is short.", 0, 2);
	factor("xflexFactor", "flexFactor, across only.", 1, 0);
	factor("xflexGrowFactor", "flexGrowFactor, across only.", 1, 1);
	factor("xflexShrinkFactor", "flexShrinkFactor, across only.", 1, 2);
	factor("yflexFactor", "flexFactor, down only.", 2, 0);
	factor("yflexGrowFactor", "flexGrowFactor, down only.", 2, 1);
	factor("yflexShrinkFactor", "flexShrinkFactor, down only.", 2, 2);
	E.method("focusCursor", {{"shape", "str"}}, "Element", "focus, and show the terminal's cursor there: \"block\", \"blockBlinking\", \"bar\", \"barBlinking\", \"underline\" or \"underlineBlinking\".", [self](Args &a) {
		using F = Element (*)(Element);
		F f = nameArg<F>(a, 0, "Tui.Element.focusCursor", "shape", {{"block", focusCursorBlock}, {"blockBlinking", focusCursorBlockBlinking}, {"bar", focusCursorBar}, {"barBlinking", focusCursorBarBlinking}, {"underline", focusCursorUnderline}, {"underlineBlinking", focusCursorUnderlineBlinking}}, focusCursorBlock);
		return wrapElement(f(self(a)));
	});
	E.method("focusPosition", {{"x", "int"}, {"y", "int"}}, "Element", "Scroll the surrounding frame so that this cell of the element is in view.", [self](Args &a) { return wrapElement(self(a) | focusPosition((int)a.i(0), (int)a.i(1))); });
	E.method("focusPositionRelative", {{"x", "float"}, {"y", "float"}}, "Element", "focusPosition with x and y from 0 (start) to 1 (end) of the element.", [self](Args &a) { return wrapElement(self(a) | focusPositionRelative((float)a.f(0), (float)a.f(1))); });
	E.method("hyperlink", {{"url", "str"}}, "Element", "Make the element a link, in terminals that support links.", [self](Args &a) { return wrapElement(hyperlink(a.s(0), self(a))); });
	E.method("selectionColor", {{"color", "Color | str"}}, "Element", "Text color of the part the user selects with the mouse.", [self](Args &a) { return wrapElement(self(a) | selectionColor(colorOf(a.v(0), "Tui.Element.selectionColor", a.line, a.col))); });
	E.method("selectionForegroundColor", {{"color", "Color | str"}}, "Element", "Text color of selected text.", [self](Args &a) { return wrapElement(self(a) | selectionForegroundColor(colorOf(a.v(0), "Tui.Element.selectionForegroundColor", a.line, a.col))); });
	E.method("selectionBackgroundColor", {{"color", "Color | str"}}, "Element", "Background color of selected text.", [self](Args &a) { return wrapElement(self(a) | selectionBackgroundColor(colorOf(a.v(0), "Tui.Element.selectionBackgroundColor", a.line, a.col))); });
	E.method("selectionStyle", {{"style", "dict"}}, "Element", "The look of selected text, as a cell style dict.", [self](Args &a) { return wrapElement(self(a) | selectionStyle(stylizerOf(a.v(0), "Tui.Element.selectionStyle", a.line, a.col))); });
	E.method("styled", {{"style", "function | str"}}, "Element", "Apply a style given as a function from Element to Element, or as the name of a style method without arguments.", [self](Args &a) {
		Element e = decoratorOf(a.v(0), "Tui.Element.styled", a.line, a.col)(self(a));
		raisePending();
		return wrapElement(e);
	});

	Class &B = m.cls("Box", "Where an element ended up on the surface, in cells. Give it to Element.reflect, draw, then read it: for hit tests with the mouse.");
	boxClass = &B;
	B.resource([](void *p) { delete static_cast<std::shared_ptr<Box> *>(p); });
	B.ctor({}, "An empty box.", [](Args &) -> void * { return new std::shared_ptr<Box>(std::make_shared<Box>()); });
	auto box = [](Args &a) { return *a.handle<std::shared_ptr<Box>>(); };
	B.method("xMin", {}, "int", "Left column.", [box](Args &a) { return Value::Int(box(a)->x_min); });
	B.method("xMax", {}, "int", "Right column (included).", [box](Args &a) { return Value::Int(box(a)->x_max); });
	B.method("yMin", {}, "int", "Top row.", [box](Args &a) { return Value::Int(box(a)->y_min); });
	B.method("yMax", {}, "int", "Bottom row (included).", [box](Args &a) { return Value::Int(box(a)->y_max); });
	B.method("contains", {{"x", "int"}, {"y", "int"}}, "bool", "True when the cell is inside the box.", [box](Args &a) { return Value::Bool(box(a)->Contain((int)a.i(0), (int)a.i(1))); });
	B.method("isEmpty", {}, "bool", "True when the box holds no cell.", [box](Args &a) { return Value::Bool(box(a)->IsEmpty()); });
	E.method("reflect", {{"box", "Box"}}, "Element", "Write the element's place into the box every time it is drawn.", [self](Args &a) {
		return wrapElement(std::make_shared<SharedReflect>(self(a), *a.handle<std::shared_ptr<Box>>(0, *boxClass)));
	});
	E.method("fitSize", {}, "dict", "The {\"width\", \"height\"} the element asks for, at most the terminal's.", [self](Args &a) {
		Element e = self(a);
		Dimensions d = Dimension::Fit(e);
		return dictOf({{"width", Value::Int(d.dimx)}, {"height", Value::Int(d.dimy)}});
	});
}
