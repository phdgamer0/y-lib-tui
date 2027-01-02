// Elements: text, separators, gauges, borders, layout boxes, and the styles applied to them.
// Element is the base class; Text, HBox, Gauge, ... are the ways to make one, all with the same methods.
#include "tui.hpp"
#include "enums.hpp"
#include <ftxui/dom/flexbox_config.hpp>
#include <ftxui/dom/linear_gradient.hpp>
#include <ftxui/dom/node.hpp>
using namespace ymmlib;
using namespace ftxui;

Class *elementClass = nullptr, *boxClass = nullptr, *flexConfigClass = nullptr;

// an element that holds a component: what a component renders points into the component (its boxes)
class Keeper : public Node {
	Component owner;
  public:
	Keeper(Element child, Component o) : Node(Elements{std::move(child)}), owner(std::move(o)) {}
	void ComputeRequirement() final {
		Node::ComputeRequirement();
		requirement_ = children_[0]->requirement();
	}
	void SetBox(Box b) final {
		Node::SetBox(b);
		children_[0]->SetBox(b);
	}
	void Render(Screen &screen) final { Node::Render(screen); }
};
Element keepAlive(Element e, Component owner) { return std::make_shared<Keeper>(std::move(e), std::move(owner)); }

Value wrapElement(Element e) { return elementClass->make(new Element(std::move(e))); }
Element elementOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type == ValueType::STRING)
		return text(v.asString());
	if (isInstanceOf(v, "Element"))
		return *static_cast<Element *>(elementClass->handleOf(v, l, c));
	if (isInstanceOf(v, "Component")) { // a component shows as what it renders now
		Component comp = *static_cast<Component *>(componentClass->handleOf(v, l, c));
		Element e = comp->Render();
		raisePending();
		return keepAlive(e, comp);
	}
	throw TypeError(fn + ": expected an Element or a str, got " + typeOf(v), l, c);
}
Elements elementsOf(const Value &list, const std::string &fn, int l, int c) {
	Elements out;
	for (const auto &e : static_cast<ListObject *>(list.ref.get())->elements)
		out.push_back(elementOf(e, fn, l, c));
	return out;
}

// the styles that take no argument: Style member (value = position), method name, function, doc line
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
		{"underlined_double", underlinedDouble, "Text with a double underline."},
		{"blink", blink, "Blinking text."},
		{"strikethrough", strikethrough, "Text struck through."},
		{"flex", flex, "Grow and shrink with the room in the surrounding box, both ways."},
		{"flex_grow", flex_grow, "Grow into spare room."},
		{"flex_shrink", flex_shrink, "Shrink when room is short."},
		{"xflex", xflex, "flex, across only."},
		{"xflex_grow", xflex_grow, "flex_grow, across only."},
		{"xflex_shrink", xflex_shrink, "flex_shrink, across only."},
		{"yflex", yflex, "flex, down only."},
		{"yflex_grow", yflex_grow, "flex_grow, down only."},
		{"yflex_shrink", yflex_shrink, "flex_shrink, down only."},
		{"not_flex", notflex, "Keep the size the element asks for."},
		{"frame", frame, "Show the element through a window that scrolls to the focused part, both ways."},
		{"xframe", xframe, "frame, across only."},
		{"yframe", yframe, "frame, down only."},
		{"focus", focus, "Mark the element as the one a frame scrolls to."},
		{"vscroll_indicator", vscroll_indicator, "A scroll bar on the right of a frame."},
		{"hscroll_indicator", hscroll_indicator, "A scroll bar under a frame."},
		{"clear_under", clear_under, "Erase what was drawn under the element (for layers of a DBox)."},
		{"hcenter", hcenter, "Center across."},
		{"vcenter", vcenter, "Center down."},
		{"center", center, "Center both ways."},
		{"align_right", align_right, "Push to the right."},
		{"automerge", automerge, "Let the element's border characters join the borders next to them."},
		{"selection_style_reset", selectionStyleReset, "Show selected text here with the default look."},
		{"nothing", nothing, "No change."},
	};
	return p;
}
static std::string upperCase(std::string s) {
	for (char &ch : s)
		ch = (char)toupper((unsigned char)ch);
	return s;
}
Decorator decoratorOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type == ValueType::INT) {
		if (v.asInt() < 0 || (size_t)v.asInt() >= plains().size())
			throw ValueError(fn + ": " + std::to_string(v.asInt()) + " is not a Style member", l, c);
		return plains()[(size_t)v.asInt()].fn;
	}
	if (!isFunction(v))
		throw TypeError(fn + ": a style is a Style member or a function from Element to Element, got " + typeOf(v), l, c);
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

// a field of a FlexConfig: an int that is a member of the enum
static long long flexField(const Value &cfg, const char *field, const char *enumName, long long max, int l, int c) {
	Value v = fieldOf(cfg, field);
	if (v.type != ValueType::INT || v.asInt() < 0 || v.asInt() > max)
		throw TypeError(std::string("Tui.Flexbox: FlexConfig.") + field + " must be a " + enumName + " member, got " + (v.type == ValueType::INT ? std::to_string(v.asInt()) : typeOf(v)), l, c);
	return v.asInt();
}
static FlexboxConfig flexConfig(const Value &cfg, int l, int c) {
	FlexboxConfig out;
	using F = FlexboxConfig;
	out.direction = (F::Direction)flexField(cfg, "direction", "FlexDirection", 3, l, c);
	out.wrap = (F::Wrap)flexField(cfg, "wrap", "FlexWrap", 2, l, c);
	out.justify_content = (F::JustifyContent)flexField(cfg, "justify", "Justify", 6, l, c);
	out.align_items = (F::AlignItems)flexField(cfg, "align_items", "AlignItems", 3, l, c);
	out.align_content = (F::AlignContent)flexField(cfg, "align_content", "AlignContent", 6, l, c);
	for (const char *g : {"gap_x", "gap_y"}) {
		Value v = fieldOf(cfg, g);
		if (v.type != ValueType::INT || v.asInt() < 0 || v.asInt() > 10000)
			throw TypeError(std::string("Tui.Flexbox: FlexConfig.") + g + " must be an int from 0 to 10000", l, c);
		(std::string(g) == "gap_x" ? out.gap_x : out.gap_y) = (int)v.asInt();
	}
	return out;
}

// an int argument that FTXUI keeps in an int
static int int32(Args &a, size_t i, const char *fn) {
	if (a.i(i) < -1000000000 || a.i(i) > 1000000000)
		throw ValueError(std::string(fn) + ": " + std::to_string(a.i(i)) + " is too big (limit: one billion)", a.line, a.col);
	return (int)a.i(i);
}

void registerDom(Module &m) {
	Class &E = m.cls("Element", "A piece of what is shown: text, a box of other elements, a border around one. It is the base of Text, HBox, Gauge and the other classes that make one; they all have these methods. A style method returns a new element, so they chain: Tui.Text(\"hi\").bold().color(Tui.Color.RED).border(). Use each element in one place only; make another for a second place. Where an element is asked, a str (shown as text) or a Component (shown as it is drawn now) also works.");
	elementClass = &E;
	E.resource([](void *p) { delete static_cast<Element *>(p); });
	E.ctor({}, "Element is a base class: make a Text, HBox, VBox, Gauge, Border... instead.", [](Args &a) -> void * {
		throw TypeError("Tui.Element is a base class: make a Text, HBox, VBox, Gauge, ... instead", a.line, a.col);
	});
	auto self = [](Args &a) { return *a.handle<Element>(); };
	auto sub = [&](const char *name, const char *doc) -> Class & {
		Class &c = m.cls(name, doc);
		c.inherits(E);
		return c;
	};

	// ---- the ways to make an element
	sub("Text", "One line of text.").ctor({{"text", "str"}}, "One line of text.", [](Args &a) -> void * { return new Element(text(a.s(0))); });
	sub("VText", "Text written top to bottom, one character per row.").ctor({{"text", "str"}}, "Text written top to bottom.", [](Args &a) -> void * { return new Element(vtext(a.s(0))); });
	sub("Paragraph", "Text that wraps at the width it gets.").ctor({{"text", "str"}, {"align?", "Align"}}, "Text that wraps at the width it gets; align is Align.LEFT (default), RIGHT, CENTER or JUSTIFY.", [](Args &a) -> void * {
		long long al = a.has(1) ? a.i(1) : 0;
		return new Element(al == 0 ? paragraphAlignLeft(a.s(0)) : al == 1 ? paragraphAlignRight(a.s(0)) : al == 2 ? paragraphAlignCenter(a.s(0)) : paragraphAlignJustify(a.s(0)));
	});
	Class &Sep = sub("Separator", "A line between the neighbours in a box.");
	Sep.ctor({{"style?", "BorderStyle | Cell"}}, "A line in a BorderStyle (LIGHT default), or drawn with the character of a Cell.", [](Args &a) -> void * {
		if (!a.has(0))
			return new Element(separator());
		if (isInstanceOf(a.v(0), "Cell"))
			return new Element(separator(cellOf(a.v(0), "Tui.Separator", a.line, a.col)));
		return new Element(separatorStyled(borderStyleOf(a.i(0))));
	});
	Sep.staticFn("character", {{"character", "str"}}, "Element", "A separator made of one repeated character.", [](Args &a) { return wrapElement(separatorCharacter(a.s(0))); });
	Sep.staticFn("h_selector", {{"left", "float"}, {"right", "float"}, {"unselected", T_COLOR}, {"selected", T_COLOR}}, "Element", "A horizontal bar with the part from left to right (in cells) drawn in the selected color: the moving underline of a tab row.", [](Args &a) {
		return wrapElement(separatorHSelector((float)a.f(0), (float)a.f(1), colorOf(a.v(2), "Tui.Separator.h_selector", a.line, a.col), colorOf(a.v(3), "Tui.Separator.h_selector", a.line, a.col)));
	});
	Sep.staticFn("v_selector", {{"up", "float"}, {"down", "float"}, {"unselected", T_COLOR}, {"selected", T_COLOR}}, "Element", "The vertical form of h_selector.", [](Args &a) {
		return wrapElement(separatorVSelector((float)a.f(0), (float)a.f(1), colorOf(a.v(2), "Tui.Separator.v_selector", a.line, a.col), colorOf(a.v(3), "Tui.Separator.v_selector", a.line, a.col)));
	});
	sub("Gauge", "A progress bar.").ctor({{"progress", "float"}, {"direction?", "Direction"}}, "A bar filled to progress (0 to 1, limited to that). direction is where it grows to: Direction.RIGHT (default), LEFT, UP or DOWN.", [](Args &a) -> void * {
		return new Element(gaugeDirection((float)std::max(0.0, std::min(1.0, a.f(0))), a.has(1) ? directionOf(a.i(1)) : Direction::Right));
	});
	sub("Spinner", "One frame of a waiting animation.").ctor({{"style", "int"}, {"frame", "int"}}, "style picks one of the built-in animations (0 is a bouncing bar; it wraps after the last one, 21); raise frame on every redraw.", [](Args &a) -> void * {
		if (a.i(0) < 0 || a.i(1) < 0 || a.i(0) > 1000000000)
			throw ValueError("Tui.Spinner: style and frame must not be negative", a.line, a.col);
		return new Element(spinner((int)a.i(0), (size_t)a.i(1)));
	});
	sub("Graph", "A filled graph.").ctor({{"points", "function[(int, int) -> list[int]]"}}, "points(width, height) is called when the graph is drawn and returns a list of width ints, each from 0 to height.", [](Args &a) -> void * {
		Value f = a.v(0);
		return new Element(graph([f](int w, int h) {
			std::vector<int> out;
			Value r = safeCall(f, {Value::Int(w), Value::Int(h)});
			if (r.type == ValueType::LIST)
				for (const auto &e : static_cast<ListObject *>(r.ref.get())->elements)
					out.push_back(e.type == ValueType::INT ? (int)e.asInt() : e.type == ValueType::FLOAT ? (int)e.asFloat() : 0);
			out.resize((size_t)w, 0);
			for (int &v : out) // a value outside 0..height would index outside the graph
				v = std::max(0, std::min(h, v));
			return out;
		}));
	});
	sub("Empty", "An element that takes no room.").ctor({}, "An element that takes no room.", [](Args &) -> void * { return new Element(emptyElement()); });
	sub("Filler", "Blank room that takes whatever is spare: put it between two elements to push them apart.").ctor({}, "Blank expandable room.", [](Args &) -> void * { return new Element(filler()); });

	// ---- boxes
	const char *LIST = "list[" T_ELEMENT "]";
	sub("HBox", "Children side by side.").ctor({{"children", LIST}}, "The children side by side.", [](Args &a) -> void * { return new Element(hbox(elementsOf(a.v(0), "Tui.HBox", a.line, a.col))); });
	sub("VBox", "Children one under the other.").ctor({{"children", LIST}}, "The children one under the other.", [](Args &a) -> void * { return new Element(vbox(elementsOf(a.v(0), "Tui.VBox", a.line, a.col))); });
	sub("DBox", "Children on top of each other.").ctor({{"children", LIST}}, "The children on top of each other, the last one in front.", [](Args &a) -> void * { return new Element(dbox(elementsOf(a.v(0), "Tui.DBox", a.line, a.col))); });
	sub("HFlow", "Children side by side, wrapping.").ctor({{"children", LIST}}, "The children side by side, wrapping to the next row when the width is used up.", [](Args &a) -> void * { return new Element(hflow(elementsOf(a.v(0), "Tui.HFlow", a.line, a.col))); });
	sub("VFlow", "Children one under the other, wrapping.").ctor({{"children", LIST}}, "The children one under the other, wrapping to the next column.", [](Args &a) -> void * { return new Element(vflow(elementsOf(a.v(0), "Tui.VFlow", a.line, a.col))); });
	sub("Flexbox", "Children laid out like a CSS flexbox.").ctor({{"children", LIST}, {"config?", "FlexConfig"}}, "The children laid out like a CSS flexbox, as the FlexConfig says (default: a wrapping row).", [](Args &a) -> void * {
		return new Element(flexbox(elementsOf(a.v(0), "Tui.Flexbox", a.line, a.col), a.has(1) ? flexConfig(a.v(1), a.line, a.col) : FlexboxConfig()));
	});
	sub("GridBox", "A grid of elements.").ctor({{"rows", "list[list[" T_ELEMENT "]]"}}, "A grid: a list of rows, each a list of elements. Columns line up.", [](Args &a) -> void * {
		std::vector<Elements> rows;
		for (const auto &r : static_cast<ListObject *>(a.v(0).ref.get())->elements)
			rows.push_back(elementsOf(r, "Tui.GridBox", a.line, a.col));
		return new Element(gridbox(rows));
	});
	sub("Window", "Content in a border with a title.").ctor({{"title", T_ELEMENT}, {"content", T_ELEMENT}, {"border?", "BorderStyle"}}, "The content in a border with a title on its top line. border default BorderStyle.ROUNDED.", [](Args &a) -> void * {
		return new Element(window(elementOf(a.v(0), "Tui.Window", a.line, a.col), elementOf(a.v(1), "Tui.Window", a.line, a.col), a.has(2) ? borderStyleOf(a.i(2)) : ROUNDED));
	});

	Class &F = m.cls("FlexConfig", "How a Flexbox lays out its children. Fields, which you may change: direction (FlexDirection), wrap (FlexWrap), justify (Justify), align_items (AlignItems), align_content (AlignContent), gap_x and gap_y (ints).");
	flexConfigClass = &F;
	for (const char *p : {"direction", "wrap", "justify", "align_items", "align_content", "gap_x", "gap_y"}) F.property(p, "int", "");
	F.ctor({{"direction?", "FlexDirection"}, {"wrap?", "FlexWrap"}, {"justify?", "Justify"}, {"align_items?", "AlignItems"}, {"align_content?", "AlignContent"}, {"gap_x?", "int"}, {"gap_y?", "int"}}, "A configuration; the defaults are a row that wraps, packed at the start, without gaps.", [](Args &a) -> void * {
		if ((a.has(5) && (a.i(5) < 0 || a.i(5) > 10000)) || (a.has(6) && (a.i(6) < 0 || a.i(6) > 10000)))
			throw ValueError("Tui.FlexConfig: gap_x and gap_y must be from 0 to 10000", a.line, a.col);
		auto &f = a.self()->fields;
		f["direction"] = Value::Int(a.has(0) ? a.i(0) : 0);
		f["wrap"] = Value::Int(a.has(1) ? a.i(1) : 1);
		f["justify"] = Value::Int(a.has(2) ? a.i(2) : 0);
		f["align_items"] = Value::Int(a.has(3) ? a.i(3) : 0);
		f["align_content"] = Value::Int(a.has(4) ? a.i(4) : 0);
		f["gap_x"] = Value::Int(a.has(5) ? a.i(5) : 0);
		f["gap_y"] = Value::Int(a.has(6) ? a.i(6) : 0);
		return nullptr;
	});

	// ---- the styles without an argument; each is also a member of Style
	{
		std::vector<std::pair<std::string, long long>> members;
		long long i = 0;
		for (const auto &p : plains()) {
			auto fn = p.fn;
			E.method(p.name, {}, "Element", p.doc, [fn, self](Args &a) { return wrapElement(fn(self(a))); });
			members.push_back({upperCase(p.name), i++});
		}
		m.enumeration("Style", "A style that needs no argument, as a member: the same as the Element method of that name in lower case (Style.BOLD is Element.bold). Where a style is asked, a Style member or a function from Element to Element works.", members);
	}
	// ---- styles with arguments
	E.method("color", {{"color", T_COLOR " | Gradient"}}, "Element", "Text color: a color, or a Gradient.", [self](Args &a) {
		if (isInstanceOf(a.v(0), "Gradient"))
			return wrapElement(color(*a.handle<LinearGradient>(0, *gradientClass), self(a)));
		return wrapElement(color(colorOf(a.v(0), "Tui.Element.color", a.line, a.col), self(a)));
	});
	E.method("bgcolor", {{"color", T_COLOR " | Gradient"}}, "Element", "Background color: a color, or a Gradient.", [self](Args &a) {
		if (isInstanceOf(a.v(0), "Gradient"))
			return wrapElement(bgcolor(*a.handle<LinearGradient>(0, *gradientClass), self(a)));
		return wrapElement(bgcolor(colorOf(a.v(0), "Tui.Element.bgcolor", a.line, a.col), self(a)));
	});
	E.method("border", {{"style?", "BorderStyle | Cell"}, {"color?", T_COLOR}}, "Element", "A border around the element, in a BorderStyle (LIGHT default) or drawn with the character of a Cell; color is the color of the border.", [self](Args &a) {
		if (a.has(0) && isInstanceOf(a.v(0), "Cell"))
			return wrapElement(self(a) | borderWith(cellOf(a.v(0), "Tui.Element.border", a.line, a.col)));
		BorderStyle st = a.has(0) ? borderStyleOf(a.i(0)) : LIGHT;
		return wrapElement(self(a) | (a.has(1) ? borderStyled(st, colorOf(a.v(1), "Tui.Element.border", a.line, a.col)) : borderStyled(st)));
	});
	E.method("size", {{"axis", "Axis"}, {"constraint", "Constraint"}, {"cells", "int"}}, "Element", "Limit the size along an axis: EQUAL, LESS_THAN (at most) or GREATER_THAN (at least) that many cells.", [self](Args &a) {
		if (a.i(2) < 0)
			throw ValueError("Tui.Element.size: cells must not be negative", a.line, a.col);
		return wrapElement(self(a) | size((WidthOrHeight)a.i(0), (Constraint)a.i(1), int32(a, 2, "Tui.Element.size")));
	});
	E.method("width", {{"cells", "int"}}, "Element", "Exactly this many cells wide.", [self](Args &a) {
		if (a.i(0) < 0)
			throw ValueError("Tui.Element.width: cells must not be negative", a.line, a.col);
		return wrapElement(self(a) | size(WIDTH, EQUAL, int32(a, 0, "Tui.Element.width")));
	});
	E.method("height", {{"cells", "int"}}, "Element", "Exactly this many cells high.", [self](Args &a) {
		if (a.i(0) < 0)
			throw ValueError("Tui.Element.height: cells must not be negative", a.line, a.col);
		return wrapElement(self(a) | size(HEIGHT, EQUAL, int32(a, 0, "Tui.Element.height")));
	});
	auto factor = [&E, self](const char *name, const char *doc, int axis, int kind) {
		std::vector<Param> ps = kind == 0 ? std::vector<Param>{{"grow", "int"}, {"shrink", "int"}} : std::vector<Param>{{kind == 1 ? "grow" : "shrink", "int"}};
		std::string fn = std::string("Tui.Element.") + name;
		E.method(name, ps, "Element", doc, [self, axis, kind, fn](Args &a) {
			int x = int32(a, 0, fn.c_str()), y = kind == 0 ? int32(a, 1, fn.c_str()) : 0;
			if (x < 0 || y < 0)
				throw ValueError(fn + ": the factors must not be negative", a.line, a.col);
			Decorator d = axis == 0 ? (kind == 0 ? flex_factor(x, y) : kind == 1 ? flex_grow_factor(x) : flex_shrink_factor(x))
								: axis == 1 ? (kind == 0 ? xflex_factor(x, y) : kind == 1 ? xflex_grow_factor(x) : xflex_shrink_factor(x))
												: (kind == 0 ? yflex_factor(x, y) : kind == 1 ? yflex_grow_factor(x) : yflex_shrink_factor(x));
			return wrapElement(self(a) | d);
		});
	};
	factor("flex_factor", "How strongly the element grows into spare room and shrinks when room is short, against its neighbours (1 is the weight of flex).", 0, 0);
	factor("flex_grow_factor", "How strongly the element grows into spare room.", 0, 1);
	factor("flex_shrink_factor", "How strongly the element shrinks when room is short.", 0, 2);
	factor("xflex_factor", "flex_factor, across only.", 1, 0);
	factor("xflex_grow_factor", "flex_grow_factor, across only.", 1, 1);
	factor("xflex_shrink_factor", "flex_shrink_factor, across only.", 1, 2);
	factor("yflex_factor", "flex_factor, down only.", 2, 0);
	factor("yflex_grow_factor", "flex_grow_factor, down only.", 2, 1);
	factor("yflex_shrink_factor", "flex_shrink_factor, down only.", 2, 2);
	E.method("focus_cursor", {{"shape", "CursorShape"}}, "Element", "focus, and show the terminal's cursor there, in a CursorShape (not HIDDEN).", [self](Args &a) {
		using Fn = Element (*)(Element);
		static const Fn fns[] = {nullptr, focusCursorBlockBlinking, focusCursorBlock, focusCursorUnderlineBlinking, focusCursorUnderline, focusCursorBarBlinking, focusCursorBar};
		if (a.i(0) == 0)
			throw ValueError("Tui.Element.focus_cursor: shape must not be HIDDEN", a.line, a.col);
		return wrapElement(fns[a.i(0)](self(a)));
	});
	E.method("focus_position", {{"x", "int"}, {"y", "int"}}, "Element", "Scroll the surrounding frame so that this cell of the element is in view.", [self](Args &a) { return wrapElement(self(a) | focusPosition(int32(a, 0, "Tui.Element.focus_position"), int32(a, 1, "Tui.Element.focus_position"))); });
	E.method("focus_position_relative", {{"x", "float"}, {"y", "float"}}, "Element", "focus_position with x and y from 0 (start) to 1 (end) of the element.", [self](Args &a) { return wrapElement(self(a) | focusPositionRelative((float)a.f(0), (float)a.f(1))); });
	E.method("hyperlink", {{"url", "str"}}, "Element", "Make the element a link, in terminals that support links.", [self](Args &a) { return wrapElement(hyperlink(a.s(0), self(a))); });
	E.method("selection_color", {{"color", T_COLOR}}, "Element", "Text color of the part the user selects with the mouse.", [self](Args &a) { return wrapElement(self(a) | selectionColor(colorOf(a.v(0), "Tui.Element.selection_color", a.line, a.col))); });
	E.method("selection_foreground_color", {{"color", T_COLOR}}, "Element", "Text color of selected text.", [self](Args &a) { return wrapElement(self(a) | selectionForegroundColor(colorOf(a.v(0), "Tui.Element.selection_foreground_color", a.line, a.col))); });
	E.method("selection_background_color", {{"color", T_COLOR}}, "Element", "Background color of selected text.", [self](Args &a) { return wrapElement(self(a) | selectionBackgroundColor(colorOf(a.v(0), "Tui.Element.selection_background_color", a.line, a.col))); });
	E.method("selection_style", {{"style", T_CELLSTYLE}}, "Element", "The look of selected text: a Cell, or a dict of the attributes to change.", [self](Args &a) { return wrapElement(self(a) | selectionStyle(stylizerOf(a.v(0), "Tui.Element.selection_style", a.line, a.col))); });
	E.method("styled", {{"style", T_STYLE}}, "Element", "Apply a style: a Style member, or a function from Element to Element.", [self](Args &a) {
		Element e = decoratorOf(a.v(0), "Tui.Element.styled", a.line, a.col)(self(a));
		raisePending();
		return wrapElement(e);
	});

	// ---- looking at an element
	E.method("fit_size", {}, "vector[int]", "The <width, height> the element asks for, at most the terminal's.", [self](Args &a) {
		Element e = self(a);
		Dimensions d = Dimension::Fit(e);
		return Value::Vector({Value::Int(d.dimx), Value::Int(d.dimy)});
	});
	const Param W{"width?", "int"}, H{"height?", "int"};
	E.method("to_screen", {W, H}, "Screen", "Lay the element out on a Screen. Without a width or height it takes the room it asks for, at most the terminal's.", [self](Args &a) {
		return wrapScreen(drawElement(self(a), a.has(0) ? a.i(0) : 0, a.has(1) ? a.i(1) : 0, "Tui.Element.to_screen", a.line, a.col));
	});
	E.method("to_text", {W, H}, "str", "The element as plain text, one line per row, without colors or styles.", [self](Args &a) {
		return Value::String(plainText(drawElement(self(a), a.has(0) ? a.i(0) : 0, a.has(1) ? a.i(1) : 0, "Tui.Element.to_text", a.line, a.col)));
	});
	E.method("to_ansi", {W, H}, "str", "The element as text with the terminal's color and style codes, ready to print.", [self](Args &a) {
		return Value::String(drawElement(self(a), a.has(0) ? a.i(0) : 0, a.has(1) ? a.i(1) : 0, "Tui.Element.to_ansi", a.line, a.col).ToString());
	});
	E.method("show", {W, H}, "None", "Print the element on the terminal, in the room it asks for.", [self](Args &a) {
		Screen s = drawElement(self(a), a.has(0) ? a.i(0) : 0, a.has(1) ? a.i(1) : 0, "Tui.Element.show", a.line, a.col);
		s.Print();
		printf("\n");
		fflush(stdout);
		return Value::None();
	});
	E.method("__to_string__", {}, "str", "The element as plain text.", [self](Args &a) { return Value::String(plainText(drawElement(self(a), 0, 0, "Tui.Element", a.line, a.col))); });

	Class &B = m.cls("Box", "Where an element ended up on the screen, in cells. Give it to Element.reflect, draw, then read it: for hit tests with the mouse.");
	boxClass = &B;
	B.resource([](void *p) { delete static_cast<std::shared_ptr<Box> *>(p); });
	B.ctor({}, "An empty box.", [](Args &) -> void * { return new std::shared_ptr<Box>(std::make_shared<Box>()); });
	auto box = [](Args &a) { return *a.handle<std::shared_ptr<Box>>(); };
	B.method("x_min", {}, "int", "Left column.", [box](Args &a) { return Value::Int(box(a)->x_min); });
	B.method("x_max", {}, "int", "Right column (included).", [box](Args &a) { return Value::Int(box(a)->x_max); });
	B.method("y_min", {}, "int", "Top row.", [box](Args &a) { return Value::Int(box(a)->y_min); });
	B.method("y_max", {}, "int", "Bottom row (included).", [box](Args &a) { return Value::Int(box(a)->y_max); });
	B.method("contains", {{"x", "int"}, {"y", "int"}}, "bool", "True when the cell is inside the box.", [box](Args &a) { return Value::Bool(box(a)->Contain((int)a.i(0), (int)a.i(1))); });
	B.method("is_empty", {}, "bool", "True when the box holds no cell.", [box](Args &a) { return Value::Bool(box(a)->IsEmpty()); });
	E.method("reflect", {{"box", "Box"}}, "Element", "Write the element's place into the box every time it is drawn.", [self](Args &a) {
		return wrapElement(std::make_shared<SharedReflect>(self(a), *a.handle<std::shared_ptr<Box>>(0, *boxClass)));
	});
}
